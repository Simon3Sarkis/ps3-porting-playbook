// SPU threads: every one is a host thread with 256 KB of local store that runs translated code. Here are the channels, the transfers between local
// store and guest memory (MFC), the reservations SPUs share with the PPU, the events, and the system calls for threads and groups.
//
// - A transfer happens inside the command, so a tag is complete unless one of its lists has stopped at a stall mark.
// - Reservations: ppu.h's version numbers catch every conditional store, comparing all 128 bytes catches plain stores and transfers.
//   A conditional store writes only the 16-byte parts it changes, each at once, and never undoes a plain store that lands meanwhile.
// - A raw SPU is a SpuThread without a group: the PPU works it by hand, through registers. Its local store is guest memory at E0000000 + number * 100000, see "raw SPUs" below.
// - A waiting SPU looks for a moment, rests for a while (waits.h), then sleeps on `poke`. Conditional stores and transfers into the line wake it; a plain PPU store is seen within 1 ms.
#include <map>
#include <unordered_map>
#include <array>
#include <tmx/spu.h>
#include "game.h"
#include "rt.h"
#include "waits.h"
#include "sound_watch.h"
#include <algorithm>
#include <utility>
#pragma comment(lib, "synchronization.lib")

namespace tmx { extern bool (*spu_recognise)(Spu&, const u8*, u32); }
namespace tmx::rt {
enum : u32 { EV_TAG = 1, EV_STALL = 2, EV_MAILBOX = 0x10, EV_DECREMENTER = 0x20, EV_SIGNAL2 = 0x100, EV_SIGNAL1 = 0x200, EV_LOST = 0x400 };
constexpr u32 LS = 0x40000; constexpr u64 USER_KEY = 0xFFFFFFFF53505501ull, RUN_KEY = 0xFFFFFFFF53505500ull;
struct Segment { u32 kind, at, size, from; };                         // 1 copy, 2 fill
struct Command { u32 op, lsa, eah, eal, size; };
#ifndef TMX_SPU_MFC                                                   // spu.h keeps these beside the registers when translated code writes them itself
struct SpuMfc { u32 lsa, eah, eal, size, tag, tag_mask, tag_update, stalled, atomic_value; bool tag_ready, atomic_ready; };
#endif
struct Group; struct RawSpu;
struct SpuThread {
    Spu c; u8* ls; Group* group; RawSpu* raw; u32 index, id; char name[40]; std::vector<Segment> image; u32 entry; u64 args[4]; u32 status; HANDLE host;
#ifdef TMX_SPU_MFC
    SpuMfc& mfc = c.mfc;
#else
    SpuMfc mfc;
#endif
    u32 stall_news; std::deque<Command> behind[32];          // commands of a tag that wait for the program to acknowledge a stall
    bool reserved; u32 line, version, same; alignas(32) u8 kept[128];
    u32 mask, latched, windows; u64 dec_from; u32 dec_value; bool dec_armed;
    SRWLOCK lock; std::deque<u32> in; u32 out, sig[2]; bool out_full, sig_full[2]; u32 sig_or; u32 ports[64];   // lock: what other threads change
    volatile LONG poke; volatile bool sleeps; volatile u64 poked_at; std::atomic<u32> sleeps_on; std::atomic<bool> dying; Doing doing; u64 moved, commands;
    volatile u64 idle, idle_from;                                     // for TMX_STATS: ticks in which the program only waited, and since when it does now (0: it works)
    struct Sent { u32 pc, link, op, lsa, ea, size, tag, when; } sent[256]; u32 sent_count;     // the last transfers, for looking into a stop. when: the processor's own counter in steps of 4096 (to ask Windows or Linux for the time cost 4 % of an SPU's work); milliseconds in the file
    u64 code_map[4];                                                  // a bit for every KB of local store in which code of a loaded program lies
};
struct Group {
    u32 id; char name[40]; u32 count; s32 priority; u32 kind; SpuThread* t[8]; enum State { EMPTY, READY, RUNNING } state; u32 running, cause, status; bool ended, joining; u32 on_run, on_exception, on_module;
};
struct RawSpu {                                                       // what lies at E0000000 + number * 100000: local store, and from +40000 on the registers, of which there are only these
    SpuThread* t; u32 number; std::atomic<bool> made, runs; SRWLOCK gate = SRWLOCK_INIT; u32 lsa, eah, eal, size, mask, npc; bool has_npc;      // gate: one access at a time
    u32 bytes, pieces, from, low;                                     // the load that is under way, for the log
};
constexpr u32 RAW_AT = 0xE0000000, RAW_STEP = 0x100000, RAW_COUNT = 5; static RawSpu raws[RAW_COUNT];
static SRWLOCK all_lock = SRWLOCK_INIT; static CONDITION_VARIABLE group_ended = CONDITION_VARIABLE_INIT; static std::map<u32, Group*> groups; static u32 group_ids = 0x04000100;
static SpuThread* made[64]; static std::atomic<u32> made_count; static std::vector<SpuThread*> spare; static thread_local SpuThread* mine;   // SpuThread objects are never freed, so anyone may look at them
std::atomic<u32> line_sleepers;
struct AllLocked { AllLocked() { AcquireSRWLockExclusive(&all_lock); } ~AllLocked() { ReleaseSRWLockExclusive(&all_lock); } };
struct Shared { SpuThread& t; explicit Shared(SpuThread& x) : t(x) { AcquireSRWLockExclusive(&t.lock); } ~Shared() { ReleaseSRWLockExclusive(&t.lock); } };
// How a task gets to an SPU that sleeps. Counted for TMX_STATS: sleeps, how many of them somebody ended, and how long the thread then took until it ran
static struct Handover { std::atomic<u64> sleeps, woken, ticks, worst, rests; } handover;
static const bool counted = getenv("TMX_STATS") != nullptr;
static void poke(SpuThread& t) { if (counted && t.sleeps && !t.poked_at) t.poked_at = __rdtsc(); InterlockedIncrement(&t.poke); WakeByAddressAll((void*)&t.poke); }
std::string spu_handover() {
    static u64 was[4]; static u64 at; const u64 s = handover.sleeps, w = handover.woken, k = handover.ticks, r = handover.rests, worst = handover.worst.exchange(0), now = micros(); std::string x; char b[200];
    if (at) { const double sec = (double)(now - at) / 1e6; snprintf(b, sizeof b, "a second: %.0f rests, %.0f sleeps, %.0f woken by somebody, who then ran after %.1f us (at most %.0f)", (double)(r - was[3]) / sec, (double)(s - was[0]) / sec, (double)(w - was[1]) / sec, w > was[1] ? (double)(k - was[2]) / (double)(w - was[1]) / ticks_per_micro : 0., (double)worst / ticks_per_micro); x = b; }
    was[0] = s; was[1] = w; was[2] = k; was[3] = r; at = now; return x;
}
static void idles(SpuThread& t) { if (!t.idle_from) t.idle_from = __rdtsc(); }
static void works(SpuThread& t) { if (u64 x = t.idle_from) { t.idle = t.idle + (__rdtsc() - x); t.idle_from = 0; } }
struct Idle { SpuThread& t; explicit Idle(SpuThread& x) : t(x) { idles(t); } ~Idle() { works(t); } };
std::string spu_load() {                                              // how much of the time since the last call each SPU did not wait: "SPU name 71 %, ..."
    static u64 was[64], at; u64 now = __rdtsc(); std::string s; char b[80];
    for (u32 i = 0, n = made_count; i < n && i < 64; i++) if (SpuThread* t = made[i]) { u64 from = t->idle_from, x = t->idle + (from && from < now ? now - from : 0); if (at && t->host && t->moved) { snprintf(b, sizeof b, "%s%s %.0f %%", s.empty() ? "" : ", ", t->name, 100 - 100 * std::clamp((double)(s64)(x - was[i]) / (now - at), 0.0, 1.0)); s += b; } was[i] = x; } at = now; return s;
}
const char* spu_name() { return mine ? mine->name : nullptr; }
u64 sound::engine_idle() {                                            // SPU5 is the sound engine's
    static const double per_micro = ticks_per_micro; u64 now = __rdtsc(); for (u32 i = 0, n = made_count; i < n && i < 64; i++) if (SpuThread* t = made[i]; t && !strncmp(t->name, "SPU5", 4)) { u64 from = t->idle_from; return (u64)((t->idle + (from && from < now ? now - from : 0)) / per_micro); } return 0;
}

// ---- lines
void line_changed(u32 ea, u32 size) {                                 // called after a store when line_sleepers is not 0
    for (u32 i = 0, n = made_count; i < n; i++) if (SpuThread* t = made[i]) { u32 l = t->sleeps_on; if (l != ~0u && l + 128 > ea && l < ea + size) poke(*t); }
}
// A plain store that counts although it may write what was there already. On the console every store into a line ends the reservations on it; here a plain one is only seen by what it changes. A game that wakes its SPUs by writing
// one and the same word into the line they wait on was heard once and never again (found in a job manager of a game's own: AAAAAAAA for every job, from the main thread and as a label from the graphics chip). To be called behind the store
void line_written(u32 ea) {
    volatile LONG* line = (volatile LONG*)&line_version(ea); u32 v; do v = line_read(ea); while (InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v);
    InterlockedExchange(line, (LONG)(v + 2)); if (line_sleepers.load(std::memory_order_relaxed)) line_changed(ea & ~127u, 128);
}
static const bool flush_way = [] { const char* e = getenv("TMX_FLUSH"); return !e || *e != '0'; }();
static bool same_line(const u8* a, const u8* b) { __m256i x = _mm256_setzero_si256(); for (u32 i = 0; i < 128; i += 32) x = _mm256_or_si256(x, _mm256_xor_si256(_mm256_loadu_si256((const __m256i*)(a + i)), _mm256_loadu_si256((const __m256i*)(b + i)))); return _mm256_testz_si256(x, x); }
// Sony's libraries put work up with plain stores (cellSpursReadyCountStore: one byte), which nobody sees but the processor of the console. An SPU that slept noticed them when its time was over, a millisecond late:
// in one game 20,000 times in half a minute, and the main thread stood still meanwhile. So import_call looks after each call of such a library. TMX_LINES=0: not
// 16 bytes that the graphics chip writes into a line which SPUs change with reservations, in one piece and never between an SPU's look and its store. In several plain steps a 0 that was a 0 before could not be seen, and an SPU that was just taking the
// signal before it wrote "taken" over the new one: 570 of 20,000 were lost in the test, and a game that starts its SPUs with a report stood still for ever
void line_put16(u32 ea, const void* from) {
    volatile LONG* line = (volatile LONG*)&line_version(ea); u32 v; do v = line_read(ea); while (InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v);
    _mm_store_si128((V*)(g + (ea & ~15u)), _mm_loadu_si128((const V*)from)); InterlockedExchange(line, (LONG)(v + 2)); if (line_sleepers.load(std::memory_order_relaxed)) line_changed(ea & ~127u, 128);
}
void lines_looked_at() {
    static const bool off = [] { const char* e = getenv("TMX_LINES"); return e && *e == '0'; }(); if (off) return; if (!flush_way) _mm_mfence();
    for (u32 i = 0, n = made_count; i < n; i++) if (SpuThread* t = made[i]) { const u32 l = t->sleeps_on; if (l != ~0u && !same_line(g + l, t->kept)) poke(*t); }
}
// Who sleeps on a line says so first and looks at the line once more then; who writes must have written before looking for sleepers. The fence for that stands here, 10 ns for a transfer. At the sleeper FlushProcessWriteBuffers, which interrupts every core of the PC each time, stays until the fences alone have been reviewed: TMX_FLUSH=0 leaves it out (no difference in speed was measured)
TM_INLINE void changed(u32 ea, u32 size) { if (!flush_way) _mm_mfence(); if (line_sleepers.load(std::memory_order_relaxed)) line_changed(ea, size); }
TM_INLINE void copy_line(u8* to, const u8* from) { for (u32 i = 0; i < 128; i += 16) _mm_store_si128((V*)(to + i), _mm_load_si128((const V*)(from + i))); }
// All 128 bytes as they stood at one moment, as an SPU gets them. The number tells of conditional stores only; a plain store that comes during the copy is seen by looking again: whoever stores first an address and then a count must not be read as the new count with the old address. Not seen: a value that changes and changes back, and another SPU's plain PUT of the line that stands still between both looks
static u32 read_line(u32 ea, u8* to) { for (;;) { u32 v = line_read(ea); copy_line(to, g + ea); _ReadWriteBarrier(); if (!same_line(g + ea, to)) continue; _ReadWriteBarrier(); if (*(volatile u32*)&line_version(ea) == v) return v; } }
static bool line_lost(SpuThread& t) { return *(volatile u32*)&line_version(t.line) != t.version || !same_line(g + t.line, t.kept); }
// Gates in a line that an SPU writes in one piece (PUTLLC, PUTLLUC): the line counts as there at once on the console, here it comes in pieces of 16 bytes. The pieces with a gate go last, the first gate last of all, or the reader is through while the rest is still old. For plain transfers: put_behind_gate. A bit for each piece
static u32 gates(u32 ea) {
    const u32 word = shut_gate(ea); if (!word) return 0; const V swap = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), first = _mm_setr_epi32(0, 4, 8, 12); u32 r = 0;
    for (u32 i = 0; i < 128; i += 16) r |= (u32)(_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_shuffle_epi8(_mm_load_si128((const V*)(g + ea + i)), swap), _mm_add_epi32(_mm_set1_epi32((int)(word + i)), first))) != 0) << (i >> 4); return r;
}
static bool put_conditional(SpuThread& t, u32 ea, const u8* from) {
    if (!t.reserved || t.line != ea) return false; volatile LONG* line = (volatile LONG*)&line_version(ea); u32 v = t.version;
    if (InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v) return false;
    if (!same_line(g + ea, t.kept)) { InterlockedExchange(line, (LONG)v); return false; }
    const u32 gate = gates(ea); for (u32 k = 0; k < 16; k++) {
        const u32 at = k < 8 ? k : 15 - k, i = at * 16; if ((gate >> at & 1) != k >> 3) continue;
        V was = _mm_load_si128((const V*)(t.kept + i)), now = _mm_loadu_si128((const V*)(from + i)), stays = _mm_cmpeq_epi8(was, now); if (_mm_movemask_epi8(stays) == 0xFFFF) continue;
        alignas(16) s64 cur[2]; _mm_store_si128((V*)cur, was);
        for (;;) {                                                    // bytes that are not what they were belong to a plain store that came just now: they win
            V x = _mm_load_si128((const V*)cur), keep = _mm_or_si128(stays, _mm_xor_si128(_mm_cmpeq_epi8(x, was), _mm_set1_epi32(-1))); alignas(16) s64 y[2]; _mm_store_si128((V*)y, _mm_blendv_epi8(now, x, keep));
            if (InterlockedCompareExchange128((volatile LONG64*)(g + ea + i), y[1], y[0], cur)) break;
        }
    }
    InterlockedExchange(line, (LONG)(v + 2)); return true;
}
static void put_always(u32 ea, const u8* from) {
    volatile LONG* line = (volatile LONG*)&line_version(ea); u32 v; do v = line_read(ea); while (InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v);
    if (const u32 gate = gates(ea)) [[unlikely]] { for (u32 k = 0; k < 16; k++) { const u32 at = k < 8 ? k : 15 - k; if ((gate >> at & 1) == k >> 3) { _ReadWriteBarrier(); _mm_store_si128((V*)(g + ea + at * 16), _mm_loadu_si128((const V*)(from + at * 16))); } } } else copy_line(g + ea, from);
    InterlockedExchange(line, (LONG)(v + 2));
}

