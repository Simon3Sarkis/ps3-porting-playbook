// cellGcmSys: memory of the graphics chip, address tables, the command queue, vertical sync and flips. The queue's reader follows the commands, does everything
// other processors can see (labels, reports, references, flips) and hands every command to rsx.cpp, which draws.
// Settings from the environment: TMX_NULL_GPU=1 (nothing is drawn), TMX_WINDOW=0, TMX_FULLSCREEN=1, TMX_VSYNC=0, TMX_SCALE=2, TMX_VK_CHECK=1 (Vulkan's validation layer),
// TMX_SHOT=folder with TMX_SHOT_AT=300,12.5s,+5s (flip 300, 12.5 seconds after the start, every 5 seconds), TMX_STATS=1 (where the time goes, every 300 flips)
#include "measure.h"
#include "rt.h"
#include "relay.h"
#include "rate.h"
#include "window.h"
#include "waits.h"
#include "gpu.h"
#include "rsx.h"
#include "photo_hooks.h"
#include "programs.h"
#include "mirror.h"
#include "shelf.h"
#include "slow_places.h"
#include "upscale.h"
#include "game.h"
#include <algorithm>
#include <thread>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef __linux__
#include <functional>
namespace tmx::host { bool written_runs(void* at, size_t size, const std::function<void(u32 from, u32 to)>& tell); }      // linux/memory.cpp
#else
#include <tlhelp32.h>
#endif

namespace tmx::rt {
static const u32 kLocal = 0xC0000000, kLocalSize = 0x0F900000; static const u64 GCM_FAILURE = 0xFFFFFFFF802100FFull;
static u32 area, config, control, labels, device, reports, first_context; static SRWLOCK map_lock = SRWLOCK_INIT; static u16 ea_of_io[0x200], io_of_ea[0x1000];  // in megabytes, 0xFFFF = nothing
[[maybe_unused]] static const bool nothing_mapped = (memset(ea_of_io, 0xFF, sizeof ea_of_io), memset(io_of_ea, 0xFF, sizeof io_of_ea), true);
// The game asks up to 25000 times with usleep(40) between (688398), then takes the chip for hung and stops itself. Our usleep is exact, so that is one second, and one long picture (new pipelines, a busy disk, a PC that
// was asleep) would end the game. After a tenth of a second every question therefore takes a millisecond: a chip that really hangs is still noticed, after about half a minute.
struct FlipStatus {
    std::atomic<u32> is{ 0 }; std::atomic<u64> since{ 0 };
    void operator=(u32 x) { u64 now = micros(); if (x) since = now; else if (is && now - since > 1000000) log("the game waited %.1f s for a picture", (now - since) / 1e6); is = x; }
    operator u32() { if (is && micros() - since > 100000) sleep_micros(1000); return is; }
}; static FlipStatus flip_status;
static std::atomic<u32> vblank_handler{ 0 }, user_handler{ 0 }, flip_mode{ 2 }, flips{ 0 }, vblanks{ 0 }; struct Screen { u32 offset, pitch, width, height; }; static Screen screens[8];
u32 pictures_so_far() { return flips; }
static HANDLE vblank_event;
// A flip is done for the game only when the reader has read on behind it. The console's chip queues a flip and reads on at once, so when the game sees it done, the rest of that picture's commands (a label, the jump to
// the next buffer) was read long ago, and the game writes the next picture over them. Here the flip is done on the spot and that label can take longer than the game needs: the reader then met zeros or half a command.
// The game's functions for events of the chip: "the flip is done" and marks among the commands. The console calls them from an interrupt while the chip reads on, so they have a thread of their own here. On the thread that reads the commands one of them waited for a lock whose owner waited for that reader
static std::atomic<u32> flip_handler{ 0 }; static std::atomic<u64> last_flip{ 0 }; static SRWLOCK interrupt_lock = SRWLOCK_INIT; static CONDITION_VARIABLE interrupt_news = CONDITION_VARIABLE_INIT; static std::deque<std::pair<u32, u32>> interrupts;      // function, its number
static void interrupt(u32 f, u32 x) { AcquireSRWLockExclusive(&interrupt_lock); interrupts.push_back({ f, x }); ReleaseSRWLockExclusive(&interrupt_lock); WakeConditionVariable(&interrupt_news); }
static void run_interrupts(Thread& t) { for (;;) { AcquireSRWLockExclusive(&interrupt_lock); while (interrupts.empty()) SleepConditionVariableSRW(&interrupt_news, &interrupt_lock, INFINITE, 0); auto [f, x] = interrupts.front(); interrupts.pop_front(); ReleaseSRWLockExclusive(&interrupt_lock); guest_call(t.cpu, f, { x }); } }
static bool flip_unsaid; static void say_flipped() { if (flip_unsaid) { flip_unsaid = false; flip_status = 0; last_flip = micros(); if (u32 f = flip_handler) interrupt(f, 1); } }                                      // only the reader's thread

static u32 io_address(u32 offset) { u32 p = offset >> 20; if (p >= 0x200) return 0; u16 e = *(volatile u16*)&ea_of_io[p]; return e == 0xFFFF ? 0 : (u32)e << 20 | (offset & 0xFFFFF); }
// The library's own two tables in the game's memory, once a game has asked for them (cellGcmGetOffsetTable) and reads there itself: megabyte of an address to megabyte of its offset, and back. map_lock is held
static u32 shown_tables; static u16 mapped_size[0x1000];                // mapped_size: megabytes of the mapping that begins at this offset, 0: none begins here
static void show_tables(u32 ea_first, u32 io_first, u32 n) { if (!shown_tables) return; for (u32 i = 0; i < n; i++) { if (ea_first + i < 0x1000) st16(g + shown_tables + (ea_first + i) * 2, io_of_ea[ea_first + i]); if (io_first + i < 0x200) st16(g + shown_tables + 0x2000 + (io_first + i) * 2, ea_of_io[io_first + i]); } }
static u64 map_io(u32 ea, u32 io, u32 size) {
    if (ea & 0xFFFFF || io & 0xFFFFF || size & 0xFFFFF || (u64)io + size > 0x20000000) return GCM_FAILURE; AcquireSRWLockExclusive(&map_lock);
    for (u32 i = 0; i < size >> 20; i++) { ea_of_io[(io >> 20) + i] = (u16)((ea >> 20) + i); io_of_ea[(ea >> 20) + i] = (u16)((io >> 20) + i); } if (size) mapped_size[io >> 20] = (u16)(size >> 20); show_tables(ea >> 20, io >> 20, size >> 20); ReleaseSRWLockExclusive(&map_lock); gpu::mirror_moved(); return OK;
}
// Graphics commands that others write: a jump to itself holds the reader at a place until something else stands there. shut_gate: what such a jump at this address looks like, 0 = the chip does not see this memory
u32 shut_gate(u32 ea) { const u16 p = io_of_ea[ea >> 20]; return p == 0xFFFF || p >= 0x200 ? 0 : 0x20000000 | (u32)p << 20 | (ea & 0xFFFFC); }
static u64 to_offset(u32 ea, u32& offset) { if (ea >= kLocal && ea < kLocal + kLocalSize) { offset = ea - kLocal; return OK; } u16 p = io_of_ea[ea >> 20]; if (p == 0xFFFF) return GCM_FAILURE; offset = (u32)p << 20 | (ea & 0xFFFFF); return OK; }

// ---- the reader of the command queue
static u32 rd(u32 a) { return (u32)ld32(g + a); }
struct GameMemory final : gpu::Memory {                               // what the chip's offsets lead to. Mapped memory lies in pieces of a megabyte; those that follow each other in the game's memory are one piece
    static u32 place(gpu::Space s, u32 offset, u32 size) {
        if (s == gpu::LOCAL) return (u64)offset + size <= kLocalSize ? kLocal + offset : 0; u32 a = io_address(offset); if (!a || (u64)offset + size > 0x20000000) return 0;
        if (size) for (u32 k = 1, last = ((offset + size - 1) >> 20) - (offset >> 20); k <= last; k++) if (io_address((offset & 0xFFF00000) + (k << 20)) != (a & 0xFFF00000) + (k << 20)) return 0; return a;
    }
    template <class F> static bool pieces(gpu::Space s, u32 offset, u32 size, F f) {
        if (u32 a = place(s, offset, size)) { f(a, 0, size); return true; } bool all = true;
        for (u32 at = 0; at < size;) { u32 n = std::min(size - at, 0x100000 - (offset + at & 0xFFFFF)), a = (u64)offset + at < 0x20000000 ? place(s, offset + at, n) : 0; f(a, at, n); all &= a != 0; at += n; } return all;
    }
    u8* at(gpu::Space s, u32 offset, u32 size) override { u32 a = place(s, offset, size); return a ? g + a : nullptr; }
    bool read(gpu::Space s, u32 offset, void* to, u32 size) override { return pieces(s, offset, size, [&](u32 a, u32 at, u32 n) { if (a) memcpy((u8*)to + at, g + a, n); else memset((u8*)to + at, 0, n); }); }
    bool write(gpu::Space s, u32 offset, const void* from, u32 size) override { return pieces(s, offset, size, [&](u32 a, u32 at, u32 n) { if (a) memcpy(g + a, (const u8*)from + at, n); }); }
    bool written(gpu::Space s, u32 offset, u32 size, std::vector<u32>& pages) override {                       // from Windows' record of written pages (memory_init asks for it)
        u32 from = offset & ~0xFFFu; u64 end = std::min<u64>((u64)offset + size + 0xFFF & ~0xFFFull, s == gpu::LOCAL ? kLocalSize : 0x20000000u); if (from >= end) return true; static void* list[4096]; bool known = true;
        pieces(s, from, (u32)(end - from), [&](u32 a, u32 at, u32 n) { if (!a) return;
#ifndef __linux__
            { ULONG_PTR k = 1; DWORD page; if (!GetWriteWatch(0, g + a, n, list, &k, &page) && !k) return; }     // forgetting makes every thread slower for a while, even when there is nothing to forget: so look first. Linux only touches pages that were written
#endif
            for (ULONG_PTR k = std::size(list); known && k == std::size(list);) { DWORD page; if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, g + a, n, list, &k, &page)) { known = false; break; } for (ULONG_PTR i = 0; i < k; i++) pages.push_back((from + at + (u32)((u8*)list[i] - (g + a))) >> 12); } });
        return known;
    }
