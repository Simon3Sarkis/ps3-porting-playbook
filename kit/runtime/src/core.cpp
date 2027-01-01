// Guest memory, the table of services, logging and reports, process services.
#include "game_file.h"
#include "handover.h"
#include "rt.h"
#include "pads.h"
#include "lost.h"
#include "slow_places.h"
#include <cstdarg>
#include <mutex>

namespace tmx {
Fn** g_code; u32 g_code_begin, g_code_words; }
namespace tmx::rt {
u8* g; bool trace = getenv("TMX_TRACE") != nullptr; void report_threads(FILE* f);
// where things lie: the program from 0x10000, memory the game takes, memory it maps itself, what the libraries give out, stacks (graphics memory is at 0xC0000000)
Region user_memory{ 0x20000000, 0x40000000, 0x10000, SRWLOCK_INIT, {} }, mapped_memory{ 0x40000000, 0xB0000000, 0x10000000, SRWLOCK_INIT, {} }, library_memory{ 0xB0000000, 0xBFFF0000, 0x10, SRWLOCK_INIT, {} }, stack_memory{ 0xD0000000, 0xE0000000, 0x1000, SRWLOCK_INIT, {} };

// ---- memory
bool commit(u32 at, u32 size) { return VirtualAlloc(g + at, size, MEM_COMMIT, PAGE_READWRITE) != nullptr; }
bool readable(u32 at, u32 size) {
    if ((u64)at + size > 0x100000000ull) return false;
    for (u32 p = at & ~0xFFFu;; p += 0x1000) { MEMORY_BASIC_INFORMATION i; if (!VirtualQuery(g + p, &i, sizeof i) || i.State != MEM_COMMIT || i.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false; if (p + 0xFFFull >= (u64)at + size - 1) return true; }
}
u32 Region::take(u32 size, u32 align, bool now) {
    if (align < page) align = page; size = (size + page - 1) & ~(page - 1); if (!size) size = page; AcquireSRWLockExclusive(&lock); u64 at = ((u64)begin + align - 1) & ~(u64)(align - 1); if (!at) at = align;
    for (auto& [a, n] : used) { if (at + size <= a) break; if ((u64)a + n > at) at = ((u64)a + n + align - 1) & ~(u64)(align - 1); }
    bool ok = at + size <= end; if (ok) used[(u32)at] = size; ReleaseSRWLockExclusive(&lock); if (!ok) return 0; if (now) { if (!commit((u32)at, size)) stop("Windows has no memory left for %X bytes", size); if (page < 0x1000) memset(g + at, 0, size); } return (u32)at;
}
// Memory that the game gives back is emptied and locked, but stays: the graphics card may have imported it, and commands that write there may be on their way. New memory is all zeros, as before
static void empty(u32 at, u32 size) { DWORD o; memset(g + at, 0, size); VirtualProtect(g + at, size, PAGE_NOACCESS, &o); lost::given_back(at, size); }
u32 Region::give(u32 at) { AcquireSRWLockExclusive(&lock); auto i = used.find(at); u32 n = 0; if (i != used.end()) { n = i->second; if (page >= 0x1000) empty(at, n); used.erase(i); } ReleaseSRWLockExclusive(&lock); return n; }
u32 Region::holds(u32 at) { AcquireSRWLockShared(&lock); auto i = used.upper_bound(at); u32 r = 0; if (i != used.begin()) { --i; if (at - i->first < i->second) r = i->first; } ReleaseSRWLockShared(&lock); return r; }
// Windows notes which pages are written: the renderer asks (GameMemory::written in gcm.cpp)
void memory_init() { g = (u8*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE | MEM_WRITE_WATCH, PAGE_NOACCESS); if (!g) stop("no 4 GB of address space"); }
std::string string_at(u32 at, u32 max) { std::string s; for (u32 i = 0; i < max && g[at + i]; i++) s += (char)g[at + i]; return s; }

static const u32 kTotal = 0x0D500000; static std::atomic<s64> in_use{ 0 };  // 213 MB, what a game has on a retail console
static SRWLOCK blocks_lock = SRWLOCK_INIT; struct Block { u32 size = 0, at = 0, last = 0; std::vector<u8> saved; }; static std::map<u32, Block> shared, containers; static std::map<u32, u32> from_container; static u32 block_ids = 0x08000001;
static bool charge(u32 size) { if (in_use.fetch_add(size) + size <= kTotal) return true; in_use -= size; return false; }
static u32 page_of(u64 flags) { return (flags & 0xF00) == 0x200 ? 0x10000 : 0x100000; }
SYS(324, memory_container_create) { u32 n = A(1) & ~0xFFFFFu; if (!n) return ENOMEM_; if (!charge(n)) return ENOMEM_; AcquireSRWLockExclusive(&blocks_lock); u32 id = block_ids++; containers[id].size = n; ReleaseSRWLockExclusive(&blocks_lock); st32(m + A(0), id); return OK; }
SYS(325, memory_container_destroy) { AcquireSRWLockExclusive(&blocks_lock); auto i = containers.find(A(0)); u64 r = OK; if (i == containers.end()) r = ESRCH_; else if (i->second.at) r = EBUSY_; else { in_use -= i->second.size; containers.erase(i); } ReleaseSRWLockExclusive(&blocks_lock); return r; }
// The older numbers of the two above. That they are the same calls is from memory; a game's use of them fits (341: where the number goes, bytes; 342: the number)
SYS(341, memory_container_create_old) { return sys_memory_container_create(c, m); }
SYS(342, memory_container_destroy_old) { return sys_memory_container_destroy(c, m); }
SYS(343, memory_container_get_size) { AcquireSRWLockShared(&blocks_lock); auto i = containers.find(A(1)); u32 all = i == containers.end() ? 0 : i->second.size, left = all ? all - i->second.at : 0; ReleaseSRWLockShared(&blocks_lock); if (!all) return ESRCH_; st32(m + A(0), all); st32(m + A(0) + 4, left); return OK; }      // { size, still free }
SYS(330, mmapper_allocate_address) { u64 size = A64(0); u32 align = A64(2) ? (u32)A64(2) : 0x10000000; if (!size || size & 0xFFFFFFF || size > 0x70000000) return EALIGN_; u32 at = mapped_memory.take((u32)size, align, false); if (!at) return ENOMEM_; st32(m + A(3), at); return OK; }
SYS(348, memory_allocate) { u32 page = page_of(A64(1)), n = A(0); if (!n || n & (page - 1)) return EALIGN_; if (!charge(n)) return ENOMEM_; u32 at = user_memory.take(n, page); if (!at) return ENOMEM_; st32(m + A(2), at); return OK; }
SYS(350, memory_allocate_from_container) {
    u32 page = page_of(A64(2)), n = A(0); if (!n || n & (page - 1)) return EALIGN_; AcquireSRWLockExclusive(&blocks_lock); auto i = containers.find(A(1)); u64 r = OK; u32 at = 0; if (i == containers.end()) r = ESRCH_; else if (i->second.at + n > i->second.size || !(at = user_memory.take(n, page))) r = ENOMEM_; else { i->second.at += n; from_container[at] = A(1); }
    ReleaseSRWLockExclusive(&blocks_lock); if (!r) st32(m + A(3), at); return r;
}
SYS(349, memory_free) { u32 n = user_memory.give(A(0)); if (!n) return EINVAL_; AcquireSRWLockExclusive(&blocks_lock); auto i = from_container.find(A(0)); if (i != from_container.end()) { containers[i->second].at -= n; from_container.erase(i); } else in_use -= n; ReleaseSRWLockExclusive(&blocks_lock); return OK; }
SYS(351, memory_get_page_attribute) { u32 a = A(0); if (!readable(a, 1)) return EINVAL_; bool s = stack_memory.holds(a); st64(m + A(1), 0x40000); st64(m + A(1) + 8, s ? 8 : 15); st32(m + A(1) + 16, s ? 0x1000 : 0x10000); st32(m + A(1) + 20, 0); return OK; }
SYS(352, memory_get_user_memory_size) { st32(m + A(0), kTotal); st32(m + A(0) + 4, (u32)(kTotal - in_use)); return OK; }
// Blocks without an address. The bytes live where the block is mapped; mapped somewhere else later, they move along.
LIB(sys_mmapper_allocate_memory) { u32 n = A(0), page = page_of(A64(1)); if (!n || n & (page - 1)) return EALIGN_; if (!charge(n)) return ENOMEM_; AcquireSRWLockExclusive(&blocks_lock); u32 id = block_ids++; shared[id].size = n; ReleaseSRWLockExclusive(&blocks_lock); st32(m + A(2), id); return OK; }
LIB(sys_mmapper_map_memory) {
    AcquireSRWLockExclusive(&blocks_lock); struct Open { ~Open() { ReleaseSRWLockExclusive(&blocks_lock); } } open_; auto i = shared.find(A(1)); if (i == shared.end()) return ESRCH_; Block& b = i->second; u32 at = A(0); if (b.at) stop("memory block %X is mapped at two addresses", A(1));
    if (!mapped_memory.holds(at) || (u64)at + b.size > 0x100000000ull) return EINVAL_; if (at & 0xFFFF) return EALIGN_; for (auto& [id, o] : shared) if (o.at && at < o.at + o.size && o.at < at + b.size) return EBUSY_;
    for (auto& [id, o] : shared) if (&o != &b && o.last && at < o.last + o.size && o.last < at + b.size) { o.saved.assign(g + o.last, g + o.last + o.size); empty(o.last, o.size); o.last = 0; }  // its place is taken
    if (b.last && b.last != at) { b.saved.assign(g + b.last, g + b.last + b.size); empty(b.last, b.size); }
    if (!commit(at, b.size)) stop("Windows has no memory left"); if (!b.saved.empty()) { memcpy(g + at, b.saved.data(), b.size); std::vector<u8>().swap(b.saved); } b.at = b.last = at; return OK;
}
LIB(sys_mmapper_unmap_memory) { AcquireSRWLockExclusive(&blocks_lock); struct Open { ~Open() { ReleaseSRWLockExclusive(&blocks_lock); } } open_; for (auto& [id, b] : shared) if (b.at == A(0)) { b.at = 0; st32(m + A(1), id); return OK; } return EINVAL_; }
LIB(sys_mmapper_free_memory) { AcquireSRWLockExclusive(&blocks_lock); struct Open { ~Open() { ReleaseSRWLockExclusive(&blocks_lock); } } open_; auto i = shared.find(A(0)); if (i == shared.end()) return ESRCH_; if (i->second.at) return EBUSY_; if (i->second.last) empty(i->second.last, i->second.size); in_use -= i->second.size; shared.erase(i); return OK; }

// ---- the system library's heaps
LIB(_sys_heap_create_heap) { static std::atomic<u32> id{ 1 }; return id++; }
LIB(_sys_heap_delete_heap) { return OK; }
LIB(_sys_heap_malloc) { return library_memory.take(A(1), 16); }
LIB(_sys_heap_memalign) { return library_memory.take(A(2), A(1)); }
LIB(_sys_heap_free) { if (A(1)) library_memory.give(A(1)); return OK; }

// ---- process
u32 raw_spus; SYS(169, spu_initialize) { log("%u SPUs for threads, %u raw", A(0), A(1)); if (A(0) > 6) return EINVAL_; if (A(1) > raw_spus) raw_spus = A(1); return OK; }      // a library of a game asks too: that takes nothing back
SYS(1, process_getpid) { return 0x01000500; }
u32 sdk_version; SYS(988, process_phase) { return OK; }                                // the start and end code reports where it is (4, 1, 2); nobody uses the answer
SYS(25, process_get_sdk_version) { st32(m + A(1), sdk_version); return OK; }
SYS(14, process_is_spu_lock_line_reservation_address) { return readable(A(0), 1) ? OK : EINVAL_; }
SYS(402, tty_read) { st32(m + A(3), 0); return OK; }
SYS(403, tty_write) { static std::string line; static std::mutex x; std::lock_guard l(x); for (u32 i = 0; i < A(2); i++) { char k = text(m, A(1))[i]; if (k == '\n') { log("GAME: %s", line.c_str()); line.clear(); } else if (k != '\r') line += k; } if (A(3)) st32(m + A(3), A(2)); return OK; }
SYS(872, ss_get_open_psid) { memcpy(m + A(0), "TMX native port.", 16); return OK; }
LIB(sys_process_is_stack) { return stack_memory.holds(A(0)) != 0; }
LIB(sys_process_exit) { log("the game ends itself with %d", (s32)A(0)); finish(0, "the game ended itself"); }
LIB(sys_game_process_exitspawn2) {  // (path, arguments, environment, block, its size, priority, flags)
    const std::string path = string_at(A(0)); log("the game wants to start %s", path.c_str()); if (game_file().programs.size() < 2) finish(0, "the game handed over to another program"); if (A(1) && ld32(m + A(1))) stop("%s is to be started with arguments, which is not written yet", path.c_str());
    const u32 size = A(3) ? A(4) : 0; if (size > 0x10000) stop("%s is to be handed %u bytes, more than a console takes", path.c_str(), size); hand_over(path, m + A(3), size);
}
LIB(sys_game_process_exitspawn) { return lib_sys_game_process_exitspawn2(c, m); }     // the older form, the same arguments
LIB(_sys_process_atexitspawn) { return OK; }
LIB(_sys_process_at_Exitspawn) { return OK; }
LIB(sys_prx_register_library) { return OK; }

// ---- services
static Service* services; static Native* syscalls[1024]; static const char* syscall_names[1024];
Service::Service(const char* n, Native* fn, u32 k) : name(n), f(fn), number(k), next(services) { services = this; if (k < 1024) { syscalls[k] = fn; syscall_names[k] = n; } }
Native* find_library(const char* name) { for (Service* s = services; s; s = s->next) if (s->number == ~0u && !strcmp(s->name, name)) return s->f; return nullptr; }
Native* find_syscall(u32 k) { return k < 1024 ? syscalls[k] : nullptr; }
const char* syscall_name(u32 k) { return k < 1024 && syscall_names[k] ? syscall_names[k] : "?"; }

static Native* made[1024]; static std::atomic<u32> made_count;
u32 native_descriptor(Native* f) { u32 k = made_count++; made[k] = f; u32 d = library_memory.take(8, 16); st32(g + d, 0xBFFF0000 + k * 4); return d; }
bool native_code(Ppu& c, u8* m, u32 at) { u32 k = (at - 0xBFFF0000) / 4; if (at < 0xBFFF0000 || k >= made_count) return false; c.r[3] = made[k](c, m); return true; }

// ---- reports
static SRWLOCK log_lock = SRWLOCK_INIT; static FILE* file; static const u64 started = [] { const char* x = getenv("TMX_STARTED"); return x && *x ? strtoull(x, nullptr, 10) : micros(); }(); double seconds() { return (micros() - started) / 1e6; }
static void put(const char* line) { static bool open; AcquireSRWLockExclusive(&log_lock); if (!open) { open = true; const char* p = getenv("TMX_LOG"); const char* n = getenv("TMX_ROUND"); file = fopen(p ? p : "build/run/log.txt", n && atoi(n) > 1 ? "a" : "w"); }      // the game's next program writes on in the same log
    fputs(line, stdout); fflush(stdout); if (file) { fputs(line, file); fflush(file); } ReleaseSRWLockExclusive(&log_lock); }
void log(const char* format, ...) {
    char b[2048], l[2200]; va_list a; va_start(a, format); vsnprintf(b, sizeof b, format, a); va_end(a); u64 t = micros() - started; Thread* me = current(); snprintf(l, sizeof l, "%4llu.%06llu %-12.12s %s\n", t / 1000000, t % 1000000, me ? me->name[0] ? me->name : "?" : spu_name() ? spu_name() : "-", b); put(l);
}
std::atomic<bool> tell_player{ false };                               // set when somebody sits in front of a window
void (*program_ends)(int code); bool (*program_stopped)(const char* why);      // launcher/overlay/program.h: Calls
void (*last_words)(); __declspec(selectany) void (*effects_words)() = nullptr; void (*card_quiet)(bool for_good);                                                 // gcm.cpp: comes back when nothing of this program is inside the graphics driver any more
namespace photo { void (*ends)(int code); }                            // photo.h
#ifdef _WIN32
static void next_program(int) {}
#else
void next_program(int code);                                           // linux/handover.inl: this process goes on as the game's next program
#endif
void finish(int code, const char* why) {                              // the first one ends the program, whoever comes later waits for that; the first one again: something failed on the way
    static std::atomic<DWORD> first; DWORD me = GetCurrentThreadId(), none = 0; if (!first.compare_exchange_strong(none, me)) { if (none == me) TerminateProcess(GetCurrentProcess(), (UINT)code); for (;;) Sleep(1000); }
    pads_quiet(); if (slow_places_end) slow_places_end(); if (last_words) last_words(); if (effects_words) effects_words(); log("== %s", why); if (card_quiet && (!code || code == HANDED_OVER)) card_quiet(!code); if (photo::ends) photo::ends(code); if (program_ends) program_ends(code); fflush(stdout); if (file) fflush(file); next_program(code); TerminateProcess(GetCurrentProcess(), (UINT)code); for (;;) Sleep(1000); }
namespace gpu { bool window_asked(); } bool saves_running();
std::atomic<bool> stopped_already;                                    // stop() has begun: it may be waiting for the player to read why
void stop(const char* format, ...) {
    if (stopped_already.exchange(true)) for (;;) Sleep(1000);
    char b[2048]; va_list a; va_start(a, format); vsnprintf(b, sizeof b, format, a); va_end(a); log("STOPPED: %s", b); if (current()) { const Ppu& c = current()->cpu; std::string r; char x[32]; for (int i = 0; i < 32; i++) { snprintf(x, sizeof x, "%sr%-2d %-16llX", i % 6 ? " " : "\n    ", i, c.r[i]); r += x; } log("registers%s", r.c_str()); }
    pads_quiet(false);                                                 // before the reports and the window with the reason: that one may stand there for minutes. The controllers can still answer it
    if (char* w = strstr(b, "; came from ")) *w = 0;                   // failure.cpp: the way there is for the log. The player gets the first half
    fflush(stdout); report_threads(stdout); report_spus(stdout); if (file) report_threads(file), report_spus(file); if (gpu::window_asked()) { for (int i = 0; i < 40 && saves_running(); i++) Sleep(100); finish(0, "the game failed while it was ending"); }      // closed while it loads, the game takes down what its other threads still use, and reads from address 0. Nobody has to be told: the player has left
    if (!(program_stopped && program_stopped(b)) && tell_player && !getenv("TMX_NO_BOX")) { std::string t = std::string(b) + "\n\nThe game has to end."; if (const char* l = getenv("TMX_LOG")) t += std::string(" More is in ") + l; MessageBoxA(nullptr, t.c_str(), game_file().title.c_str(), MB_ICONERROR | MB_SETFOREGROUND); }
    finish(3, "stopped");
}
}