// ---- which translated program is in local store. Known by where its bytes come from; whatever overwrites other code makes that code unknown,
// and unknown code is interpreted, so a mistake here costs time only.
static u32 image_low = ~0u, image_high; static std::vector<u8> image_page;     // for every 4 KB of guest memory from image_low on: 0 no program's code lies in it, k + 1 that of program k alone, 255 several
static bool maps_code(const SpuThread& t, u32 at, u32 size) { for (u32 k = at >> 10, e = (at + size - 1) >> 10; k <= e; k++) if (t.code_map[k >> 6] >> (k & 63) & 1) return true; return false; }
static bool maps_image(u32 ea, u32 size) { if (ea >= image_high || ea + size <= image_low) return false; for (u32 k = (std::max(ea, image_low) - image_low) >> 12, e = (std::min(ea + size, image_high) - 1 - image_low) >> 12; k <= e; k++) if (image_page[k]) return true; return false; }
static void map_code(SpuThread& t) {
    memset(t.code_map, 0, sizeof t.code_map);
    for (u32 k = 0; k < t.c.loaded_count; k++) { auto& l = t.c.loaded[k]; for (u32 i = 0; i < l.program->run_count; i++) {
        u32 a = std::max(l.program->runs[i][0] + l.bias, l.lo), b = std::min(l.program->runs[i][1] + l.bias, l.hi); if (a >= b || a >= LS) continue;    // only what is left of it: after a large program most of local store would count as code for good, and every transfer be looked at
        u32 x = a >> 10, y = std::min((b - 1) >> 10, 255u);
        for (u32 w = x >> 6; w <= y >> 6; w++) t.code_map[w] |= (w == x >> 6 ? ~0ull << (x & 63) : ~0ull) & (w == y >> 6 ? ~0ull >> (63 - (y & 63)) : ~0ull); } }
}
static bool touches_code(const SpuProgram& p, u32 bias, u32 at, u32 size, u32& from, u32& to) { for (u32 i = 0; i < p.run_count; i++) { from = std::max(at, p.runs[i][0] + bias); to = std::min(at + size, p.runs[i][1] + bias); if (from < to) return true; } return false; }
u32 spu_place(const SpuProgram& p) { return game.spu_place ? game.spu_place(p) : p.guest; }
struct ImageAt { u32 begin, size; }; static std::vector<ImageAt> images;                     // where in guest memory the code of every program stands (as in kSpuList), side by side: they are looked through for every piece of code
// Programs from files of their own (tools/scan/spu_files.py), which the game reads to a place that nobody knows beforehand: the first transfer whose bytes are in such a file tells it. Until then transfers of 256 bytes and more are compared by one look into a table each
struct Wanderer { u32 number; std::vector<u8> code; std::map<std::array<u64, 2>, u32> at; }; static std::vector<Wanderer> wanderers; static std::atomic<u32> wandering{ 0 }; static SRWLOCK wander_lock = SRWLOCK_INIT;
static void look_for_wanderers(u32 ea, u32 size) {
    if (size < 256 || ea & 15) return; const u8* p = g + ea; std::array<u64, 2> x; memcpy(&x, p + 128, 16); for (Wanderer& w : wanderers) {
        auto i = w.at.find(x); if (i == w.at.end() || images[w.number].size || i->second < 128) continue; const u32 from = i->second - 128; if (from >= w.code.size() || memcmp(p, &w.code[from], std::min<size_t>(size, w.code.size() - from))) continue;
        AcquireSRWLockExclusive(&wander_lock); if (ImageAt& a = images[w.number]; !a.size) { a.begin = ea - from; const u32 n = (u32)w.code.size(); for (u32 k = a.begin >> 12; k <= (a.begin + n - 1) >> 12; k++) image_page[k] = image_page[k] || w.number >= 254 ? 255 : (u8)(w.number + 1); image_high = std::max(image_high, a.begin + n); _ReadWriteBarrier(); a.size = n; wandering--; log("SPU program %s stands at %X", kSpuList[w.number]->name, a.begin); } ReleaseSRWLockExclusive(&wander_lock);
    }
}
// A program is known by where its bytes come from. Not seen: what is put back from a copy (a task of SPURS that had to make room), and of a program into whose middle something was written only the larger half stays known. So before the interpreter begins, the code itself is
// compared with the images: at most once for each time it begins
static bool recognise(Spu& c, const u8* ls, u32 pc) {
    for (u32 k = 0; k < c.loaded_count; k++) if (pc >= c.loaded[k].lo && pc < c.loaded[k].hi) return false;      // known, but nobody can enter there
    if (static const char* folder = getenv("TMX_SPU_STRANGE"); folder) { static std::atomic<u32> had[8]; bool fresh = false; for (auto& h : had) { u32 none = 0; if (h == pc + 1) break; if (h.compare_exchange_strong(none, pc + 1)) { fresh = true; break; } }      // TMX_SPU_STRANGE=folder: the local store at the first eight addresses where code begins that nobody knows
        if (fresh) spu_keep(ls, c.r, (std::string(folder) + "/strange" + std::to_string(pc)).c_str()); }
    auto same = [&](const SpuProgram& q, const u8* image, u32 bias) {
        const u32 lo = q.lo + bias, hi = q.hi + bias; if (pc < lo || pc >= hi || hi > LS || memcmp(ls + pc, image + (pc - lo), 4)) return false; auto equal = [&](u32 a, u32 b) { return !memcmp(ls + a, image + (a - lo), b - a); };
        u32 from = pc, to = pc + 4; while (from > lo) { const u32 n = std::min(from - lo, 64u); if (!equal(from - n, from)) break; from -= n; } while (to < hi) { const u32 n = std::min(hi - to, 64u); if (!equal(to, to + n)) break; to += n; }
        if (to - from < 256 && to - from < hi - lo) return false; spu_load(c, &q, bias, from, to); map_code(*(SpuThread*)((u8*)&c - offsetof(SpuThread, c))); return true; };
    for (u32 i = 0; i < kSpuProgramCount; i++) if (images[i].size && kSpuList[i]->guest && !kSpuList[i]->relocatable && same(*kSpuList[i], g + images[i].begin, 0)) return true;
    std::array<u64, 2> x; memcpy(&x, ls + (pc & ~15u), 16);
    // One that may stand anywhere and came along in a larger copy (a job's whole room, put back): every 16 bytes of those programs in a table, made at the first question
    static const auto& moved = *[] { auto& t = *new std::unordered_multimap<u64, std::pair<u32, u32>>; for (u32 i = 0; i < kSpuProgramCount; i++) if (images[i].size && kSpuList[i]->guest && kSpuList[i]->relocatable) for (u32 k = 0; k + 16 <= images[i].size; k += 16) { std::array<u64, 2> b; memcpy(&b, g + images[i].begin + k, 16); if (b[0] | b[1]) t.emplace(b[0] * 0x9E3779B97F4A7C15 ^ b[1], std::pair{ i, k }); } return &t; }();
    if (x[0] | x[1]) { auto [i, end] = moved.equal_range(x[0] * 0x9E3779B97F4A7C15 ^ x[1]); for (; i != end; ++i) { const SpuProgram& q = *kSpuList[i->second.first]; const u32 bias = (pc & ~15u) - i->second.second - q.lo; if ((pc & ~15u) >= i->second.second && !(bias & 15) && same(q, g + images[i->second.first].begin, bias)) return true; } }
    for (Wanderer& w : wanderers) if (auto i = w.at.find(x); i != w.at.end()) { const SpuProgram& q = *kSpuList[w.number]; if ((pc & ~15u) >= i->second + (q.lo & 15) && same(q, w.code.data(), (pc & ~15u) - i->second - q.lo)) return true; }
    return false;
}
static u32 image_of(u32 ea, u32 size) {                                // the one program whose code can lie there, ~0: several can, or none does
    u32 r = 0; for (u32 k = (std::max(ea, image_low) - image_low) >> 12, e = (std::min(ea + size, image_high) - 1 - image_low) >> 12; k <= e; k++) if (u32 x = image_page[k]) { if (x == 255 || (r && r != x)) return ~0u; r = x; } return r - 1;
}
static u64 loaded_sum(const Spu& c) { u64 h = c.loaded_count; for (u32 k = 0; k < c.loaded_count; k++) { auto& l = c.loaded[k]; h = (h ^ (u64)(uintptr_t)l.program ^ (u64)l.bias << 40) * 0x9E3779B97F4A7C15 ^ h >> 29; h = (h ^ l.lo ^ (u64)l.hi << 32) * 0x9E3779B97F4A7C15 ^ h >> 29; } return h; }
static void code_arrives(SpuThread& t, u32 at, u32 ea, u32 size) {    // before the copy. Mostly it is the same job once more, and nothing changes
    if (ea < image_high && ea + size > image_low) if (u32 i = image_of(ea, size); i != ~0u) {       // the same program where it stands already, and nothing else there: everything below would only take it out and put it back
        const SpuProgram& q = *kSpuList[i]; u32 bias = at - (ea - images[i].begin) - q.lo; bool there = false, alone = true;
        if (ea < images[i].begin + images[i].size && ea + size > images[i].begin && (!bias || (q.relocatable && !(bias & 15)))) {
            u32 its = 0; for (u32 k = 0; k < t.c.loaded_count; k++) { auto& l = t.c.loaded[k]; if (l.program == &q && l.bias == bias) { if (at >= l.lo && at + size <= l.hi) there = true, its = k; } else if (l.lo < at + size && l.hi > at) alone = false; }
            if (there && alone) { t.c.loaded[its].used = ++t.c.clock; return; } }
    }
    struct Map { SpuThread& t; u64 was; ~Map() { if (loaded_sum(t.c) != was) map_code(t); } } map{ t, loaded_sum(t.c) }; Spu& c = t.c; const SpuProgram* p = nullptr; u32 bias = 0, a, b;
    if (ea < image_high && ea + size > image_low) for (u32 i = 0; i < kSpuProgramCount && !p; i++) {
        if (!spu_is_ours(i)) continue;
        u32 begin = images[i].begin; if (ea >= begin + images[i].size || ea + size <= begin) continue; const SpuProgram& q = *kSpuList[i];
        u32 shift = at - (ea - begin) - q.lo; if (!shift || (q.relocatable && !(shift & 15))) { p = &q; bias = shift; } else { static std::atomic<bool> said[256]; if (!said[i & 255].exchange(true)) log("%s: program %s arrives at %X, not where it was linked: interpreted if it runs there", t.name, q.name, at); }   // also said when a transfer reads past the end of another program
    }
    for (u32 k = 0; k < c.loaded_count; k++) {
        auto& l = c.loaded[k]; if ((l.program == p && l.bias == bias) || !touches_code(*l.program, l.bias, at, size, a, b)) continue;
        u32 lo = std::max(at, l.lo), hi = std::min(at + size, l.hi); bool equal = true; for (u32 i = 0; i < l.program->run_count && equal; i++) { a = std::max(lo, l.program->runs[i][0] + l.bias); b = std::min(hi, l.program->runs[i][1] + l.bias); if (a < b && memcmp(t.ls + a, g + ea + (a - at), b - a)) equal = false; }
        if (!equal) { u32 n = c.loaded_count; spu_overwritten(c, k, at, at + size); if (c.loaded_count < n) k--; }
    }
    if (!p) return; bool joins = false; for (u32 k = 0; k < c.loaded_count; k++) { auto& l = c.loaded[k]; joins |= l.program == p && l.bias == bias && at <= l.hi && at + size >= l.lo; }      // more of it, or a part that had been overwritten
    if (joins || touches_code(*p, bias, at, size, a, b)) spu_load(c, p, p->relocatable ? bias : 0, at, at + size);      // only what has arrived counts: a program comes in several pieces, and until the last one is there something else stands in its place
}