#ifdef __linux__
    bool written_runs(gpu::Space s, u32 offset, u32 size, std::vector<std::pair<u32, u32>>& runs) override { bool known = true; pieces(s, offset, size, [&](u32 a, u32 at, u32 n) { if (a) known &= host::written_runs(g + a, n, [&](u32 from, u32 to) { runs.push_back({ (offset + at + from) >> 12, (offset + at + to) >> 12 }); }); }); return known; }
#endif
};
static GameMemory game_memory; static gpu::State chip{};              // everything about the chip belongs to the thread "graphics"
static bool drawing;                                                  // false: only what other processors see
static u64 waited[3]; enum { ON_LABEL, ON_COMMANDS, ON_SCREEN };      // microseconds
static u32 number(const char* name, u32 otherwise) { const char* x = getenv(name); return x && *x ? (u32)atoi(x) : otherwise; }
// The end. Whoever is inside the graphics driver when a program ends can leave it hanging there, so the thread "graphics" gives everything back first. WM_QUIT for the caller: it is the window's thread, and device_stop is waiting for it, the card is done with
namespace gpu { void pipes_halt(); extern std::atomic<bool> card_lost; } bool card_lost_early(); bool saves_running(); extern void (*card_quiet)(bool); void pads_quiet(bool close);
enum { UNUSED, USED, GIVEN_BACK, NEVER }; static std::atomic<int> card{ UNUSED }; static std::atomic<bool> over; static DWORD card_thread;      // over: another thread ends the program
bool card_unused() { int x = UNUSED; return card.compare_exchange_strong(x, NEVER) || x == NEVER; }      // true: and it stays so
// Five seconds without a step, not five in all: twenty thousand shaders take a Radeon 780M longer, and a program that leaves in the middle of them can hang in the driver (1 January 2027). Nobody has to look at it: the window goes at once
static void quiet(bool for_good) { if (card_unused() || card == GIVEN_BACK || GetCurrentThreadId() == card_thread) return; over = true; gpu::pipes_halt(); if (for_good) gpu::window_away(); const int most = gpu::window() && GetWindowThreadProcessId(gpu::window(), nullptr) == GetCurrentThreadId() ? 500 : 3000; MSG quit;      // the window's own thread: Windows is shutting down and waits five seconds
    u32 steps = gpu::stop_steps; int i = 0; for (int all = 0; i < 500 && all < most && card != GIVEN_BACK; i++, all++) { if (const u32 s = gpu::stop_steps; s != steps) steps = s, i = 0; if (PeekMessageW(&quit, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE | PM_QS_POSTMESSAGE)) return; Sleep(10); } if (card != GIVEN_BACK) log("the graphics card is still busy%s", i < 500 ? " after all this time" : ", nothing has moved for 5 seconds"); }