// ---- for a fault hunt: TMX_WATCH=ADDRESS:BYTES,... (hexadecimal) logs every access of an SPU to these places of main memory, with what is there afterwards. The first 100,000
static struct Watch { std::vector<std::pair<u32, u32>> at; std::atomic<u32> told{ 0 }; Watch() { for (const char* s = getenv("TMX_WATCH"); s && *s;) { char* e; u32 a = (u32)strtoul(s, &e, 16), n = *e == ':' ? (u32)strtoul(e + 1, &e, 16) : 4; at.push_back({ a, n }); s = *e == ',' ? e + 1 : e; if (*e && *e != ',') break; } } } watch;
extern const bool watching; const bool watching = !watch.at.empty();                              // threads.cpp asks for the conditional stores of the game's threads
void watched_store(u32 ea, u32 n, u64 x, bool ok, u32 lr) { for (auto [a, k] : watch.at) if (ea < a + k && a < ea + n && watch.told++ < 100000) log("watch %X: %s %llX at %X, link %X", a, ok ? "the thread stores" : "the thread could not store", x, ea, lr); }
// TMX_WATCH_KEEP=87:FOLDER: from this second on the first 12 of these accesses also leave the SPU's whole memory and registers there (spu_keep). Parts of the game are in these files: never pass them on
static void keep_at_watch(SpuThread& t, const char* what) {
    static const char* const e = getenv("TMX_WATCH_KEEP"); static const double from = e ? atof(e) : 0; static const char* const folder = e && strchr(e, ':') ? strchr(e, ':') + 1 : nullptr; static std::atomic<u32> kept; if (!folder || seconds() < from) return;
    const u32 k = kept++; if (k < 12) { char name[320]; snprintf(name, sizeof name, "%s/ls_%02u_%c_%X.bin", folder, k, *what, t.c.at); spu_keep(t.ls, t.c.r, name); }
}
static void watched(SpuThread& t, const char* what, u32 ea, u32 n) {
    for (auto [a, k] : watch.at) if (ea < a + k && a < ea + n && watch.told++ < 100000) { std::string w; char b[16]; for (u32 i = a & ~3u; i < a + k && i < (a & ~3u) + 64; i += 4) { snprintf(b, sizeof b, " %08X", (u32)ld32(g + i)); w += b; } { static const bool names = getenv("TMX_WATCH_CODE") != nullptr; if (names) { w += " | code:"; for (u32 k = 0; k < t.c.loaded_count; k++) { const auto& l = t.c.loaded[k]; char q[96]; snprintf(q, sizeof q, " %s@%X-%X/%llu", l.program->name, l.lo, l.hi, (unsigned long long)(t.c.clock - l.used)); w += q; } } log("watch %X: %s %s %X, %X bytes (at %X):%s", a, t.name, what, ea, n, t.c.at, w.c_str()); keep_at_watch(t, what); } }
}
// TMX_PUTS=FILE (tests): where the programs of the SPUs write to in main memory: program, first and last address of each stretch (pieces nearer than 4 KB are one), how often, bytes. Written every 5 s
static struct Puts { const char* to = getenv("TMX_PUTS"); SRWLOCK m = SRWLOCK_INIT; std::map<std::pair<const char*, u32>, std::pair<u32, u64>> pages; u64 next = 0; } puts_;
static void put_seen(SpuThread& t, u32 ea, u32 n) {
    const char* name = "?"; for (u32 k = 0; k < t.c.loaded_count; k++) { auto& l = t.c.loaded[k]; if (t.c.at >= l.lo && t.c.at < l.hi) name = l.program->name; }
    AcquireSRWLockExclusive(&puts_.m); auto& p = puts_.pages[{ name, ea >> 12 }]; p.first++; p.second += n; if (const u64 now = micros(); now > puts_.next) { puts_.next = now + 5000000; if (FILE* f = fopen(puts_.to, "w")) { const char* was = nullptr; u32 a = 0, e = 0, c = 0; u64 z = 0; auto out = [&] { if (was) fprintf(f, "%s %X %X %u %llu\n", was, a << 12, (e + 1 << 12) - 1, c, z); };
        for (auto& [k, v] : puts_.pages) { if (k.first != was || k.second > e + 1) { out(); was = k.first; a = k.second; c = 0; z = 0; } e = k.second; c += v.first; z += v.second; } out(); fclose(f); } } ReleaseSRWLockExclusive(&puts_.m);
}
#define WATCH(...) do { if (!watch.at.empty()) [[unlikely]] watched(__VA_ARGS__); } while (0)

// ---- transfers
[[noreturn]] static void leave() { ExitThread(0); }                   // the host stack below holds translated code only
static void end_thread(SpuThread& t);
void spu_sleep(SpuThread& t, LONG seen, bool on_line, u64 us);
static void die_if_told(SpuThread& t) { if (t.dying.load(std::memory_order_relaxed)) { end_thread(t); leave(); } }
static void copy(u8* to, const u8* from, u32 n) {                     // ascending, whole elements: who waits for the last word finds the rest there
    switch (n) { case 1: *(volatile u8*)to = *from; return; case 2: *(volatile u16*)to = *(const u16*)from; return; case 4: *(volatile u32*)to = *(const u32*)from; return; case 8: *(volatile u64*)to = *(const u64*)from; return; }
    for (; n >= 32; n -= 32, to += 32, from += 32) _mm256_storeu_si256((__m256i*)to, _mm256_loadu_si256((const __m256i*)from)); if (n) _mm_storeu_si128((V*)to, _mm_loadu_si128((const V*)from));
}
static void signal(SpuThread& t, u32 k, u32 x) { { Shared s(t); t.sig[k] = t.sig_or >> k & 1 && t.sig_full[k] ? t.sig[k] | x : x; t.sig_full[k] = true; } poke(t); }
}
namespace tmx { static void keep_beside_log(const rt::SpuThread& t); }
namespace tmx::rt {
// Local store of a raw SPU, its own too, by its address in main memory. The one it belongs to may be running: what it holds for code is looked at when it starts, not here
static void transfer_raw(SpuThread& t, bool put, u32 lsa, u32 ea, u32 n) {
    u32 k = (ea - RAW_AT) / RAW_STEP, o = ea % RAW_STEP; if (ea >= 0xF0000000) stop("%s: transfer to %X, an SPU of its group: a raw SPU has none (at %X)", t.name, ea, t.c.at); if (k >= RAW_COUNT || !raws[k].made) stop("%s: transfer to %X, no such raw SPU (at %X)", t.name, ea, t.c.at);
    if (o + n > LS) stop("%s: transfer to %X, a register of raw SPU %u: that is not written yet (at %X)", t.name, ea, k, t.c.at);
    if (put) { static std::atomic<bool> said; if (maps_code(*raws[k].t, o, n) && !said.exchange(true)) log("%s writes %X bytes to %X, where or beside which raw SPU %u has code: new code is only noticed at its next start", t.name, n, ea, k); copy(g + ea, t.ls + lsa, n); _ReadWriteBarrier(); changed(ea, n); }
    else { if (n >= 64 && maps_code(t, lsa, n)) code_arrives(t, lsa, ea, n); copy(t.ls + lsa, g + ea, n); }
}
// An SPU writes a piece of the graphics commands, up to 16 KB in one transfer, and the gate at its beginning (a jump to itself, where the chip waits) is written over with it. On the console the chip is too slow to be behind the gate before the rest has come;
// our reader was there: it found the commands of an earlier picture, drew nonsense and wrote into memory that was not its own (a game stopped in its own checks after 80 to 120 seconds). So the 16 bytes with the gate go last, after a whole list too
struct Last16 { u32 ea; alignas(16) u8 b[16]; }; static thread_local std::vector<Last16> held_gates; static thread_local bool in_list;
static void open_gates() { if (held_gates.empty()) return; _ReadWriteBarrier(); for (Last16& x : held_gates) { _mm_store_si128((V*)(g + x.ea), _mm_load_si128((const V*)x.b)); changed(x.ea, 16); } held_gates.clear(); }
static bool put_behind_gate(const u8* from, u32 ea, u32 n) {           // false: no gate there, nothing was done
    for (u32 i = 0, end = std::min(n, 128u); i < end; i += 16) {
        const V there = _mm_load_si128((const V*)(g + ea + i)); if (!_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_and_si128(there, _mm_set1_epi32((int)0x030000E0)), _mm_set1_epi32(0x20)))) continue;      // no word that begins with 001 and ends with 00 (console's order): not a jump
        bool gate = false; for (u32 k = 0; k < 16; k += 4) if (const u32 shut = shut_gate(ea + i + k)) gate |= (u32)ld32(g + ea + i + k) == shut; if (!gate) continue;
        if (i) copy(g + ea, from, i); if (n > i + 16) copy(g + ea + i + 16, from + i + 16, n - i - 16); Last16 x; x.ea = ea + i; memcpy(x.b, from + i, 16); held_gates.push_back(x); if (!in_list) open_gates(); return true;
    }
    return false;
}
static void transfer(SpuThread& t, bool put, u32 lsa, u32 eah, u32 ea, u32 n) {
    if (!n) return; lsa &= LS - 1; bool whole = !((lsa | ea | n) & 15) && n <= 0x4000, part = n < 16 && !(n & (n - 1)) && !(ea & (n - 1)) && ((lsa ^ ea) & 15) == 0;
    if ((!whole && !part) || lsa + n > LS || eah) keep_beside_log(t), stop("%s: transfer of %X bytes between %X and %X_%08X, which the console refuses (at %X)", t.name, n, lsa, eah, ea, t.c.at);
    t.moved += n; u8* there = g + ea;
    if (ea >= RAW_AT) {                                               // the local store and signal registers of the group's threads, from F0000000 on
        if (ea < 0xF0000000 || t.raw) { transfer_raw(t, put, lsa, ea, n); return; }
        u32 k = (ea >> 20) & 0xFF, o = ea & 0xFFFFF; if (k >= t.group->count || !t.group->t[k]) stop("%s: transfer to %X, no such SPU", t.name, ea); SpuThread& o_ = *t.group->t[k];
        if (put && n == 4 && (o == 0x5400C || o == 0x5C00C)) { signal(o_, o == 0x5C00C, (u32)ld32(t.ls + lsa)); return; } if (o + n > LS) stop("%s: transfer to %X, which is not local store", t.name, ea); there = o_.ls + o;
        if (put && maps_code(o_, o, n)) { static std::atomic<bool> told; if (!told.exchange(true)) log("%s writes %X bytes over code of %s, at %X", t.name, n, o_.name, o); }
        if (put) copy(there, t.ls + lsa, n); else copy(t.ls + lsa, there, n); return;
    }
    if (put) { if (!(n >= 16 && !(ea & 15) && put_behind_gate(t.ls + lsa, ea, n))) copy(there, t.ls + lsa, n); _ReadWriteBarrier(); WATCH(t, "writes", ea, n); if (puts_.to) [[unlikely]] put_seen(t, ea, n); changed(ea, n); } else {
#ifdef TMX_LOOK_ALWAYS                                                // for the test "spuarrivals": without the maps the same must come out
        code_arrives(t, lsa, ea, n);
#else
        if (wandering.load(std::memory_order_relaxed)) look_for_wanderers(ea, n);
        if (maps_code(t, lsa, n) || maps_image(ea, n)) code_arrives(t, lsa, ea, n);
#endif
        copy(t.ls + lsa, there, n); WATCH(t, "reads", ea, n); }
}
static bool run_list(SpuThread& t, u32 tag, Command& k) { struct In { In() { in_list = true; } ~In() { in_list = false; open_gates(); } } in;             // false: it stopped at a stall mark, k is what remains
    while (k.size >= 8) {
        const u8* e = t.ls + (k.eal & (LS - 8)); u32 head = (u32)ld32(e), n = head & 0x7FFF, ea = (u32)ld32(e + 4); k.eal += 8; k.size -= 8;
        transfer(t, !(k.op & 0x40), (k.lsa & ~15u) | (ea & 15), k.eah, ea, n); k.lsa = ((k.lsa & ~15u) + (n + 15 & ~15u));
        if (head >> 31) { t.mfc.stalled |= 1u << tag; t.stall_news |= 1u << tag; return false; }
    }
    return true;
}
static void command(SpuThread& t, u32 op) {
    op &= 0xFF; Command k{ op, t.mfc.lsa, t.mfc.eah, t.mfc.eal, t.mfc.size }; u32 tag = t.mfc.tag & 31; t.commands++; u32 ea = k.eal & ~127u; if (op != 0xD0) { t.same = 0; works(t); t.sent[t.sent_count++ & 255] = { t.c.at, spu::w0(t.c, 0), op, k.lsa, k.eal, k.size, tag, (u32)(__rdtsc() >> 12) }; }
    switch (op) {
    case 0xD0: {
        if (k.eah || ea >= 0xF0000000) stop("%s: reservation at %X_%08X", t.name, k.eah, ea); alignas(32) u8 now[128]; const u8* there = g + ea; u32 v = read_line(ea, now); const bool was = t.reserved, at_line = was && t.line == ea, as_it_was = at_line && t.version == v && same_line(now, t.kept);
        if (as_it_was) { if (++t.same == 3) idles(t); if (t.same > 32) { rest_arm(there); if (same_line(there, now)) rest((u64)(2 * ticks_per_micro)); } if (t.same > 300) { LONG seen = t.poke; die_if_told(t); spu_sleep(t, seen, true, 1000); v = read_line(ea, now); } } else { t.same = 0; works(t); }
        if (was && !(t.latched & EV_LOST) && !(at_line ? as_it_was : !line_lost(t))) t.latched |= EV_LOST;      // the reservation before this one was lost already, only nobody had looked yet
        if (!as_it_was) WATCH(t, "reserves", ea, 128);
        t.reserved = true; t.line = ea; t.version = v; memcpy(t.kept, now, 128); memcpy(t.ls + (k.lsa & (LS - 128)), now, 128); t.mfc.atomic_value = 4; t.mfc.atomic_ready = true; return;
    }
    case 0xB4: { const bool mine = t.reserved && t.line == ea; bool ok = put_conditional(t, ea, t.ls + (k.lsa & (LS - 128))); if (!ok && mine) t.latched |= EV_LOST; t.reserved = false;      // it fails because somebody was quicker, and that is what the event says: programs go to wait for it at once
        t.mfc.atomic_value = !ok; t.mfc.atomic_ready = true; WATCH(t, ok ? "changes" : "could not change", ea, 128); if (ok) changed(ea, 128); return; }
    case 0xB0: case 0xB8: put_always(ea, t.ls + (k.lsa & (LS - 128))); if (t.reserved && t.line == ea) t.reserved = false; if (op == 0xB0) { t.mfc.atomic_value = 2; t.mfc.atomic_ready = true; } WATCH(t, "replaces", ea, 128); changed(ea, 128); return;
    case 0xC0: case 0xC8: case 0xCC: _mm_mfence(); return;
    case 0xA0: case 0xA1: case 0xA2: transfer(t, true, k.lsa, k.eah, k.eal, 4); return;
    case 0x80: case 0x81: case 0x82: case 0x89: case 0x8D: case 0x8E: case 0x8F: return;       // hints for the cache
    }
    u32 base = op & ~0x17u; if (base != 0x20 && base != 0x40) stop("%s: transfer command %X (at %X)", t.name, op, t.c.at);
    if (t.mfc.stalled >> tag & 1 && op & 7) { t.behind[tag].push_back(k); return; }
    if (!(op & 4)) transfer(t, base == 0x20, k.lsa, k.eah, k.eal, k.size); else if (!run_list(t, tag, k)) t.behind[tag].push_front(k);
}
static void acknowledge(SpuThread& t, u32 tag) {
    tag &= 31; if (!(t.mfc.stalled >> tag & 1)) return; t.mfc.stalled &= ~(1u << tag); auto& q = t.behind[tag];
    while (!q.empty()) { Command k = q.front(); q.pop_front(); if (!(k.op & 4)) transfer(t, !(k.op & 0x40), k.lsa, k.eah, k.eal, k.size); else if (!run_list(t, tag, k)) { q.push_front(k); return; } }
}

// ---- events
static u32 decrementer(SpuThread& t) { return t.dec_value - (u32)(timebase() - t.dec_from); }
static u32 pending(SpuThread& t, u32 of) {
    if (of & EV_LOST && t.reserved && line_lost(t)) { t.latched |= EV_LOST; t.reserved = false; }
    if (t.dec_armed && (s32)decrementer(t) < 0) { t.latched |= EV_DECREMENTER; t.dec_armed = false; }
    u32 x = t.latched | (t.stall_news ? EV_STALL : 0) | (t.mfc.tag_ready ? EV_TAG : 0); if (of & (EV_MAILBOX | EV_SIGNAL1 | EV_SIGNAL2)) { Shared s(t); x |= (t.in.empty() ? 0 : EV_MAILBOX) | (t.sig_full[0] ? EV_SIGNAL1 : 0) | (t.sig_full[1] ? EV_SIGNAL2 : 0); }
    return x & of;
}
void spu_sleep(SpuThread& t, LONG seen, bool on_line, u64 us) {       // until poked, at most `us` (0 = no limit); may return early. seen: t.poke from before the caller looked for the last time, or a poke in between would be lost
    if (on_line) { t.sleeps_on = t.line; line_sleepers++; if (flush_way) FlushProcessWriteBuffers(); }   // after this every processor's stores so far can be seen, and later ones see that we sleep
    if (counted) { t.poked_at = 0; t.sleeps = true; handover.sleeps++; }
    if (!t.dying && !(on_line && line_lost(t))) WaitOnAddress((volatile VOID*)&t.poke, &seen, 4, us ? (DWORD)std::max<u64>(1, us / 1000) : INFINITE);
    if (counted) { t.sleeps = false; if (const u64 from = t.poked_at) { const u64 d = __rdtsc() - from; handover.woken++; handover.ticks += d; if (d > handover.worst) handover.worst = d; } }
    if (on_line) { t.sleeps_on = ~0u; line_sleepers--; }
}
static const u64 patience = [] { const char* e = getenv("TMX_PATIENCE"); return e ? strtoull(e, nullptr, 10) : processors() >= 16 ? 200ull : 20ull; }();            // microseconds to rest before sleeping: a resting thread keeps its processor, and with few of them that may be the one the awaited thread needs
// For a fault hunt: TMX_UNRUNG=1 names the words of main memory that changed under a sleeping SPU without anybody poking it (a plain store of a game's thread): it notices them only when its time is over, up to a millisecond late
static const bool unrung = getenv("TMX_UNRUNG") != nullptr;
static void unrung_news(SpuThread& t, u32 line, u64 slept) {
    static SRWLOCK lock = SRWLOCK_INIT; static std::map<u32, std::array<u64, 3>> seen; static u64 n; AcquireSRWLockExclusive(&lock);
    for (u32 i = 0; i < 128; i += 4) if (memcmp(g + line + i, t.kept + i, 4)) { auto& x = seen[line + i]; if (!x[0]++) log("UNRUNG: %s slept on %X, and %08X became %08X at %X (waits at %X)", t.name, line, (u32)ld32(t.kept + i), (u32)ld32(g + line + i), line + i, t.c.at); x[1] += slept; x[2] = std::max(x[2], slept); }
    if (++n % 1000 == 0) for (auto& [a, x] : seen) log("UNRUNG %X: %llu times, the sleep was %.0f us long on average, at most %llu", a, x[0], (double)x[1] / x[0], x[2]);
    ReleaseSRWLockExclusive(&lock);
}
// A thread of the game often stands and waits for the answer of a raw SPU, and that answer takes 5 microseconds. Stepping aside while it rested, the raw SPU had to queue for a processor in 4 % of the questions, 46 microseconds each, a third of all that waiting. TMX_RAW_STAYS=0: it steps aside like the others
static const bool raw_stays = [] { const char* e = getenv("TMX_RAW_STAYS"); return !(e && *e == '0'); }();
template <class F> static void wait_until(SpuThread& t, const char* what, bool line, bool dec, F ready) {   // ready() is asked by this thread only
    for (int i = 0; i < 40; i++) { if (ready()) return; for (int k = 0; k < 8; k++) _mm_pause(); }
    Idle rests(t); if (counted) handover.rests++; t.doing = what; {                                                 // others poke this thread from here on; a store that just misses that is seen at the next look
        struct On { SpuThread& t; bool on; On(SpuThread& x, bool y) : t(x), on(y) { if (on) { t.sleeps_on = t.line; line_sleepers++; } } ~On() { if (on) { t.sleeps_on = ~0u; line_sleepers--; } } } on(t, line && t.reserved);
        if (rest_until(&t.poke, patience, [&] { return t.dying.load(std::memory_order_relaxed) || ready(); }, !(t.raw && raw_stays)) && !t.dying) { t.doing = nullptr; return; }
    }
    for (;;) {
        die_if_told(t); LONG seen = t.poke; if (ready()) break; u64 us = 0; if (line && t.reserved) us = 1000;
        if (dec && t.dec_armed) { s32 left = (s32)decrementer(t); u64 d = left <= 0 ? 1 : (u64)left * 10 / 798 + 1; if (d < 1500) { rest_until(&t.poke, d, [&] { return t.poke != seen || t.dying; }); continue; } d -= 1000; us = us ? std::min(us, d) : d; }
        const u64 from = unrung ? micros() : 0; if (t.poke == seen) spu_sleep(t, seen, line && t.reserved, us);
        if (unrung && line && t.reserved && t.poke == seen && !same_line(g + t.line, t.kept)) unrung_news(t, t.line, micros() - from);
    }
    t.doing = nullptr;
}
static bool tags_done(SpuThread& t) { u32 open = t.mfc.tag_mask & t.mfc.stalled; return t.mfc.tag_update == 2 ? !open : t.mfc.tag_update == 1 ? !t.mfc.tag_mask || t.mfc.tag_mask != open : true; }