static void close_when_asked() {                                      // before the first picture there is nothing the game would have to end
    if (!drawing || !(over || gpu::window_closed() || (gpu::window_asked() && !gpu::window_drawn() && !saves_running()))) return; bool others = over; pads_quiet(true); gpu::pipes_halt(); gpu::chip_stop(); gpu::device_stop(true); drawing = false; card = GIVEN_BACK; if (others) for (;;) Sleep(1000); finish(0, "the window was closed");
}
template <class F> static void wait_a_little(u32 round, u32 at, F ready) { if (round < 1000) rest_until(g + at, 50, ready); else sleep_roughly(100); }   // for a word of guest memory; after 0.05 s without news the thread really sleeps
static void answer_reports(); static u32 unshown = ~0u, unshown_back; static std::atomic<u64> reader_at{ 0 };      // reader_at: the place that the reader has shown and, inside a called list, where it will go on afterwards (0: nowhere): in one piece, for next_segment
static void say_place() { gpu::relay_copied(); if (unshown != ~0u) { _ReadWriteBarrier(); reader_at.store((u64)unshown << 32 | unshown_back, std::memory_order_release); st32(g + control + 4, unshown); unshown = ~0u; } }      // the reader's place that show_place kept back
struct Waiting { u32 what, rounds = 0; u64 since = 0; ~Waiting() { if (since) waited[what] += micros() - since; } template <class F> void a_little(u32 at, F ready) { if (!since) { say_flipped(); answer_reports(); say_place(); since = micros(); } wait_a_little(rounds++, at, ready); if (!(rounds & 63)) close_when_asked(); } };   // for the reader of the queue
static void write_label(u32 a, u32 x) { st32(g + a, x); line_written(a); }      // an SPU may hold a reservation on a label, and the same value again wakes it as well
static u32 semaphore_place(u32 dma, u32 offset) { return (dma == 0x56616660 || dma == 0x56616661 ? device : labels) + (offset & 0xFFF); }
static u64 spent[4];                                                  // ticks of the thread: draws, before labels (sending, waiting for the chip, giving memory back), flips, looking at memory after waits
// { time, number of dots, 0 }. A game wakes the scheduler of its SPUs that way, by a report over the workload flag: so in one piece, and never between an SPU's look and its store
static void write_report(u32 a, u64 samples) { alignas(16) u8 b[16]; st64(b, micros() * 1000); st32(b + 8, (u32)samples); st32(b + 12, 0); line_put16(a, b); if (game.reported) game.reported(a, samples); }
static void answer_reports() { if (!drawing) return; if (gpu::chip_owes_answers()) say_place(), gpu::chip_before_label(chip); gpu::chip_answers(chip, write_report); }      // an answer says too that the chip was here: so copies first, also those of pictures into main memory (a game lets its SPUs begin with a report behind such a copy)
static void before_label(bool counts = false) { gpu::Ticks t{ spent[1] }; answer_reports(); say_place(); gpu::chip_before_label(chip, counts); }
static bool only_progress() { const u32 at = chip(0x1D6C); return at >= gpu::progress_from && at < gpu::progress_to; }
static u64 idled;
#ifdef __linux__
static u64 own_time() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 10000000ull + t.tv_nsec / 100; }
#else
static u64 own_time() { FILETIME a, b, k, u; GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u); auto n = [](FILETIME f) { return (u64)f.dwHighDateTime << 32 | f.dwLowDateTime; }; return n(k) + n(u); }      // the processor's time for this thread, in 100 ns; idled: of it while rate_wait() waited
#endif
#ifndef __linux__
static std::string threads_work(u32 pictures) {                       // the busiest threads: milliseconds of a processor for one picture. Whoever comes near the time of a picture holds it back
    struct One { std::string name; u64 time; }; static auto& was = *new std::unordered_map<DWORD, One>; std::unordered_map<DWORD, One> now; std::vector<std::pair<u64, std::string>> order; const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (all == INVALID_HANDLE_VALUE) return {}; THREADENTRY32 e{}; e.dwSize = sizeof e; const DWORD own = GetCurrentProcessId();
    for (BOOL k = Thread32First(all, &e); k; k = Thread32Next(all, &e)) if (e.th32OwnerProcessID == own) if (const HANDLE t = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID)) {
        FILETIME a, b, c, u; if (GetThreadTimes(t, &a, &b, &c, &u)) { auto n = [](FILETIME f) { return (u64)f.dwHighDateTime << 32 | f.dwLowDateTime; }; One o{ {}, n(c) + n(u) }; const auto w = was.find(e.th32ThreadID); if (w != was.end()) o.name = w->second.name; else { wchar_t* l = nullptr; if (SUCCEEDED(GetThreadDescription(t, &l)) && l) { for (const wchar_t* q = l; *q; q++) o.name += *q < 128 ? (char)*q : '?'; LocalFree(l); } if (o.name.empty()) o.name = "thread " + std::to_string(e.th32ThreadID); } if (w != was.end() && o.time > w->second.time) order.push_back({ o.time - w->second.time, o.name }); now[e.th32ThreadID] = std::move(o); } CloseHandle(t); }
    CloseHandle(all); const bool first = was.empty(); was = std::move(now); if (first) return {}; std::sort(order.rbegin(), order.rend()); std::string s; char x[160]; u64 sum = 0; for (auto& o : order) sum += o.first; for (size_t i = 0; i < std::min<size_t>(order.size(), 7); i++) { snprintf(x, sizeof x, "%s%.100s %.2f", i ? ", " : "", order[i].second.c_str(), order[i].first / 1e4 / pictures); s += x; } snprintf(x, sizeof x, "; all together %.2f", sum / 1e4 / pictures); return s + x;
}
#endif
static void statistics(u32 n) {
    static const bool on = getenv("TMX_STATS") != nullptr; static u64 before; static u64 w[3], w2[4], ticks; static gpu::ChipStats c; static gpu::Statistics y; if (n % 300) return; u64 now = micros(); double k = 300 * 1000.0, all = (now - before) / k, l = (waited[0] - w[0]) / k, q = (waited[1] - w[1]) / k, v = (waited[2] - w[2]) / k; const gpu::ChipStats& x = gpu::chip_stats; const gpu::Statistics& z = gpu::statistics;
    if (on && before) log("a flip takes %.2f ms: the queue's thread waits %.2f for labels, %.2f for commands, %.2f for the screen, works %.2f; draws %llu, passes %llu, new pipelines %llu, lost %llu, waits for the chip %llu, given back %.1f MB", all, l, q, v, all - l - q - v, (x.draws - c.draws) / 300, (x.passes - c.passes) / 300, x.pipelines - c.pipelines, x.lost - c.lost, x.waits - c.waits, (x.written_back - c.written_back) / 300 / 1048576.0);
    if (on && before) { u32 w, h, p; gpu::size_now(w, h, p); log("  the graphics card works %.2f ms a flip (3D scene %ux%u, %u %%)", (z.card_work - y.card_work) / 300 / 1e6, w, h, p); }
    if (on) if (std::string x = spu_load(); !x.empty()) log("  SPUs at work: %s", x.c_str());
    if (on) if (std::string x = spu_handover(); !x.empty()) log("  SPUs, %s", x.c_str());
    u64 t = __rdtsc(); double ms = (double)(t - ticks) / all / 300; if (on && before) log("  of the work: draws %.2f ms (%.2f of it for %llu new pipelines, %.2f for new shaders), before labels %.2f (the thread waited %.2f for the card), flips %.2f, after waits %.2f; memory asked %llu times (%.2f ms), %llu pages written, %.1f MB hashed, %llu textures (%.1f MB) sent", (spent[0] - w2[0]) / ms / 300, (x.making - c.making) / ms / 300, x.pipelines - c.pipelines, (x.translating - c.translating) / ms / 300, (spent[1] - w2[1]) / ms / 300, (z.waited - y.waited) / ms / 300, (spent[2] - w2[2]) / ms / 300, (spent[3] - w2[3]) / ms / 300, (z.asked - y.asked) / 300, (z.ask_ticks - y.ask_ticks) / ms / 300, (z.pages_written - y.pages_written) / 300, (z.hashed - y.hashed) / 300 / 1048576.0, (z.uploads - y.uploads) / 300, (z.uploaded - y.uploaded) / 300 / 1048576.0);
    { static gpu::ShelfStats w; const gpu::ShelfStats& h = gpu::shelf_stats; if (on && before && gpu::shelf_wanted()) log("  the shelf, a picture: %.0f pieces there, %.0f kept off for a while (%.1f MB), %.0f just written, %.0f without room, %.1f put there (%.1f MB), %.0f in main memory (%.1f MB); indices: %.0f there, %.0f not; emptied %llu times", (h.there - w.there) / 300., (h.waits - w.waits) / 300., (h.waits_bytes - w.waits_bytes) / 300. / 1048576, (h.written - w.written) / 300., (h.no_room - w.no_room) / 300., (h.put - w.put) / 300., (h.put_bytes - w.put_bytes) / 300. / 1048576, (h.main - w.main) / 300., (h.main_bytes - w.main_bytes) / 300. / 1048576, (h.indices_there - w.indices_there) / 300., (h.indices_not - w.indices_not) / 300., h.emptied - w.emptied); w = h; }
    static gpu::MirrorStats m; const gpu::MirrorStats& o = gpu::mirror_stats; if (on && before) log("  sent to the card %llu times; %.1f MB of vertices drawn; the mirror: %llu pieces there, %llu not, %llu pages copied, %llu MB in use; commands came into sight %llu times, looked at memory for them %llu times; %llu descriptors written",
        (z.submits - y.submits) / 300, (x.vertex_bytes - c.vertex_bytes) / 300 / 1048576.0, (o.found - m.found) / 300, (o.left - m.left) / 300, (o.copied - m.copied) / 300, o.places, (z.doubts - y.doubts) / 300, (z.looks - y.looks) / 300, (x.descriptors - c.descriptors) / 300); if (on && o.checked) log("  the mirror: %llu pieces compared, %llu had other bytes", o.checked, o.wrong); m = o;
#ifndef __linux__
    static std::atomic<bool> counting; if (on && !counting.exchange(true)) std::thread([] {          // Windows needs about 0.1 s to list all threads of the PC: never on the thread that draws
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); if (const std::string t = threads_work(300); !t.empty()) log("  threads at work, ms of a processor a picture: %s", t.c_str()); counting = false; }).detach();
#endif
    static u64 own; const u64 mine = on ? own_time() - idled : 0; if (on && before) log("  the thread itself needed %.2f ms of a processor for a picture", (mine - own) / 1e4 / 300); own = mine;
    before = now; memcpy(w, waited, sizeof w); memcpy(w2, spent, sizeof w2); ticks = t; c = x; y = z;
}
static std::atomic<bool> match_seen; static void look_for_match() { if (!match_seen && somebody_in_match()) { match_seen = true; log("the first match begins to load: somebody has a vehicle"); } }      // tests and the scripts that play look for these words
static void spot_flip() { static const u32 spot = [] { const char* e = getenv("TMX_SPOT"); return e ? (u32)strtoul(e, nullptr, 16) : 0; }(); if (!spot) return; static u64 was[2]; u64 now[2]; memcpy(now, g + kLocal + spot, 16); if (memcmp(now, was, 16)) { log("SPOT at flip %u: %016llX %016llX, before %016llX", flips + 1, _byteswap_uint64(now[0]), _byteswap_uint64(now[1]), _byteswap_uint64(was[0])); memcpy(was, now, 16); } }
static u64 limiter;                                                   // microseconds in rate_wait()
static void flip(u32 id) { timeline_picture(); spot_flip(); look_for_match(); say_flipped(); static const bool counted = getenv("TMX_STATS") != nullptr; { const u64 since = counted ? own_time() : 0; const u64 at = micros(); rate_wait(); limiter += micros() - at; if (counted) idled += own_time() - since; measure_picture(); } if (flip_mode == 2 && rate_now() == 30) { u64 since = micros(); ResetEvent(vblank_event); WaitForSingleObject(vblank_event, 100); waited[ON_SCREEN] += micros() - since; } if (slow_places_on()) slow_places_picture({ micros(), limiter + waited[ON_SCREEN], waited[ON_LABEL] + waited[ON_COMMANDS], __rdtsc(), gpu::statistics.waited, gpu::statistics.card_work, gpu::chip_stats.draws }); u32 n = ++flips; if (n <= 3 || !(n % 300)) log("flip %u, screen %u (%ux%u)", n, id, screens[id].width, screens[id].height); statistics(n); for (u32 i = 0; i < 16; i += 4) st32(g + labels + 0x10 + i, 0); st32(g + device + 0x10, 0); flip_unsaid = true; }   // the library's own wait for a flip is label 1
// Recording of whole frames, as test material for the renderer: TMX_CAPTURE=folder, TMX_CAPTURE_AT=flip,flip,... Everything as the chip sees it, in the host's byte order,
// memory in the console's. "TMXF", version, number of commands; registers, vertex program, constants at the frame's start; { method, value }...; screens; { address space, offset, size }, bytes... until space = ~0; then the vertex program from 512 on
static struct Capture { bool on; const char* folder = getenv("TMX_CAPTURE"); std::vector<u32> at, commands; std::unique_ptr<gpu::State> start; } capture;
bool card_lost_early() { return gpu::card_lost && !match_seen; }          // nothing has been played yet: launcher/src/app.cpp may start the program once more
static void capture_flip(u32 id) {
    if (!capture.folder) return; if (capture.at.empty()) { const char* a = getenv("TMX_CAPTURE_AT"); for (std::string s = a ? a : "300"; !s.empty(); s = s.find(',') == s.npos ? "" : s.substr(s.find(',') + 1)) capture.at.push_back((u32)atoi(s.c_str())); }
    if (capture.on) {
        if (drawing) { gpu::write_back(gpu::LOCAL, 0, ~0u); gpu::write_back(gpu::MAIN, 0, ~0u); }
        char name[300]; snprintf(name, sizeof name, "%s/frame%05u.tmxf", capture.folder, flips + 1); FILE* f = fopen(name, "wb"); if (!f) stop("cannot write %s", name); u32 h[4] = { 0x46584D54, 1, (u32)capture.commands.size() / 2, id }; fwrite(h, 1, 16, f); const gpu::State& s = *capture.start;
        fwrite(s.reg, 1, sizeof s.reg, f); fwrite(s.program, 1, 512 * 16, f); fwrite(s.constants, 1, sizeof s.constants, f); fwrite(capture.commands.data(), 4, capture.commands.size(), f); fwrite(screens, 1, sizeof screens, f);
        std::vector<u8> piece(0x100000); auto part = [&](u32 space, u32 offset, u32 ea) { static const u8 none[4096] = {}; bool any = false; for (u32 i = 0, k; i < 0x100000; i += k) { MEMORY_BASIC_INFORMATION x; const bool known = VirtualQuery(g + ea + i, &x, sizeof x); k = known ? (u32)std::min<u64>(0x100000 - i, (u8*)x.BaseAddress + x.RegionSize - (g + ea + i)) : 0x1000; if (known && x.State == MEM_COMMIT && !(x.Protect & (PAGE_NOACCESS | PAGE_GUARD))) memcpy(&piece[i], g + ea + i, k); else memset(&piece[i], 0, k); } for (u32 i = 0; i < 0x100000 && !any; i += 4096) any = memcmp(&piece[i], none, 4096) != 0; if (any) { u32 p[3] = { space, offset, 0x100000 }; fwrite(p, 1, 12, f); fwrite(piece.data(), 1, 0x100000, f); } };      // a game may have mapped more than it has memory for
        for (u32 i = 0; i < kLocalSize >> 20; i++) part(0, i << 20, kLocal + (i << 20)); for (u32 i = 0; i < 0x200; i++) if (ea_of_io[i] != 0xFFFF) part(1, i << 20, (u32)ea_of_io[i] << 20); u32 end[3] = { ~0u, 0, 0 }; fwrite(end, 1, 12, f); fwrite(s.program[512], 1, sizeof s.program - 512 * 16, f); fclose(f); log("frame %u recorded: %zu commands", flips + 1, capture.commands.size() / 2); capture.on = false;
    }
    static std::vector<u32> marks = [] { std::vector<u32> v; if (const char* e = getenv("TMX_CAPTURE_DRAWS")) for (std::string s = e; !s.empty(); s = s.find(',') == s.npos ? "" : s.substr(s.find(',') + 1)) v.push_back((u32)atoi(s.c_str())); return v; }(); static u64 had; static u32 rest; u64 drawn = gpu::chip_stats.draws - had; had = gpu::chip_stats.draws; if (rest) rest--;
    for (size_t i = 0; !rest && !capture.on && i < marks.size(); i++) if (drawn >= marks[i] && drawn < marks[i] + 300) { marks.erase(marks.begin() + (long)i); rest = 300; capture.at.push_back(flips + 2); }
    for (u32 a : capture.at) if (a == flips + 2) { capture.on = true; capture.commands.clear(); if (!capture.start) capture.start = std::make_unique<gpu::State>(); *capture.start = chip; }
}
std::atomic<u32> shots_wanted;                                         // game.h
static void shots(const gpu::Shown& s) {                              // pictures of the running game
    static const char* folder = getenv("TMX_SHOT"); if (!folder || !drawing) return; struct Moment { double at, every; bool seconds, done; }; static std::vector<Moment> list; static bool read; double now = seconds();
    if (!read) { read = true; CreateDirectoryA(folder, nullptr); const char* a = getenv("TMX_SHOT_AT"); for (std::string x = a ? a : "+10s"; !x.empty(); x = x.find(',') == x.npos ? "" : x.substr(x.find(',') + 1)) { bool again = x[0] == '+'; char* end; double v = strtod(x.c_str() + again, &end); list.push_back({ v, again && v > 0 ? v : 0, *end == 's', false }); } }
    static const bool asked = getenv("TMX_SHOT_ASK") != nullptr; if (asked) if (std::string f = std::string(folder) + "/ask.txt"; FILE* q = fopen(f.c_str(), "rb")) {      // TMX_SHOT_ASK=1: a file ask.txt with a name in it asks for a picture of the next flip, +60 for the next 60 pictures
        char n[80]{}; fread(n, 1, sizeof n - 1, q); fclose(q); remove(f.c_str()); if (*n == '+') shots_wanted = (u32)std::max(1, atoi(n + 1)); else { std::string to = std::string(folder) + "/" + n + ".png"; if (gpu::screenshot(s, to.c_str())) log("picture %s", to.c_str()), measure_note("picture taken"); } }
    bool shoot = false; for (Moment& m : list) if (!m.done && (m.seconds ? now >= m.at : flips + 1 >= m.at)) { shoot = true; if (m.every > 0) while (m.at <= (m.seconds ? now : flips + 1)) m.at += m.every; else m.done = true; }
    static const u32 row = [] { const char* e = getenv("TMX_SHOT_ROW"); return e ? (u32)std::max(1, atoi(e)) : 1u; }(); if (shots_wanted) { shots_wanted--; shoot = true; } else if (shoot) shots_wanted = row - 1;      /* TMX_SHOT_ROW: so many pictures one after the other at each moment */ if (!shoot) return; char name[300]; snprintf(name, sizeof name, "%s/shot_%05.1fs_flip%05u.png", folder, now, flips + 1); static const bool as_shown = getenv("TMX_SHOT_WINDOW") != nullptr; RECT r{}; if (as_shown) GetClientRect(gpu::window(), &r);       /* as the window shows it, scaled down */
    if (as_shown && r.right > 0 && r.bottom > 0 ? gpu::window_picture(s, (u32)r.right, (u32)r.bottom, name) : gpu::screenshot(s, name)) log("picture %s", name), measure_note("picture taken"); else log("no picture of flip %u: nothing was drawn there", flips + 1);
}
static void tour() {                                                  // TMX_PICTURE_TOUR=70:resolution=2560x1440,75:effects=gpu,80:scale=2 (seconds after the start : what the menu would change)
    static const char* s = getenv("TMX_PICTURE_TOUR"); double at; char name[32], v[32]; int n = 0; while (s && sscanf(s, "%lf:%31[^=]=%31[^,]%n", &at, name, v, &n) == 3 && seconds() >= at) {
        log("tour: %s = %s from flip %u on", name, v, flips + 1); if (!strcmp(name, "resolution")) gpu::picture_size(gpu::lines_of(v), 0); else if (!strcmp(name, "scale")) gpu::picture_size(~0u, (float)atof(v)); else if (!game.option || !game.option(name, v)) log("tour: there is no such option"); s += n; s = *s == ',' ? s + 1 : nullptr; }
}
// With TMX_CAPTURE_MAIN=1: every surface in main memory that a draw of a recorded picture reads, as it is at the first draw that reads it (SPUs write some of them during the picture; what the recording keeps is the state at its end), one file for each: main_FLIP_OFFSET_FORMAT_WxH_PITCH.bin
static void capture_main() {
    static const bool wanted = getenv("TMX_CAPTURE_MAIN") != nullptr; static u32 frame; static std::vector<u64> kept; if (!wanted) return; if (frame != flips) { frame = flips; kept.clear(); }
    for (u32 u = 0; u < 16; u++) {
        const u32* r = &chip.reg[(0x1A00 + 32 * u) / 4]; const u32 pitch = chip.reg[(0x1840 + 4 * u) / 4] & 0xFFFFF, high = r[6] & 0xFFFF, wide = r[6] >> 16; if (!(r[3] >> 31) || (r[1] & 3) != 2 || !pitch || high < 128) continue;
        const u64 key = (u64)r[0] << 32 | (r[1] & 0xFF00) | (high & 0xFF); if (std::find(kept.begin(), kept.end(), key) != kept.end()) continue; kept.push_back(key);
        char name[300]; snprintf(name, sizeof name, "%s/main_%05u_%X_%02X_%ux%u_%u.bin", capture.folder, flips + 1, r[0], r[1] >> 8 & 255, wide, high, pitch); FILE* f = fopen(name, "wb"); if (!f) continue;
        for (u32 at = r[0], left = pitch * high; left;) { const u32 n = std::min(left, 0x100000 - (at & 0xFFFFF)); if (at >> 20 >= 0x200 || ea_of_io[at >> 20] == 0xFFFF) break; fwrite(g + ((u32)ea_of_io[at >> 20] << 20 | (at & 0xFFFFF)), 1, n, f); at += n; left -= n; } fclose(f);
    }
}
static struct Passed { u32 place, value, came, went, looks; } passed[64]; static u32 passed_count;      // the last labels that the reader waited for, for the log before a stop (lost_way)
static void method(Thread& t, u32 at, u32 x) {
    if (at == 0x1800 && gpu::chip_asked(x)) answer_reports();
    if (at == 0x1800 && x >> 28 == 7 && game.marked) { game.marked(x >> 24 & 15); return; }      // no kind of report of the chip: a mark that the game's own part here put among the commands
    if (capture.on) { if (at == 0x1808 && x) capture_main(); capture.commands.push_back(at); capture.commands.push_back(x); } if (at == 0x1808 && !x) { gpu::Ticks t{ spent[0] }; gpu::chip_method(chip, at, x); } else gpu::chip_method(chip, at, x);
    switch (at) {
    case 0x0100: if (auto* p = photo::hooks.load(); p && x == photo::kFlat) { p->flat(chip); } break;
    case 0x0050: before_label(); _ReadWriteBarrier(); st32(g + control + 8, x); break;
    case 0x0068: { u32 a = semaphore_place(chip(0x60), chip(0x64)); t.on = a; Passed& p = passed[passed_count++ & 63]; p = { a, x, (u32)(__rdtsc() >> 12), 0, 0 }; Waiting w{ ON_LABEL }; for (u32 i = 0; rd(a) != x; i++, p.looks++) { if (i == 1) t.doing = "label"; w.a_little(a, [&] { return rd(a) == x; }); } p.went = (u32)(__rdtsc() >> 12); t.doing = nullptr; if (drawing) { gpu::Ticks k{ spent[3] }; gpu::chip_waited(chip); } break; }
    case 0x0104: before_label(); if ((chip(0x180) & ~7u) == 0x66604208) { u32 a = io_address(0x0F100000 + ((chip(0x180) & 7) ^ 7) * 0x40); if (!a) { log("a notification, but its place is not mapped"); break; } st64(g + a, micros() * 1000); _ReadWriteBarrier(); st64(g + a + 8, 0); } break;   // { time, 0 = done }
    case 0x006C: before_label(); write_label(semaphore_place(chip(0x60), chip(0x64)), x); break;
    case 0x1D70: if (only_progress()) gpu::chip_before_label(chip, true); else before_label(gpu::counting_label && chip(0x1D6C) == gpu::counting_label); write_label(semaphore_place(0, chip(0x1D6C)), (x & 0xFF00FF00) | (x & 0xFF) << 16 | (x >> 16 & 0xFF)); break;
    case 0x1D74: if (only_progress()) gpu::chip_before_label(chip, true); else before_label(); write_label(semaphore_place(0, chip(0x1D6C)), x); break;
    case 0x1800: { const u32 to = chip(0x1A8), o = x & 0xFFFFFF, a = to == 0xBAD68000 ? io_address(0x0E000000 + o) : to == 0xFEED0001 ? io_address(o) : to == 0xFEED0000 ? kLocal + o : reports + (o & 0x7FFF); if (!a) { log("report to %X, which is not mapped", x); break; }      // where to: a window for reports in main memory, main memory itself (an early game waits 0.2 s for each that does not come), graphics memory, the library's own place
        if (drawing && (to == 0xFEED0001 || to == 0xFEED0000)) { if (game.asked) game.asked(a); gpu::chip_ask(x, a); break; } before_label(); u64 samples = 0; gpu::chip_report(chip, x >> 24, samples); write_report(a, samples); break; }
    case 0xE920: case 0xE924: { if (x > 7) stop("flip to screen %u", x); answer_reports(); say_place(); gpu::Shown s{ gpu::LOCAL, screens[x].offset, screens[x].pitch, screens[x].width, screens[x].height }; { gpu::Ticks t{ spent[2] }; if (auto* p = photo::hooks.load()) { gpu::chip_tell(0x100); gpu::light_end(); p->flip(s); } { const double tick = even_moment(); gpu::show_even = tick > 0; gpu::show_moment = tick > 0 ? tick : rate_moment(flips_shown + 1); } gpu::hold_even = even_hold; gpu::hold_picture = rate_hold; gpu::chip_flip(chip, s); } tour(); shots(s); capture_flip(x); while (gpu::window_hooks.held && gpu::window_hooks.held()) { gpu::game_held++; close_when_asked(); Sleep(2); } flip(x); close_when_asked(); break; }
    case 0xEB00: before_label(); if (u32 f = user_handler) interrupt(f, x); break;
    }
}
// What the library writes into the chip before the game's first command. Many games never say these again, for instance with which depth they clear. From memory: only registers whose 0 means nothing sensible, or the wrong end
static void first_registers(gpu::State& s) {
    static const u32 r[][2] = { { 0x1D8C, 0xFFFFFF00 } /* clears: the farthest depth, stencil 0 */, { 0x324, 0x01010101 } /* all components */, { 0xA6C, 0x201 }, { 0xA70, 1 } /* depth: less, written */, { 0x308, 0x207 } /* alpha: always */, { 0x314, 0x00010001 }, { 0x320, 0x80068006 } /* blending: one, nothing, added */, { 0x1830, 0x405 }, { 0x1834, 0x901 } /* faces */,
        { 0x378, 0x1503 } /* logic: copy */, { 0x32C, 0xFF }, { 0x330, 0x207 }, { 0x338, 0xFF }, { 0x33C, 0x1E00 }, { 0x340, 0x1E00 }, { 0x344, 0x1E00 }, { 0x34C, 0xFF }, { 0x350, 0x207 }, { 0x358, 0xFF }, { 0x35C, 0x1E00 }, { 0x360, 0x1E00 }, { 0x364, 0x1E00 } /* stencil: always, kept */, { 0x368, 0x1D01 } /* smooth */, { 0x1828, 0x1B02 }, { 0x182C, 0x1B02 } /* filled */, { 0x1D7C, 0xFFFF0000 } /* all samples */,
        { 0x8C0, 0x10000000 }, { 0x8C4, 0x10000000 }, { 0xA00, 0x10000000 }, { 0xA04, 0x10000000 } /* scissor and viewport: 4096 across and down */, { 0xA20, 0x45000000 }, { 0xA24, 0x45000000 }, { 0xA28, 0x3F000000 }, { 0xA30, 0x45000000 }, { 0xA34, 0x45000000 }, { 0xA38, 0x3F000000 }, { 0x398, 0x3F800000 } /* 2048, 2048, 0.5 and the depths 0 to 1 */, { 0x1EE0, 0x3F800000 }, { 0x3B8, 8 } /* points and lines of one pixel */ };
    for (auto [at, x] : r) s.reg[at >> 2] = x;
}
static void start_drawing() {
    first_registers(chip); chip.memory = &game_memory; for (u32 i = 0; i < 16; i++) chip.reg[(0x1C0C + i * 16) >> 2] = 0x3F800000;                 // vertex values without an array start as 0, 0, 0, 1 (assumed: the console's real defaults are not known)
    if (number("TMX_NULL_GPU", 0)) { log("nothing is drawn (TMX_NULL_GPU)"); return; } gpu::Settings s; s.window = number("TMX_WINDOW", 1) != 0; s.vsync = number("TMX_VSYNC", 1) != 0; s.check = number("TMX_VK_CHECK", 0) != 0; s.fullscreen = number("TMX_FULLSCREEN", 0) != 0; if (const char* x = getenv("TMX_SCALE")) if (atof(x) > 0) s.scale = (float)atof(x); if (const char* x = getenv("TMX_RESOLUTION")) s.lines = gpu::lines_of(x);
    const char* store = getenv("TMX_SHADER_STORE"); gpu::shader_store(store ? store : "build/run/shaders"); gpu::pipes_files(game_file().program_files(), shader_folders()); tell_player = s.window && !getenv("TMX_SECONDS") && !getenv("TMX_HIDDEN_WINDOW");
    if (std::string e = gpu::shader_trouble(); !e.empty()) stop("%s", e.c_str());
    card_thread = GetCurrentThreadId(); card_quiet = quiet; gpu::recorder_begins = [] { place_own("recorder"); }; gpu::window_closes = gpu::pipes_halt; if (gpu::window_asked()) gpu::pipes_halt(); { int x = UNUSED; if (!card.compare_exchange_strong(x, USED)) for (;;) Sleep(1000); } gpu::upscale::home = paths.user + "/upscalers"; gpu::chip_start(chip, s); drawing = gpu::device.device != nullptr; if (drawing && game.card_start) game.card_start(g); if (!drawing) stop("The graphics card or its driver cannot be used: Vulkan 1.3 is needed. A newer driver may help.");
}
u32 chip_offset_of(u32 ea) { u32 o; return to_offset(ea, o) == OK ? o : ~0u; }      // game.h
u32 commands_read() { return control ? io_address(rd(control + 4)) : 0; }      // game.h: where the drawing thread reads
static u32 released(u32 at, u32 back) {                               // how many steps of run_queue's loop lie ahead before PUT or a closed gate: what they draw was written before they were released, that is before now
    u32 put = rd(control), n = 0; for (; at != put && n < 1u << 18; n++) {
        u32 a = io_address(at); if (!a) break; u32 h = rd(a); if ((h & 0xE0000003) == 0x20000000 || (h & 3) == 1) { u32 to = (h & 3) == 1 ? h & 0xFFFFFFFC : h & 0x1FFFFFFC; if (to == at) break; at = to; }
        else if ((h & 3) == 2) { if (back) break; back = at + 4; at = h & 0xFFFFFFFC; } else if ((h & 0xFFFF0003) == 0x00020000) { if (!back) break; at = back; back = 0; } else if (h & 0xA0030003) break; else at += 4 + (h >> 18 & 0x7FF) * 4;
    }
    return n;
}
// Something that is no command where the reader is: what stands there and before it, and around the call it came in by. For the log, before the stop. Then a second look: words that are others now were being written at that moment
void (*lost_more)();                                                  // tests: what a game's part has to say about it
static void say_steps();
static void lost_way(u32 get, u32 back) {
    say_steps(); if (lost_more) lost_more();
    static u32 was[2][160]; const u32 from[2] = { get - 0x100, back - 0x240 }; for (int k = 0; k < 2; k++) for (u32 i = 0; i < 160; i++) { const u32 a = io_address(from[k] + i * 4); was[k][i] = a ? rd(a) : 0; }
    { const u32 now = (u32)(__rdtsc() >> 12); for (u32 i = passed_count > 24 ? passed_count - 24 : 0; i < passed_count; i++) { const Passed& p = passed[i & 63]; log("  the reader waited for label %X to be %X: came %d steps ago, went on after %d, looked %u times", p.place - labels, p.value, (int)(now - p.came), (int)(p.went - p.came), p.looks); } spu_moved_near(labels, labels + 0x1000); }
    log("what the SPUs have moved there last, a step is about 1 us:"); if (const u32 a = io_address(get)) spu_moved_near(a - 0x100, a + 0x100); log("and where the call is:"); if (const u32 a = io_address(back)) spu_moved_near(a - 0x40, a + 0x10);
    Sleep(20); log("graphics commands: the reader is at %X, came by a call before %X, put %X, flips %u", get, back, rd(control), (u32)flips); for (int k = 0; k < (back ? 2 : 1); k++) for (u32 i = 0; i < 160; i += 8) { char b[200]; int n = snprintf(b, sizeof b, "  %8X:", from[k] + i * 4); for (u32 j = 0; j < 8; j++) { const u32 a = io_address(from[k] + (i + j) * 4), now = a ? rd(a) : 0; n += snprintf(b + n, sizeof b - (size_t)n, now == was[k][i + j] ? " %08X" : " %08X!", was[k][i + j]); } log("%s", b); }
}
// The reader's place, for the game to see: behind it it writes again. So not while vertices from there are still to be copied (relay_copy); then it is shown a little later, at the latest before the reader waits for something
static void show_place(u32 get, u32 back) { if (gpu::relay_copies()) { unshown = get; unshown_back = back; return; } unshown = ~0u; _ReadWriteBarrier(); reader_at.store((u64)get << 32 | back, std::memory_order_release); st32(g + control + 4, get); }
static std::atomic<u32> true_get, true_back;                          // where the reader really is, and where it came in by a call
Reader reader_now() { const u32 a = true_get.load(std::memory_order_acquire), b = true_back.load(std::memory_order_acquire); return { io_address(a), b ? io_address(b) : 0, a, rd(control + 4), rd(control) }; }
// For a fault hunt: TMX_SPENT=1 writes FFFFFFFF over every command that the reader has used up (outside of calls), so commands of an earlier picture can never be read a second time without anybody noticing: the program stops at the very place, and the log
// says over which jumps and gates the reader came there. Only for a game that writes all of its commands anew
static const bool spend = [] { const char* e = getenv("TMX_SPENT"); return e && *e == '1'; }(); struct Step { u32 from, to, word, when, waited; }; static Step steps[64]; static u32 step_count;
static void stepped(u32 from, u32 to, u32 word, u32 waited = 0) { steps[step_count++ & 63] = { from, to, word, (u32)(__rdtsc() >> 12), waited }; }
static void used_up(u32 from, u32 to) { if (spend) for (; from < to; from += 4) if (const u32 a = io_address(from)) st32(g + a, ~0u); }
static void say_steps() { const u32 now = (u32)(__rdtsc() >> 12); for (u32 i = step_count > 40 ? step_count - 40 : 0; i < step_count; i++) { const Step& s = steps[i & 63]; log("  the reader %s %X -> %X (%08X), %u steps ago%s", s.from == s.to ? "found a gate open at" : "went", s.from, s.to, s.word, now - s.when, s.waited ? ", it had waited there" : ""); } }
// The jump right behind a flip, read before the flip is done. The console's flip takes no time, ours waits for the screen. A game whose own label stands before the flip takes that label as the end of the picture and
// writes the next one over the jump meanwhile: read afterwards, it is the middle of some new command. 0: no jump, not handed over yet, or a gate, which is to be read when it opens
static u32 jump_behind(u32 at) { if (at == rd(control)) return 0; _ReadWriteBarrier(); const u32 a = io_address(at); if (!a) return 0; const u32 h = rd(a), to = (h & 0xE0000003) == 0x20000000 ? h & 0x1FFFFFFC : (h & 3) == 1 ? h & 0xFFFFFFFC : at; return to == at ? 0 : to; }
// What tells a game how far the chip is: the reference value, the labels in their three ways, a notification, a report
TM_INLINE static bool tells_game(u32 at, u32 n, u32 step) { if (at > 0x1D74) return false; for (u32 m : { 0x50u, 0x6Cu, 0x104u, 0x1800u, 0x1D70u, 0x1D74u }) if (step ? m - at < n * 4 : m == at && n) return true; return false; }
// The same one step earlier: when one of these is about to be written and a flip stands right behind it, its jump is read before the label, because the game may write there from that moment on
static u32 flip_at = ~0u, flip_on; static void jump_behind_label(u32 at) { flip_at = ~0u; if (at == rd(control)) return; _ReadWriteBarrier(); const u32 a = io_address(at); if (!a) return; const u32 h = rd(a); if (h == (1 << 18 | 0xE920) || h == (1 << 18 | 0xE924)) if (at + 4 != rd(control)) if (const u32 to = jump_behind(at + 8)) flip_at = at, flip_on = to; }
static void run_queue(Thread& t) {
    start_drawing(); u32 get = rd(control + 4), back = 0, ahead = 0; reader_at = (u64)get << 32; const bool shelf = gpu::shelf_wanted() || gpu::mirror_wanted();
    for (;;) {
        true_get.store(get, std::memory_order_release); true_back.store(back, std::memory_order_release); if (get == rd(control)) { gpu::relay_copied(); show_place(get, back); t.doing = "graphics commands"; Waiting w{ ON_COMMANDS }; while (get == rd(control)) w.a_little(control, [&] { return get != rd(control); }); t.doing = nullptr; }
        u32 taken = 0; if (!capture.on && (ahead || !shelf)) if (const u32 a = io_address(get)) {      // most commands only set values: as many of them at once as are released, in one piece, and before anybody waits long to hear how far the reader is
            const u32 put = rd(control); u32 bytes = std::min(0x100000 - (get & 0xFFFFF), 0x2000u), headers; if (put > get) bytes = std::min(bytes, put - get); if (const u32 k = gpu::chip_run(chip, g + a, bytes, shelf ? ahead : ~0u, headers, taken)) { if (!back) used_up(get, get + k); get += k; if (shelf) ahead -= headers; show_place(get, back); if (!taken) continue; }
        }
        if (ahead) ahead--; else if (shelf) { ahead = released(get, back); if (ahead) ahead--; gpu::memory_doubt(); }      // new commands came into sight. The next draw looks
        static u32 before, now_at; before = now_at; now_at = get; u32 a = io_address(get); _mm_prefetch((const char*)g + a + 512, _MM_HINT_T0); _mm_prefetch((const char*)g + a + 576, _MM_HINT_T0); if (!a) lost_way(before, back), stop("the graphics commands go on at offset %X, which is not mapped (put %X)", get, rd(control)); u32 h = rd(a);
        if ((h & 0xE0000003) == 0x20000000) { u32 to = h & 0x1FFFFFFC; if (to == get) { gpu::relay_copied(); show_place(get, back); t.doing = "a gate in the graphics commands"; Waiting w{ ON_COMMANDS }; while (rd(a) == h) w.a_little(a, [&] { return rd(a) != h; }); t.doing = nullptr; stepped(get, get, rd(a), 1); continue; } stepped(get, to, h); get = to; say_flipped(); } else if ((h & 3) == 1) stepped(get, h & 0xFFFFFFFC, h), get = h & 0xFFFFFFFC; else if ((h & 3) == 2) { if (back) lost_way(get, back), stop("a second call inside graphics commands at %X", get); back = get + 4; stepped(get, h & 0xFFFFFFFC, h); get = h & 0xFFFFFFFC; }
        else if ((h & 0xFFFF0003) == 0x00020000) { if (!back) lost_way(get, 0), stop("a return without a call in graphics commands at %X", get); stepped(get, back, h); get = back; back = 0; }
        else if (h & 0xA0030003) lost_way(get, back), stop("graphics command %08X at %X is not one", h, get);
        else {
            u32 at = h & 0xFFFC, n = h >> 18 & 0x7FF, step = h & 0x40000000 ? 0 : 4, i = taken; at += taken * step; if (get != flip_at) flip_at = ~0u; if (tells_game(at, n - i, step)) jump_behind_label(get + 4 + n * 4); const u32 onward = at == 0xE920 || at == 0xE924 ? get == flip_at ? flip_on : jump_behind(get + 4 + n * 4) : 0; if (onward) flip_at = ~0u; const u32 p = !n || capture.on ? 0 : (get & 0xFFFFC) != 0xFFFFC ? a + 4 : io_address(get + 4);
            if (p && (p & 0xFFFFF) + n * 4 <= 0x100000) for (; i < n; i++, at += step) { const u32 k = gpu::chip_values(chip, at, step, g + p + i * 4, n - i); i += k; at += k * step; if (i == n) break; method(t, at & 0xFFFC, rd(p + i * 4)); }
            else for (; i < n; i++, at += step) { u32 p = io_address(get + 4 + i * 4); if (!p) stop("graphics commands run out of mapped memory at %X", get); method(t, at & 0xFFFC, rd(p)); } if (!back) used_up(get, get + 4 + n * 4); get += 4 + n * 4; if (onward) { stepped(get, onward, 0x20000000 | onward); get = onward; if (ahead) ahead--; say_flipped(); }
        }
        show_place(get, back);
    }
}
static void run_vblank(Thread& t) {
    u64 next = micros(); for (;;) { next += 16683; u64 now = micros(); if (next > now) sleep_micros(next - now); else next = now; vblanks++; SetEvent(vblank_event); if (u32 f = vblank_handler) guest_call(t.cpu, f, { 1 }); }  // 59.94 a second
}