// ---- what a thread sends to PPU queues
static void user_event(SpuThread& t, u32 x) {
    if (t.raw) stop("%s writes %X to its interrupt mailbox: an interrupt on the PPU, which is not written yet (at %X)", t.name, x, t.c.at);
    u32 code = x >> 24, value = x & 0xFFFFFF; if (!t.out_full) stop("%s: event %X without its data (at %X)", t.name, x, t.c.at); u32 data = t.out; t.out_full = false; u64 r;
    if (code < 128) { u32 port = code & 63, q; { Shared s(t); q = t.ports[port]; } r = q ? event_send(q, USER_KEY, t.id, (u64)port << 32 | value, data) : ENOTCONN_; if (r == ESRCH_) r = ENOTCONN_; }
    else if (code == 128 || code == 192) { if (value > 63) r = EINVAL_; else { Ppu c{}; c.r[3] = data; c.r[4] = 1ull << value; r = find_syscall(87)(c, g); } } else stop("%s: event of kind %X (at %X)", t.name, code, t.c.at);
    if (code < 64 || code == 128) { Shared s(t); t.in.push_back((u32)r); }
}

// ---- life of threads and groups
static void fresh(SpuThread& t) {                                     // what a program finds when it begins, but for its registers, mailboxes and signals
    t.mfc = {}; t.stall_news = 0; for (auto& q : t.behind) q.clear(); t.reserved = false; t.same = 0; works(t); t.mask = t.latched = 0; t.dec_value = 0xFFFFFFFF; t.dec_from = timebase(); t.dec_armed = false; t.moved = t.commands = 0;
}
static void start_image(SpuThread& t) {
    Spu& c = t.c; memset(&c, 0, sizeof c); memset(t.code_map, 0, sizeof t.code_map); c.ls = t.ls; c.thread = &t; memset(t.ls, 0, LS); fresh(t);
    { Shared s(t); t.in.clear(); t.out_full = false; }          // not the signals: one that came between the making of the group and its start is there when the program asks (on the console the thread that starts it often goes first, here it may be later)
    for (auto& s : t.image) if (s.kind == 1) { code_arrives(t, s.at, s.from, s.size); memcpy(t.ls + s.at, g + s.from, s.size); } else if (s.kind == 2) for (u32 i = 0; i + 4 <= s.size; i += 4) st32(t.ls + s.at + i, s.from);
    for (int i = 0; i < 4; i++) c.r[3 + i] = _mm_set_epi64x((s64)t.args[i], 0); c.r[1] = _mm_set_epi32(LS - 16, 0, 0, 0);
}
static void no_signals(SpuThread& t) { Shared s(t); t.sig_full[0] = t.sig_full[1] = false; t.sig[0] = t.sig[1] = 0; }
static void end_thread(SpuThread& t) {                                // by the thread itself, as the last thing it does
    t.doing = nullptr; if (t.raw) { t.raw->runs = false; return; } AllLocked l; Group& o = *t.group; if (--o.running) return; for (SpuThread* x : o.t) if (x) no_signals(*x); o.state = Group::READY; o.ended = true; if (!o.cause) { o.cause = 2; o.status = 0; } log("%s: all threads of the group have ended (cause %u, status %X)", t.name, o.cause, o.status);
    WakeAllConditionVariable(&group_ended);
}
static void tell_to_die(Group& o, SpuThread* but) { for (u32 i = 0; i < o.count; i++) if (o.t[i] && o.t[i] != but) { o.t[i]->dying = true; poke(*o.t[i]); } }
static DWORD WINAPI spu_main(void* p) { ULONG keep = 1 << 16; SetThreadStackGuarantee(&keep);      // so that a stack that is used up can still be told (failure.cpp: crash)
   
    SpuThread& t = *(SpuThread*)p; mine = &t; wchar_t w[48]; swprintf_s(w, L"%hs", t.name); SetThreadDescription(GetCurrentThread(), w); place_thread(true); place_own(strncmp(t.name, "raw", 3) ? t.name : nullptr);
    // TMX_SPU_FIRST=1: these threads before all others. They wake sooner then (16 to 25 us instead of 50, 4 threads), but push aside the main and the drawing thread: a picture took 10.5 instead of 9.6 ms
    { const char* e = getenv("TMX_SPU_FIRST"); if (e && *e == '1') SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); }
    spu::enter_spu_float_mode(); spu_run(t.c, t.ls, t.entry, kSpuExit); end_thread(t); return 0;
}
static SpuThread* thread_of(u32 id) { auto i = groups.find(id & ~7u); return i == groups.end() || (id & 7) >= i->second->count ? nullptr : i->second->t[id & 7]; }   // all_lock held
static Group* group_of(u32 id) { auto i = groups.find(id); return i == groups.end() ? nullptr : i->second; }

static SpuThread* another(u8* ls) {                                   // all_lock held
    SpuThread* t = new (_aligned_malloc(sizeof(SpuThread), 64)) SpuThread{}; t->ls = ls; if (!t->ls || made_count == 64) stop("no room for another SPU thread"); InitializeSRWLock(&t->lock); t->sleeps_on = ~0u; made[made_count] = t; made_count++; return t;
}
static void find_images() {                                           // all_lock held. Only the programs of the game's program that runs, and those of the console's libraries (spu_is_ours)
    if (image_low != ~0u) return; images.resize(kSpuProgramCount); image_low = ~0u;
    for (u32 i = 0; i < kSpuProgramCount; i++) if (spu_is_ours(i) && !kSpuList[i]->guest) for (auto& d : game_file().data) {      // guest 0: from a file of its own
        const SpuProgram& q = *kSpuList[i]; const std::string s = d.file.substr(d.file.rfind('/') + 1); if (s.substr(0, s.rfind('.')) != q.name) continue; FILE* f = fopen(d.file.c_str(), "rb"); if (!f) continue; Wanderer w{ i, std::vector<u8>(q.hi - q.lo), {} }; fseek(f, (long)q.file, SEEK_SET); const bool whole = fread(w.code.data(), 1, w.code.size(), f) == w.code.size(); fclose(f); if (!whole) continue;
        std::map<std::array<u64, 2>, u32> seen; for (u32 a = 0; a + 16 <= w.code.size(); a += 16) { std::array<u64, 2> x; memcpy(&x, &w.code[a], 16); if (!seen[x]++) w.at[x] = a; else w.at.erase(x); } wanderers.push_back(std::move(w)); wandering++; }
    for (u32 i = 0; i < kSpuProgramCount; i++) if (spu_is_ours(i) && kSpuList[i]->guest) { images[i].begin = spu_place(*kSpuList[i]) + kSpuList[i]->file; images[i].size = kSpuList[i]->hi - kSpuList[i]->lo; image_low = std::min(image_low, images[i].begin); image_high = std::max(image_high, images[i].begin + images[i].size); }
    for (u32 i = 0; i < kSpuProgramCount; i++) if (spu_is_ours(i)) { const SpuProgram& q = *kSpuList[i]; for (u32 k = 0; k < q.repair_count; k++) if (u32 there = 0; const int r = spu_repair(q, k, g, there)) { if (r < 0) stop("%s: at %X stands %08X, not %08X: the repair does not fit", q.name, q.guest + q.repairs[k].at, there, q.repairs[k].was); log("%s: a mistake of the game at %X is put right", q.name, q.guest + q.repairs[k].at); } }
    spu_recognise = recognise; if (wandering) image_low = 0;      // they may stand anywhere: the table covers all of the console's memory then
    if (image_high > image_low) { image_page.resize(wandering ? 0x100000 : ((image_high - 1 - image_low) >> 12) + 1); for (u32 i = 0; i < kSpuProgramCount; i++) if (images[i].size) for (u32 x = (images[i].begin - image_low) >> 12; x <= (images[i].begin + images[i].size - 1 - image_low) >> 12; x++) image_page[x] = image_page[x] || i >= 254 ? 255 : (u8)(i + 1); }
}
SYS(170, spu_thread_group_create) {  // (id*, threads, priority, { name length, name, type, container })
    u32 n = A(1), a = A(3); s32 p = (s32)A(2); if (!n || n > 8 || p < 0 || p > 255) return EINVAL_; u32 kind = (u32)ld32(m + a + 8); AllLocked l; Group* o = new Group{}; o->id = group_ids; group_ids += 0x100; o->count = n; o->priority = p; o->kind = kind; o->state = Group::EMPTY;
    u32 len = (u32)ld32(m + a), at = (u32)ld32(m + a + 4); if (at) strncpy_s(o->name, text(m, at), std::min(len, 38u)); groups[o->id] = o; st32(m + A(0), o->id); log("SPU group %X \"%s\": %u threads, priority %d, type %X", o->id, o->name, n, p, kind); return OK;
}
SYS(171, spu_thread_group_destroy) {
    AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (o->state == Group::RUNNING || o->joining) return EBUSY_; for (auto* t : o->t) if (t) { if (t->host) { WaitForSingleObject(t->host, INFINITE); CloseHandle(t->host); t->host = nullptr; } t->group = nullptr; spare.push_back(t); }
    groups.erase(o->id); delete o; return OK;
}
SYS(172, spu_thread_initialize) {  // (thread*, group, number, image, { name, name length, option }, arguments)
    AllLocked l; Group* o = group_of(A(1)); if (!o) return ESRCH_; u32 k = A(2); if (k >= o->count) return EINVAL_; if (o->t[k] || o->state != Group::EMPTY) return EBUSY_; u32 image = A(3), a = A(4), x = A(5); if (ld32(m + image)) stop("an SPU image of kind %X", (u32)ld32(m + image));
    SpuThread* t; if (!spare.empty()) { t = spare.back(); spare.pop_back(); } else t = another((u8*)VirtualAlloc(nullptr, LS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    find_images();
    InitializeSRWLock(&t->lock); t->sleeps_on = ~0u; t->dying = false; t->doing = nullptr; t->host = nullptr; t->group = o; t->index = k; t->id = o->id | k; t->status = 0; t->sig_or = 0; no_signals(*t); memset(t->ports, 0, sizeof t->ports); u32 name = (u32)ld32(m + a); snprintf(t->name, sizeof t->name, "SPU%u %.24s", k, name ? text(m, name) : o->name);
    t->entry = (u32)ld32(m + image + 4); t->image.clear(); u32 s = (u32)ld32(m + image + 8), n = (u32)ld32(m + image + 12);
    for (u32 i = 0; i < n; i++, s += 24) { Segment y{ (u32)ld32(m + s), (u32)ld32(m + s + 4), (u32)ld32(m + s + 8), (u32)ld32(m + s + 16) }; if (y.kind == 1 || y.kind == 2) { if ((u64)y.at + y.size > LS) return EINVAL_; t->image.push_back(y); } }
    for (int i = 0; i < 4; i++) t->args[i] = ld64(m + x + 8 * i); o->t[k] = t; bool full = true; for (u32 i = 0; i < o->count; i++) full &= o->t[i] != nullptr; if (full) o->state = Group::READY; st32(m + A(0), t->id); return OK;
}
SYS(166, spu_thread_set_argument) { AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; if (t->group->state == Group::RUNNING) return EBUSY_; for (int i = 0; i < 4; i++) t->args[i] = ld64(m + A(1) + 8 * i); return OK; }
SYS(173, spu_thread_group_start) {
    AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (o->state != Group::READY) return EINVAL_; o->state = Group::RUNNING; o->running = o->count; o->ended = false; o->cause = o->status = 0;
    for (u32 i = 0; i < o->count; i++) { SpuThread& t = *o->t[i]; if (t.host) { WaitForSingleObject(t.host, INFINITE); CloseHandle(t.host); t.host = nullptr; } t.dying = false; t.status = 0; start_image(t); }   // an ended thread needs no lock any more
    for (u32 i = 0; i < o->count; i++) { SpuThread& t = *o->t[i]; t.host = CreateThread(nullptr, 16 << 20, spu_main, &t, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); if (!t.host) stop("Windows gives no more threads"); }
    if (o->on_run) event_send(o->on_run, RUN_KEY, o->id, 0, 0); log("SPU group %X \"%s\" starts", o->id, o->name); return OK;
}
SYS(177, spu_thread_group_terminate) {
    AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (o->state != Group::RUNNING) return ESTAT_; o->cause = 4; o->status = A(1); tell_to_die(*o, nullptr); while (o->state == Group::RUNNING) SleepConditionVariableSRW(&group_ended, &all_lock, INFINITE, 0); return OK;
}
SYS(178, spu_thread_group_join) {
    Thread& me = self(c); AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (o->joining) return EBUSY_; if (o->state != Group::RUNNING && !o->ended) return ESTAT_; o->joining = true; me.on = o->id; me.doing = "end of an SPU group";
    while (!o->ended) SleepConditionVariableSRW(&group_ended, &all_lock, INFINITE, 0); me.doing = nullptr; o->joining = o->ended = false; if (A(1)) st32(m + A(1), o->cause); if (A(2)) st32(m + A(2), o->status); return OK;
}
SYS(179, spu_thread_group_set_priority) { AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if ((s32)A(1) < 0 || A(1) > 255) return EINVAL_; o->priority = (s32)A(1); return OK; }
SYS(180, spu_thread_group_get_priority) { AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; st32(m + A(1), (u32)o->priority); return OK; }
SYS(165, spu_thread_get_exit_status) { AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; if (t->group->state == Group::RUNNING) return ESTAT_; st32(m + A(1), t->status); return OK; }
static bool wrong_size(u32 at, u32 n) { return (n != 1 && n != 2 && n != 4 && n != 8) || at & (n - 1) || at >= LS; }
SYS(181, spu_thread_write_ls) { u32 at = A(1), n = A(3); if (wrong_size(at, n)) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; if (t->group->state != Group::RUNNING) return ESTAT_; u8 x[8]; st64(x, A64(2)); copy(t->ls + at, x + 8 - n, n); return OK; }
SYS(182, spu_thread_read_ls) { u32 at = A(1), n = A(3); if (wrong_size(at, n)) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; if (t->group->state != Group::RUNNING) return ESTAT_; u8 x[8]{}; copy(x + 8 - n, t->ls + at, n); st64(m + A(2), ld64(x)); return OK; }
SYS(184, spu_thread_write_snr) { if (A(1) > 1) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; signal(*t, A(1), A(2)); return OK; }
SYS(187, spu_thread_set_spu_cfg) { if (A64(1) > 3) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; t->sig_or = A(1); return OK; }
SYS(188, spu_thread_get_spu_cfg) { AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; st64(m + A(1), t->sig_or); return OK; }
SYS(190, spu_thread_write_spu_mb) { AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; if (t->group->state != Group::RUNNING) return ESTAT_; { Shared s(*t); if (t->in.size() >= 4) t->in.back() = A(1); else t->in.push_back(A(1)); } poke(*t); return OK; }
SYS(191, spu_thread_connect_event) { if (A(2) != 1 || A(3) > 63) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; Shared s(*t); if (t->ports[A(3)]) return EISCONN_; t->ports[A(3)] = A(1); return OK; }
SYS(192, spu_thread_disconnect_event) { if (A(1) != 1 || A(2) > 63) return EINVAL_; AllLocked l; SpuThread* t = thread_of(A(0)); if (!t) return ESRCH_; Shared s(*t); if (!t->ports[A(2)]) return ENOTCONN_; t->ports[A(2)] = 0; return OK; }
static u32* group_port(Group& o, u32 kind) { return kind == 1 ? &o.on_run : kind == 2 ? &o.on_exception : kind == 4 ? &o.on_module : nullptr; }
SYS(185, spu_thread_group_connect_event) { AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; u32* p = group_port(*o, A(2)); if (!p) return EINVAL_; if (*p) return EISCONN_; *p = A(1); return OK; }
SYS(186, spu_thread_group_disconnect_event) { AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; u32* p = group_port(*o, A(1)); if (!p) return EINVAL_; if (!*p) return ENOTCONN_; *p = 0; return OK; }
SYS(251, spu_thread_group_connect_event_all_threads) {  // (group, queue, ports to choose from, port*)
    AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (!A64(2)) return EINVAL_; if (o->state == Group::EMPTY) return ESTAT_;
    for (u32 p = 0; p < 64; p++) if (A64(2) >> p & 1) { bool free = true; for (u32 i = 0; i < o->count; i++) free &= !o->t[i]->ports[p]; if (!free) continue; for (u32 i = 0; i < o->count; i++) { Shared s(*o->t[i]); o->t[i]->ports[p] = A(1); } g[A(3)] = (u8)p; return OK; }
    return EISCONN_;
}
SYS(252, spu_thread_group_disconnect_event_all_threads) { AllLocked l; Group* o = group_of(A(0)); if (!o) return ESRCH_; if (A(1) > 63) return EINVAL_; for (u32 i = 0; i < o->count; i++) if (o->t[i]) { Shared s(*o->t[i]); o->t[i]->ports[A(1)] = 0; } return OK; }
SYS(250, spu_thread_group_set_cooperative_victims) { AllLocked l; return group_of(A(0)) ? OK : ESRCH_; }   // which threads may be interrupted for system work: there is none here

SYS(253, spu_thread_group_statistics) { AllLocked l; if (!group_of(A(0))) return ESRCH_; if (!A(1)) return EFAULT_; st32(m + A(1), 0); st32(m + A(1) + 4, 0); return OK; }   // deadlines missed and met: there are none here. Sony's cellSpursGetInfo reads these two words
SYS(254, spu_thread_group_log) { static std::atomic<u32> on; if (A(0) > 2) return EINVAL_; if (A(0) == 2) { if (!A(1)) return EFAULT_; st32(m + A(1), on); } else on = !A(0); return OK; }   // the console's own record of what groups do; nothing reads it here

// ---- raw SPUs
// The PPU copies a program into local store, sets the address at which it begins, starts it and stops it, all with plain loads and stores. Those that reach a register are named in patches.txt (`device`) and end here;
// local store is guest memory, so everybody reaches it as any other. The names of the registers are from memory. What is not written stops the program with the register's name: a wrong answer would be found much later.
static const char* raw_register(u32 o) {
    static const struct { u32 at; const char* name; } all[] = { { 0x43004, "local address of a copy" }, { 0x43008, "main address of a copy, high half" }, { 0x4300C, "main address of a copy" }, { 0x43010, "size and tag of a copy" }, { 0x43014, "command of a copy" }, { 0x43104, "room for copies" }, { 0x43204, "kind of question about tags" },
        { 0x4321C, "tags asked for" }, { 0x4322C, "tags that are done" }, { 0x44004, "mailbox to the PPU" }, { 0x4400C, "mailbox to the SPU" }, { 0x44014, "state of the mailboxes" }, { 0x4401C, "run control" }, { 0x44024, "status" }, { 0x44034, "address of the next instruction" }, { 0x5400C, "signal 1" }, { 0x5C00C, "signal 2" } };
    for (auto& x : all) if (x.at == o) return x.name; return "a register without a name here";
}
static void raw_said(RawSpu& r) { if (r.pieces) log("%s: loaded %X bytes from %X to %X, in %u pieces", r.t->name, r.bytes, r.from, r.low, r.pieces); r.pieces = r.bytes = 0; }
u32 raw_wait = 10000;                                                 // milliseconds until a raw SPU that does not end is given up; tests take less
// The host thread ends, or has ended. The runs it was in lay on its stack, which is gone: nobody may look for them any more
static void raw_ends(RawSpu& r) {
    SpuThread& t = *r.t; if (!t.host) return; if (WaitForSingleObject(t.host, raw_wait) != WAIT_OBJECT_0) stop("%s was told to stop and goes on: it neither waits nor gives a command (last channel instruction at %X)", t.name, t.c.at);
    CloseHandle(t.host); t.host = nullptr; t.dying = false; works(t); t.c.until = nullptr; t.c.nested = t.c.depth = t.c.bias = 0;
}
static void raw_copy(RawSpu& r, u32 x) {
    SpuThread& t = *r.t; u32 n = r.size >> 16, tag = r.size & 0xFFFF; if (x != 0x40) stop("%s: copy command %X, of which only 40 (into local store) is written", t.name, x); if (r.runs) stop("%s: a copy by the PPU while the SPU runs, which is not written yet", t.name);
    if (!n || n > 0x4000 || (n | r.lsa | r.eal) & 15 || r.lsa >= LS || r.lsa + n > LS || r.eah || tag > 31 || !readable(r.eal, n)) stop("%s: copy of %X bytes from %X_%08X to %X with tag %X, which cannot be", t.name, n, r.eah, r.eal, r.lsa, tag);
    raw_ends(r); code_arrives(t, r.lsa, r.eal, n); copy(t.ls + r.lsa, g + r.eal, n); if (!r.pieces++) { r.from = r.eal; r.low = r.lsa; } r.bytes += n;
}
// Which programs are there is known from the copies. Whatever came another way (stores of the PPU, transfers of other SPUs) was not seen: what is no longer as in the image is forgotten here, and then interpreted
static void raw_code(SpuThread& t) {
    for (u32 k = t.c.loaded_count; k--;) {
        auto& l = t.c.loaded[k]; const SpuProgram& p = *l.program; u32 low = ~0u, high = 0, place = p.guest + p.file; if (!p.guest) for (u32 i = 0; i < kSpuProgramCount; i++) if (kSpuList[i] == &p) place = images[i].begin;
        for (u32 i = 0; i < p.run_count; i++) for (u32 a = std::max(l.lo, p.runs[i][0] + l.bias), b = std::min(l.hi, p.runs[i][1] + l.bias); a < b; a += 4) if (memcmp(t.ls + a, g + place + (a - l.bias - p.lo), 4)) { low = std::min(low, a); high = a + 4; }
        if (low < high) { log("%s: %s is not as in its image from %X to %X: interpreted there", t.name, p.name, low, high); spu_overwritten(t.c, k, low, high); }
    }
    map_code(t);
}
static void raw_run(RawSpu& r, u32 x) {
    SpuThread& t = *r.t; if (x > 1) stop("%s: %X written to its run control, of which only 0 and 1 are written", t.name, x); raw_said(r);
    if (!x) {
        bool ran = r.runs; if (Thread* me = current()) { me->on = r.number; me->doing = "the end of raw SPU"; } t.dying = true; poke(t); raw_ends(r); t.dying = false; if (Thread* me = current()) me->doing = nullptr;
        log(ran ? "%s stops: %llu KB moved, %llu commands, %llu instructions interpreted" : "%s is told to stop and did not run", t.name, t.moved >> 10, t.commands, t.c.interpreted); return;
    }
    if (r.runs) stop("%s is started while it runs", t.name); if (!r.has_npc) stop("%s is started without an address: going on where it stopped is not written", t.name);
    raw_ends(r); r.has_npc = false; fresh(t); t.c.interpreted = 0; t.c.int_enabled = t.c.opened = false; raw_code(t); t.entry = r.npc; std::string with; for (u32 k = 0; k < t.c.loaded_count; k++) (with += " ") += t.c.loaded[k].program->name;
    log("%s starts at %X, loaded%s", t.name, t.entry, with.empty() ? " nothing that is translated" : with.c_str()); r.runs = true; t.host = CreateThread(nullptr, 16 << 20, spu_main, &t, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); if (!t.host) stop("Windows gives no more threads");
}
static RawSpu& raw_at(Ppu& c, u32 ea, u32 size, const char* what) {
    u32 k = (ea - RAW_AT) / RAW_STEP, o = ea % RAW_STEP; if (k >= RAW_COUNT || o < LS) stop("%s at %X, which is no register of a raw SPU, by an instruction that patches.txt marks with `device` (link %X)", what, ea, (u32)c.lr);
    if (!raws[k].made) stop("%s at %X: raw SPU %u was not made (link %X)", what, ea, k, (u32)c.lr); if (size != 4) stop("%s of %u bytes at register %X of raw SPU %u, %s: only words are written (link %X)", what, size, o, k, raw_register(o), (u32)c.lr); return raws[k];
}
// Taking and leaving the gate are barriers of the processor: whatever the game stored before is there when the SPU sees the register change
struct Gate { RawSpu& r; explicit Gate(RawSpu& x) : r(x) { AcquireSRWLockExclusive(&r.gate); } ~Gate() { ReleaseSRWLockExclusive(&r.gate); } };
static u32 raw_load(Ppu& c, u32 ea, u32 size) {
    RawSpu& r = raw_at(c, ea, size, "load"); Gate in(r); u32 o = ea % RAW_STEP;
    switch (o) { case 0x43014: return 0; case 0x4322C: return r.mask; }   // a command is always taken, and done when the store that gave it is over
    stop("%s: load from register %X, %s, which is not written yet (link %X)", r.t->name, o, raw_register(o), (u32)c.lr);
}
static void raw_store(Ppu& c, u32 ea, u32 x, u32 size) {
    RawSpu& r = raw_at(c, ea, size, "store"); Gate in(r); SpuThread& t = *r.t; u32 o = ea % RAW_STEP;
    switch (o) {
    case 0x43004: r.lsa = x; return;
    case 0x43008: r.eah = x; return;
    case 0x4300C: r.eal = x; return;
    case 0x43010: r.size = x; return;
    case 0x43014: raw_copy(r, x); return;
    case 0x4321C: r.mask = x; return;
    case 0x4400C: { bool full; { Shared s(t); full = t.in.size() >= 4; if (full) t.in.back() = x; else t.in.push_back(x); } poke(t); if (full) log("%s: its mailbox is full, %X takes the place of the last word", t.name, x); return; }   // may come before the start, and stays there over a stop
    case 0x4401C: raw_run(r, x); return;
    case 0x44034: if (r.runs) stop("%s gets an address to start at (%X) while it runs", t.name, x); if (x & 3 || x >= LS) stop("%s: %X is no address to start at", t.name, x); r.npc = x; r.has_npc = true; return;      // bit 0 would let interrupts in
    }
    stop("%s: store of %X to register %X, %s, which is not written yet (link %X)", t.name, x, o, raw_register(o), (u32)c.lr);
}
SYS(160, raw_spu_create) {                                            // (number*, attributes)
    if (!A(0)) return EFAULT_; if (A(1)) stop("a raw SPU with attributes (at %X), which nobody has read yet", A(1)); AllLocked l; u32 k = 0, n = 0; for (auto& r : raws) n += r.made; while (k < RAW_COUNT && raws[k].made) k++;
    if (n >= raw_spus || k == RAW_COUNT) { log("no raw SPU: %u are made, the game asked for %u when it began", n, raw_spus); return EAGAIN_; }
    RawSpu& r = raws[k]; u32 at = RAW_AT + k * RAW_STEP; if (!commit(at, LS)) stop("Windows has no memory left for the local store of a raw SPU"); if (!r.t) r.t = another(g + at); find_images(); SpuThread& t = *r.t; r.number = k; r.lsa = r.eah = r.eal = r.size = r.mask = 0; r.has_npc = false;
    memset(&t.c, 0, sizeof t.c); t.c.ls = t.ls; t.c.thread = &t; memset(t.code_map, 0, sizeof t.code_map); fresh(t); t.in.clear(); t.out_full = t.sig_full[0] = t.sig_full[1] = false; t.sig_or = 0; t.group = nullptr; t.raw = &r; t.id = at; t.status = 0; snprintf(t.name, sizeof t.name, "raw SPU %u", k);
    r.runs = false; r.made = true; st32(m + A(0), k); log("raw SPU %u is made, its local store at %X", k, at); return OK;
}
SYS(153, raw_spu_set_int_stat) { AllLocked l; if (A(0) >= RAW_COUNT || !raws[A(0)].made) return ESRCH_; return A(1) > 2 ? EINVAL_ : OK; }      // (number, class, bits): the bits are taken back. No interrupt of a raw SPU is ever reported here, so there is none to take back
SYS(161, raw_spu_destroy) {
    u32 k = A(0); if (k >= RAW_COUNT) return ESRCH_; AllLocked l; RawSpu& r = raws[k]; if (!r.made) return ESRCH_; Gate in(r); if (r.runs) return EBUSY_; raw_said(r); raw_ends(r); r.made = false; VirtualFree(g + RAW_AT + k * RAW_STEP, LS, MEM_DECOMMIT);      // new memory is all zeros
    log("raw SPU %u is given back", k); return OK;
}

// ---- images: { kind 0, entry, segments, count }, segment { kind, address, size, -, source or value }
LIB(sys_spu_image_import) {
    u32 at = A(1); const u8* e = m + at; if (ld32(e) != 0x7F454C46 || e[4] != 1 || ld16(e + 18) != 23) return 0xFFFFFFFF80010009ull; u32 ph = at + (u32)ld32(e + 28), n = (u32)ld16(e + 44), list = library_memory.take(n * 48 + 24, 16), k = 0; if (!list) return ENOMEM_;
    auto add = [&](u32 kind, u32 to, u32 size, u32 from) { u32 s = list + 24 * k++; st32(m + s, kind); st32(m + s + 4, to); st32(m + s + 8, size); st32(m + s + 16, from); };
    for (u32 i = 0; i < n; i++, ph += 32) { u32 kind = (u32)ld32(m + ph), off = (u32)ld32(m + ph + 4), va = (u32)ld32(m + ph + 8), fs = (u32)ld32(m + ph + 16), ms = (u32)ld32(m + ph + 20); if (kind == 1) { if (fs) add(1, va, fs, at + off); if (ms > fs) add(2, va + fs, ms - fs, 0); } else if (kind == 4) add(4, 0, fs, at + off); }
    st32(m + A(0), 0); st32(m + A(0) + 4, (u32)ld32(e + 24)); st32(m + A(0) + 8, list); st32(m + A(0) + 12, k); return OK;
}
// An image goes into the local store of a raw SPU, and the SPU will begin at its entry: a game that calls this writes only the run control afterwards. (number, image*)
LIB(sys_raw_spu_image_load) {
    const u32 k = A(0); if (k >= RAW_COUNT || !A(1)) return EINVAL_; AllLocked l; RawSpu& r = raws[k]; if (!r.made) return ESRCH_; Gate in(r); if (r.runs) stop("raw SPU %u gets an image while it runs", k); SpuThread& t = *r.t; const u32 entry = (u32)ld32(m + A(1) + 4), n = (u32)ld32(m + A(1) + 12); u32 s = (u32)ld32(m + A(1) + 8);
    for (u32 i = 0; i < n; i++) { const u32 kind = (u32)ld32(m + s + 24 * i), at = (u32)ld32(m + s + 24 * i + 4), size = (u32)ld32(m + s + 24 * i + 8); if ((kind == 1 || kind == 2) && (at & 3 || (u64)at + size > LS)) return EINVAL_; } if (entry & 3 || entry >= LS) return EINVAL_;
    raw_ends(r); for (u32 i = 0; i < n; i++, s += 24) { const u32 kind = (u32)ld32(m + s), at = (u32)ld32(m + s + 4), size = (u32)ld32(m + s + 8), from = (u32)ld32(m + s + 16); if (kind == 1) { code_arrives(t, at, from, size); memcpy(t.ls + at, g + from, size); } else if (kind == 2) for (u32 j = 0; j + 4 <= size; j += 4) st32(t.ls + at + j, from); }
    r.npc = entry; r.has_npc = true; log("raw SPU %u: an image in %u parts is loaded, it begins at %X", k, n, entry); return OK;
}
static SRWLOCK images_lock = SRWLOCK_INIT; static std::map<u32, u32> image_files;   // list of segments -> the file they are in, for images opened from a file
LIB(sys_spu_image_close) {
    u32 s = (u32)ld32(m + A(0) + 8), file = 0; if (!s) return OK; AcquireSRWLockExclusive(&images_lock); auto i = image_files.find(s); if (i != image_files.end()) { file = i->second; image_files.erase(i); } ReleaseSRWLockExclusive(&images_lock);
    if (file) library_memory.give(file); library_memory.give(s); st32(m + A(0) + 8, 0); return OK;
}
static u64 image_open(Ppu& c, u8* m, u32 image, u32 fd, u64 from) {
    static Native *stat = find_library("cellFsFstat"), *read = find_library("cellFsReadWithOffset"), *import = find_library("sys_spu_image_import"); auto call = [&](Native* f, std::initializer_list<u64> a) { int i = 3; for (u64 x : a) c.r[i++] = x; return f(c, m); };
    u32 box = library_memory.take(64, 16); if (!box) return ENOMEM_; struct Give { u32 at; ~Give() { if (at) library_memory.give(at); } } b{ box }, d{ 0 }; if (u64 r = call(stat, { fd, box })) return r; u64 size = ld64(m + box + 36); if (from >= size || size - from > 0x1000000) return EINVAL_;
    d.at = library_memory.take((u32)(size - from), 128); if (!d.at) return ENOMEM_; if (u64 r = call(read, { fd, from, d.at, size - from, box })) return r; if (ld64(m + box) != size - from) return EIO_; if (!memcmp(m + d.at, "SCE", 3)) stop("an SPU program in an encrypted file");
    if (u64 r = call(import, { image, d.at, 0 })) return r; AcquireSRWLockExclusive(&images_lock); image_files[(u32)ld32(m + image + 8)] = d.at; ReleaseSRWLockExclusive(&images_lock); d.at = 0; return OK;
}
SYS(156, spu_image_open) { static Native *open = find_library("cellFsOpen"), *close = find_library("cellFsClose"); u32 image = A(0), fd = library_memory.take(16, 16); c.r[3] = A(1); c.r[4] = 0; c.r[5] = fd; c.r[6] = c.r[7] = 0; u64 r = open(c, m); u32 f = (u32)ld32(m + fd); library_memory.give(fd); if (r) return r; r = image_open(c, m, image, f, 0); c.r[3] = f; close(c, m); return r; }
SYS(260, spu_image_open_by_fd) { return image_open(c, m, A(0), A(1), A64(2)); }

} namespace tmx { void spu_steps_report(FILE* f); } namespace tmx::rt {      // spu_run.cpp
} namespace tmx { extern std::atomic<unsigned long long> spu_dropped; } namespace tmx::rt {
void report_spus(FILE* f) {
    spu_steps_report(f); if (const unsigned long long n = spu_dropped) fprintf(f, "  SPU programs: %llu times the table of what is loaded was full and the oldest one was forgotten: it is interpreted since then (spu.h, loaded)\n", n);
    for (u32 i = 0; i < made_count; i++) if (SpuThread* t = made[i]; t && (t->raw ? t->raw->made.load() : t->group && t->group->state == Group::RUNNING)) {
        const Spu& c = t->c; fprintf(f, "  %08X %-28s %s%s%s; last channel at %05X, link %05X; %llu KB moved, %llu commands, %llu instructions interpreted (last at %05X); loaded", t->id, t->name, t == mine ? "THIS ONE " : "", t->raw && !t->raw->runs ? "is stopped" : t->doing ? "waits for " : "runs", t->doing ? t->doing : "", c.at, spu::w0(c, 0) & 0x3FFFF, t->moved >> 10, t->commands, c.interpreted, c.interpreted_at);
        for (u32 k = 0; k < c.loaded_count && k < 16; k++) fprintf(f, " %s@%X", c.loaded[k].program->name, c.loaded[k].bias + c.loaded[k].program->lo); fprintf(f, "\n");
        if (const char* dir = getenv("TMX_DUMP"); dir && f == stdout) { char n[300]; snprintf(n, sizeof n, "%s/spu_%08X.bin", dir, t->id); if (FILE* o = fopen(n, "wb")) { fwrite(t->ls, 1, LS, o); fwrite(c.r, 16, 128, o); fclose(o); }   }   // for looking into a stop: local store, then the registers as the PC keeps them
    }
}
}

// ---- channels
namespace tmx {
using namespace rt;
u64 device_load(Ppu& c, u8*, u32 ea, u32 size) { return raw_load(c, ea, size); }
void device_store(Ppu& c, u8*, u32 ea, u64 value, u32 size) { raw_store(c, ea, (u32)value, size); }
// Programs that work with interrupts wait in a loop that lets them in for one instruction and does nothing else (Sony's sound engine, 2BE0 to 2CB0): one opening after the other,
// with nothing between them. A loop that has them open all the time computes and must not rest: the sound's mixer once gave its turn away so often that it stood still beside other programs
bool spu_event_due(Spu& c, bool window) {
    SpuThread& t = *(SpuThread*)c.thread; if (t.mask && pending(t, t.mask)) { t.windows = 0; return true; } if (!window) return false;
    if (!std::exchange(c.opened, false)) { t.windows = 0; die_if_told(t); return false; }
    if (++t.windows > 300) { die_if_told(t); Idle rests(t); t.doing = "an interrupt"; if (t.windows >= 2000) sleep_roughly(100); else if (patience < 100) SwitchToThread(); else rest_until(&t.poke, 100, [&] { return pending(t, t.mask) != 0; }); t.doing = nullptr; } return false;
}
u32 spu_read_channel(Spu& c, u8*, u32 k) {
    SpuThread& t = *(SpuThread*)c.thread; t.windows = 0; auto got = [&](std::deque<u32>& q) { u32 x = q.front(); q.pop_front(); return x; };
    switch (k) {
    case 0: { u32 x = 0; wait_until(t, "events", t.mask & EV_LOST, t.mask & EV_DECREMENTER, [&] { return (x = pending(t, t.mask)) != 0; }); return x; }
    case 3: case 4: { u32 x = 0; wait_until(t, "a signal", false, false, [&] { Shared s(t); if (!t.sig_full[k - 3]) return false; x = t.sig[k - 3]; t.sig[k - 3] = 0; t.sig_full[k - 3] = false; return true; }); return x; }
    case 8: return decrementer(t);
    case 11: return t.mask;
    case 12: return t.mfc.tag_mask;
    case 13: return c.int_enabled;
    case 15: return c.srr0;
    case 24: if (!t.mfc.tag_ready) stop("%s waits for transfers without having asked (at %X)", t.name, c.at); if (!tags_done(t)) stop("%s waits for a list that it stopped itself (at %X)", t.name, c.at); t.mfc.tag_ready = false; return t.mfc.tag_mask & ~t.mfc.stalled;
    case 25: { if (!t.stall_news) stop("%s waits for a list to stop, none can (at %X)", t.name, c.at); u32 x = t.stall_news; t.stall_news = 0; return x; }
    case 27: if (!t.mfc.atomic_ready) stop("%s waits for an atomic command it has not given (at %X)", t.name, c.at); t.mfc.atomic_ready = false; return t.mfc.atomic_value;
    case 29: { u32 x = 0; wait_until(t, "its mailbox", false, false, [&] { Shared s(t); if (t.in.empty()) return false; x = got(t.in); return true; }); return x; }
    }
    stop("%s reads channel %u, which is not written yet (at %X)", t.name, k, c.at);
}
u32 spu_channel_count(Spu& c, u8*, u32 k) {
    SpuThread& t = *(SpuThread*)c.thread; die_if_told(t);
    switch (k) {
    case 0: return pending(t, t.mask) != 0;
    case 3: case 4: { Shared s(t); return t.sig_full[k - 3]; }
    case 8: case 11: case 12: case 13: case 21: case 23: return k == 21 ? 16 : 1;
    case 24: return t.mfc.tag_ready && tags_done(t);
    case 25: return t.stall_news != 0;
    case 27: return t.mfc.atomic_ready;
    case 28: return !t.out_full;
    case 29: { Shared s(t); return (u32)t.in.size(); }
    case 30: if (t.raw) break; return 1;
    }
    stop("%s asks for the count of channel %u, which is not written yet (at %X)", t.name, k, c.at);
}
void spu_command(Spu& c, u8*, u32 op) { SpuThread& t = *(SpuThread*)c.thread; t.windows = 0; die_if_told(t); command(t, op); }
void spu_write_channel(Spu& c, u8*, u32 k, u32 x) {
    SpuThread& t = *(SpuThread*)c.thread;
    switch (k) {
    case 1: t.mask = x; return;
    case 2: t.latched &= ~x; return;
    case 7: t.dec_value = x; t.dec_from = timebase(); t.dec_armed = true; return;
    case 9: return;
    case 14: c.srr0 = x & 0x3FFFC; return;
    case 16: t.mfc.lsa = x; return;
    case 17: t.mfc.eah = x; return;
    case 18: t.mfc.eal = x; return;
    case 19: t.mfc.size = x & 0x7FFF; return;
    case 20: t.mfc.tag = x; return;
    case 21: spu_command(c, nullptr, x); return;
    case 22: t.mfc.tag_mask = x; return;
    case 23: t.mfc.tag_update = x; t.mfc.tag_ready = true; return;
    case 26: acknowledge(t, x); return;
    case 28:                                                          // the PPU has no way yet to read the mailbox of a raw SPU (that would be an unknown register), so a second word waits for ever, as on the console. Being stopped ends it
        if (t.raw && t.out_full) { log("%s has a second word (%X) for the PPU, which has not taken the first (%X): it waits (at %X)", t.name, x, t.out, c.at); wait_until(t, "room in its mailbox to the PPU", false, false, [&] { return !t.out_full; }); }
        if (t.out_full) stop("%s: its mailbox to the PPU is full (at %X)", t.name, c.at); t.out = x; t.out_full = true; return;
    case 30: user_event(t, x); return;
    }
    stop("%s writes %X to channel %u, which is not written yet (at %X)", t.name, x, k, c.at);
}
// The game's own code on an SPU has given up (an assertion of its authors). Why is in its memory, and that is gone with the program: 256 KB of local store, then the 128 registers as the PC keeps them
bool rt::spu_keep(const void* store, const void* registers, const char* path) { FILE* o = fopen(path, "wb"); if (!o) return false; bool all = fwrite(store, 1, LS, o) == LS && fwrite(registers, 16, 128, o) == 128; return !fclose(o) && all; }
void rt::spu_moved_near(u32 from, u32 to) {                                // the log, before a stop: which of the last transfers of every SPU touched this memory, and how long ago
    const u32 now = (u32)(__rdtsc() >> 12); for (u32 i = 0; i < made_count && i < 64; i++) if (const SpuThread* t = made[i]) { const u32 n = t->sent_count; for (u32 k = n > 256 ? n - 256 : 0; k < n; k++) { const auto& x = t->sent[k & 255]; const bool list = (x.op & 0xF4) == 0x24 || (x.op & 0xF4) == 0x44;
        if (!list && (x.ea >= to || x.ea + x.size <= from)) continue; log("  %08X %s: %u of %u: op %02X at %05X, link %05X, local %05X, memory %08X, %X bytes, tag %u, %u steps ago%s", t->id, t->name, k, n, x.op, x.pc, x.link, x.lsa, x.ea, x.size, x.tag, now - x.when, list ? " (a list)" : ""); } }
}
static void keep_beside_log(const SpuThread& t) { static std::atomic<bool> once; const char* l = getenv("TMX_LOG"); if (!l || once.exchange(true)) return; std::string p = std::string(l) + ".spu.bin"; bool kept = spu_keep(t.ls, t.c.r, p.c_str()); if (FILE* o = kept ? fopen(p.c_str(), "ab") : nullptr) { const u32 x[] = { t.mfc.lsa, t.mfc.eah, t.mfc.eal, t.mfc.size, t.mfc.tag, 0, t.c.at, t.sent_count }; fwrite(x, 4, 8, o); const u32 now = (u32)(__rdtsc() >> 12); const u64 ms = micros() / 1000; for (auto e : t.sent) { e.when = e.op ? (u32)(ms - (u64)((now - e.when) * 4096.0 / ticks_per_micro / 1000)) : 0; fwrite(&e, sizeof e, 1, o); } fclose(o); } if (kept) log("%s: its memory is in %s. Parts of the game are in that file: please never pass it on", t.name, p.c_str()); }
u32 spu_stop(Spu& c, u8*, u32 signal, u32 next) {
    SpuThread& t = *(SpuThread*)c.thread;
    if (t.raw && (signal == 0x101 || signal == 0x102)) {              // how a program ends. A raw SPU just stops with it; its status would say so, but nobody can ask for that yet
        t.status = t.out; log("%s has ended itself with stop %X before %X; %s its mailbox to the PPU: %X", t.name, signal, next, t.out_full ? "in" : "last in", t.out); return kSpuExit; }
    switch (signal) {
    case 0x100: if (t.raw) break; return next;
    case 0x101: { AllLocked l; Group& o = *t.group; t.status = t.out; if (!o.cause) { o.cause = 1; o.status = t.out; } tell_to_die(o, &t); return kSpuExit; }
    case 0x102: { AllLocked l; t.status = t.out; return kSpuExit; }
    case 0x10000: { std::string s; u32 r3 = spu::w0(c, 3); if (r3 && r3 < LS - 200) for (u32 i = r3; i < r3 + 160 && c.ls[i] >= 9 && c.ls[i] < 127; i++) s += (char)c.ls[i]; keep_beside_log(t); stop("%s halted itself at %X (link %X) %s", t.name, next, spu::w0(c, 0), s.c_str()); }
    }
    keep_beside_log(t); stop("%s stops with signal %X before %X (link %X, mailbox %X)", t.name, signal, next, spu::w0(c, 0), t.out);
}
void spu_bad(Spu& c, u32 pc, const char* why) { SpuThread* t = (SpuThread*)c.thread; stop("%s at %X: %s (link %X)", t ? t->name : "SPU", pc, why, spu::w0(c, 0)); }
}