// ---- writing commands: { begin, end, current, function for a full buffer }
static u32 room(Ppu& c, u32 context, u32 words) { if ((u32)ld32(g + context + 8) + words * 4 > (u32)ld32(g + context + 4)) guest_call(c, (u32)ld32(g + context + 12), { context, words }); u32 at = rd(context + 8); st32(g + context + 8, at + words * 4); return at; }
static u32 buffer, buffer_size, segment;                              // the default queue: a ring of segments
static u64 next_segment(Ppu& c, u8* m) {
    u32 x = A(0), begin = rd(x), current = rd(x + 8), k = (begin - buffer) / segment, n = (k + 1) % (buffer_size / segment), to = buffer + n * segment + (n ? 0 : 0x1000), from, offset; to_offset(to, offset); to_offset(buffer + n * segment, from);
    u32 here; to_offset(current, here); st32(m + control, here); self(c).doing = "room for graphics commands";   // the reader comes up to the jump at most, so it is inside the next segment only if it is a lap behind
    auto inside = [&] { const u64 r = reader_at; const u32 get = (u32)(r >> 32), back = (u32)r; return get - from < segment || back && back - from < segment; };      // the second: it is in a called list and comes back into this segment. Its own place alone says nothing then
    for (u32 i = 0; inside(); i++) wait_a_little(i, control + 4, [&] { return !inside(); }); self(c).doing = nullptr; st32(m + current, 0x20000000 | offset); _ReadWriteBarrier(); st32(m + control, offset);
    st32(m + x, to); st32(m + x + 4, buffer + (n + 1) * segment - 4); st32(m + x + 8, to); return OK;
}
// Windows also counts a page as written when it is read for the first time, or again after it was taken out of the working set. An image would then lose what the chip drew: so all pages are touched and locked.
static void keep_present(u32 at, u32 size) {
    SIZE_T low, high; if (GetProcessWorkingSetSize(GetCurrentProcess(), &low, &high)) SetProcessWorkingSetSize(GetCurrentProcess(), low + size + (16u << 20), std::max(high, low + size + (512u << 20)));
    if (!VirtualLock(g + at, size)) { log("graphics memory cannot be locked (Windows error %lu)", GetLastError()); for (u32 p = 0; p < size; p += 0x1000) *(volatile u8*)(g + at + p) = 0; }
}
LIB(_cellGcmInitBody) {
    u32 size = A(1), io_size = A(2), io = A(3); if (area) return OK; memset(ea_of_io, 0xFF, sizeof ea_of_io); memset(io_of_ea, 0xFF, sizeof io_of_ea); if (!commit(kLocal, kLocalSize)) stop("Windows has no memory left for graphics"); keep_present(kLocal, kLocalSize);
    area = library_memory.take(0x20000, 0x1000); config = area; control = area + 0x1040; labels = area + 0x2000; device = area + 0x3000; reports = area + 0x8000; first_context = area + 0x100; vblank_event = CreateEventW(nullptr, TRUE, FALSE, nullptr); if (u64 r = map_io(io, 0, io_size)) return r;
    st32(m + config, kLocal); st32(m + config + 4, io); st32(m + config + 8, kLocalSize); st32(m + config + 12, io_size); st32(m + config + 16, 650000000); st32(m + config + 20, 500000000); for (u32 i = 0; i < 0x1000; i += 4) st32(m + labels + i, 0x1337C0D3); st32(m + labels + 0x10, 0);      // label 1 is the library's own: 0 = no flip is under way, and none is before the first
    for (u32 i = 0; i < 2048 * 16; i += 16) { st64(m + reports + i, ~0ull); st32(m + reports + i + 8, 0); st32(m + reports + i + 12, ~0u); }
    buffer = io; buffer_size = size; segment = 0x8000; static u32 f = native_descriptor(next_segment); st32(m + first_context, io + 0x1000); st32(m + first_context + 4, io + segment - 4); st32(m + first_context + 8, io + 0x1000); st32(m + first_context + 12, f); st32(m + A(0), first_context); st32(m + control, 0x1000); st32(m + control + 4, 0x1000); st32(m + control + 8, 0);
    thread_start(thread_create("graphics", 0, 0, 0, 0x20000, false, run_queue)); thread_start(thread_create("graphics interrupts", 0, 0, 0, 0x20000, false, run_interrupts)); thread_start(thread_create("vertical sync", 0, 0, 0, 0x20000, false, run_vblank)); return OK;
}
LIB(cellGcmGetConfiguration) { memcpy(m + A(0), m + config, 24); return OK; }
LIB(cellGcmGetControlRegister) { return control; }
LIB(cellGcmGetLabelAddress) { return labels + (A(0) & 0xFF) * 16; }
LIB(cellGcmGetReportDataLocation) { u32 k = A(0); if (A(1) == 1) { u32 a = io_address(0x0E000000 + k * 16); return a ? ld32(m + a + 8) : 0; } return ld32(m + reports + (k & 0x7FF) * 16 + 8); }
LIB(cellGcmGetNotifyDataAddress) { u32 a = io_address(0x0F100000); return a ? a + A(0) * 0x40 : 0; }
// For a game that writes its pictures into two buffers in turn, and each ends with a jump into the other (GameFunctions::reader_leaves knows the place). It has just released picture N and now starts N+1 in the buffer of N-1. After a long picture the reader sleeps at the
// end of N-1, where that jump is. The console's reader is gone within a microsecond; ours takes up to a millisecond to wake, the game had written over the jump by then, and the reader ran on into half of picture N+1:
// the flip of N was never carried out (the game waited for ever), or the reader met something that is no command. So the game waits here until the reader has left.
static void reader_leaves() {
    static u32 end; u32 last = end; end = rd(control); auto left = [&] { u32 get = rd(control + 4); return last - get > 0x100; }; if (!last || last == end || left()) return;   // last == end: nothing new was released, so the reader has nothing to read
    u64 since = micros(); for (u32 i = 0; !left(); i++) { if (micros() - since > 10000000) { log("the reader of the graphics commands does not leave %X (it is at %X): the game goes on", last, rd(control + 4)); return; } wait_a_little(i, control + 4, left); }
}
LIB(cellGcmAddressToOffset) { u32 o; if (u64 r = to_offset(A(0), o)) return r; if (game.reader_leaves && game.reader_leaves(c)) reader_leaves(); st32(m + A(1), o); return OK; }
LIB(cellGcmIoOffsetToAddress) { u32 a = io_address(A(0)); if (!a) return GCM_FAILURE; st32(m + A(1), a); return OK; }
LIB(cellGcmMapEaIoAddress) { return map_io(A(0), A(1), A(2)); }
LIB(cellGcmMapEaIoAddressWithFlags) { return map_io(A(0), A(1), A(2)); }
LIB(cellGcmUnmapEaIoAddress) { u32 p = A(0) >> 20; AcquireSRWLockExclusive(&map_lock); u16 i = io_of_ea[p]; if (i != 0xFFFF) { io_of_ea[p] = 0xFFFF; if (i < 0x200) ea_of_io[i] = 0xFFFF; show_tables(p, i, 1); } ReleaseSRWLockExclusive(&map_lock); gpu::mirror_moved(); return i == 0xFFFF ? GCM_FAILURE : OK; }   // one megabyte: the game takes a mapping back piece by piece
LIB(cellGcmUnmapIoAddress) {                                           // (offset): the whole mapping that begins there
    const u32 io = A(0) >> 20; if (A(0) & 0xFFFFF || io >= 0x200) return GCM_FAILURE; AcquireSRWLockExclusive(&map_lock); const u32 n = ea_of_io[io] == 0xFFFF ? 0 : mapped_size[io]; mapped_size[io] = 0;
    for (u32 i = io; i < io + n; i++) if (const u16 e = ea_of_io[i]; e != 0xFFFF) { ea_of_io[i] = 0xFFFF; if (io_of_ea[e] == i) io_of_ea[e] = 0xFFFF; show_tables(e, i, 1); } ReleaseSRWLockExclusive(&map_lock); if (n) gpu::mirror_moved(); return n ? OK : GCM_FAILURE;
}
LIB(cellGcmGetOffsetTable) {                                           // { megabyte of an address -> of its offset, and back }, 16 bits each, FFFF: nothing. They stay right when the mapping changes
    AcquireSRWLockExclusive(&map_lock); if (!shown_tables) { if (!(shown_tables = library_memory.take(0x2400, 16))) stop("no memory for the table of offsets"); show_tables(0, 0, 0x1000); } ReleaseSRWLockExclusive(&map_lock); st32(m + A(0), shown_tables); st32(m + A(0) + 4, shown_tables + 0x2000); return OK;
}
LIB(cellGcmGetTiledPitchSize) { for (u32 e = 0x100; e <= 0x10000; e *= 2) for (u32 k : { 8, 10, 12, 13, 14 }) { u32 p = e * k / 8; if (p >= 0x200 && p != 0x280 && p != 0x340 && p != 0x380 && p != 0x680 && p <= 0x10000 && A(0) <= p) return p; } return 0; }
LIB(cellGcmGetDefaultCommandWordSize) { return 0x400; }
LIB(cellGcmGetDefaultSegmentWordSize) { return 0x100; }
LIB(cellGcmSetDefaultFifoSize) { log("queue size %X, segment %X", A(0), A(1)); return OK; }
LIB(cellGcmSetDisplayBuffer) { if (A(0) > 7) return GCM_FAILURE; screens[A(0)] = { A(1), A(2), A(3), A(4) }; log("screen %u: offset %X, pitch %u, %ux%u", A(0), A(1), A(2), A(3), A(4)); return OK; }
LIB(cellGcmSetFlipMode) { flip_mode = A(0); if (game.display_set) game.display_set(g); return OK; }        // the last thing the game does when it sets up the display
LIB(cellGcmGetFlipStatus) { while (gpu::window_hooks.held && gpu::window_hooks.held()) { gpu::game_held++; Sleep(2); } return flip_status; }   // held here too: the game asks 250000 times (688398) and then believes that the chip hangs
LIB(cellGcmSetFlipStatus) { flip_status = 0; return OK; }
LIB(cellGcmResetFlipStatus) { flip_status = 1; return OK; }
LIB(cellGcmSetVBlankHandler) { vblank_handler = A(0); return OK; }
LIB(cellGcmSetFlipHandler) { flip_handler = A(0); return OK; }
LIB(cellGcmGetLastFlipTime) { return last_flip; }                     // microseconds, the system's clock
LIB(cellGcmSetGraphicsHandler) { if (A(0)) log("a function for errors of the graphics chip at %X: never called, ours has none", A(0)); return OK; }
LIB(cellGcmSetDebugOutputLevel) { return OK; }
LIB(cellGcmGetReport) { return ld32(m + reports + (A(1) & 0x7FF) * 16 + 8); }      // (kind, number): the answer as the chip wrote it; the kind only says what was asked
LIB(cellGcmMapMainMemory) {  // (address, bytes, offset*): the first free piece of the table that is long enough
    u32 ea = A(0), n = A(1) >> 20; if (ea & 0xFFFFF || A(1) & 0xFFFFF || !n) return GCM_FAILURE;
    for (u32 p = 0, run = 0; p < 0xE0; p++) { run = ea_of_io[p] == 0xFFFF ? run + 1 : 0; if (run == n) { u32 io = (p + 1 - n) << 20; if (u64 r = map_io(ea, io, A(1))) return r; st32(m + A(2), io); return OK; } } return GCM_FAILURE;
}
LIB(cellGcmSetUserHandler) { user_handler = A(0); return OK; }
LIB(cellGcmSetTileInfo) { return OK; }                                // tiles and zcull only change how fast the console's chip is; but pictures in main memory lie there in another order: gpu::main_tile. Told so far only by cellGcmSetTile
LIB(cellGcmBindTile) { return OK; }
LIB(cellGcmUnbindTile) { return OK; }
LIB(cellGcmSetInvalidateTile) { return A(0) > 14 ? 0xFFFFFFFF80210003ull : OK; }      // (number): this tile is no longer in use
LIB(cellGcmBindZcull) { return OK; }
LIB(cellGcmUnbindZcull) { return OK; }
// (number, place 0 or 1, offset, bytes, bytes of a line, kind of packing, first tag, bank): the two above in one. That there are 15 tiles, that offset and size are multiples of 64 KB, and the error numbers are from memory and not checked
LIB(cellGcmSetTile) {
    if (A(0) > 14 || A(6) > 0x7FF || A(7) > 3) return 0xFFFFFFFF80210003ull; if (A(1) > 1) return 0xFFFFFFFF80210002ull; if ((A(2) | A(3)) & 0xFFFF) return 0xFFFFFFFF80210004ull;      // invalid value, enum, alignment
    log("tile %u: %s memory at %X, %X bytes, %u bytes a line", A(0), A(1) ? "main" : "graphics", A(2), A(3), A(4)); if (A(1)) gpu::main_tile(A(0), A(2), A(3), A(4), A(7)); return OK;
}
LIB(cellGcmSetZcull) { return OK; }
LIB(_cellGcmSetFlipCommand) { if (game.flip) game.flip(m); rate_turn(); flips_asked++; rate_asked(flips_asked); u32 id = A(1), at = room(c, A(0), 2); st32(m + at, 1 << 18 | 0xE920); st32(m + at + 4, id); return OK; }
// The older calls, with the queue as the first argument. SetFlip: that it writes the same command as the one above is from memory. SetWaitFlip: the chip waits at label 1 until it is 0; that this is the library's own label for flips is
// known from games that write the wait themselves, the exact words that the console's library writes here are from memory and not checked. Our flip is done when the reader is behind it, so nothing ever has to wait there
LIB(cellGcmSetFlip) { if (A(1) > 7) return GCM_FAILURE; return lib__cellGcmSetFlipCommand(c, m); }
LIB(cellGcmSetWaitFlip) { u32 at = room(c, A(0), 6); const u32 w[6] = { 1 << 18 | 0x60, 0x66606660, 1 << 18 | 0x64, 0x10, 1 << 18 | 0x68, 0 }; for (u32 i = 0; i < 6; i++) st32(m + at + i * 4, w[i]); return OK; }
LIB(_cellGcmSetFlipCommandWithWaitLabel) { if (game.flip) game.flip(m); rate_turn(); flips_asked++; rate_asked(flips_asked);
    u32 id = A(1), label = A(2), value = A(3), at = room(c, A(0), 8); u32 w[8] = { 1 << 18 | 0x60, 0x66606660, 1 << 18 | 0x64, label * 16, 1 << 18 | 0x68, value, 1 << 18 | 0xE920, id }; for (u32 i = 0; i < 8; i++) st32(m + at + i * 4, w[i]); return OK;
}
}
