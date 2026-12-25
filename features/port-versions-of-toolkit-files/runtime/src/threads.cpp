// Threads: every console thread is a host thread with its own guest stack. Also time, and the system calls that go with them.
#include "rt.h"
#include "rate.h"
#include "waits.h"
#include <algorithm>
#include <bit>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

namespace tmx::rt {
static SRWLOCK all_lock = SRWLOCK_INIT; static std::map<u32, Thread*> all; static u32 next_id = 0x01000000; static u32 tls_image, tls_file, tls_size; static thread_local Thread* mine;
static CONDITION_VARIABLE thread_ended = CONDITION_VARIABLE_INIT;
Thread* current() { return mine; }

// ---- time
u64 micros() { static const u64 f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return (u64)x.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); t.QuadPart = slowed(t.QuadPart); return (u64)t.QuadPart / f * 1000000 + (u64)t.QuadPart % f * 1000000 / f; }
void sleep_roughly(u64 us) {
    struct Timer { HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); ~Timer() { if (h) CloseHandle(h); } }; static thread_local Timer timer;
    LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(us * 10); if (timer.h && SetWaitableTimerEx(timer.h, &due, 0, nullptr, nullptr, nullptr, 0)) WaitForSingleObject(timer.h, INFINITE); else Sleep((DWORD)((us + 999) / 1000));
}
// Windows' timers go in steps of half a millisecond. The game polls with usleep(40) to usleep(150) for what the SPUs finish, so short times are waited out exactly, and only they
void sleep_micros(u64 us) {
    if (!us) { SwitchToThread(); return; } us *= time_slow(); if (us > 400) { sleep_roughly(us); return; }
    alignas(64) volatile u32 nobody = 0; rest_until(&nobody, us, [] { return false; });
}
#define USES(x) __attribute__((target(x)))
static const u32 rest_kind = [] { int r[4]; __cpuid(r, 0x80000000); if ((u32)r[0] >= 0x80000001) { __cpuid(r, 0x80000001); if (r[2] >> 29 & 1) return 1u; } __cpuid(r, 0); if (r[0] >= 7) { __cpuidex(r, 7, 0); if (r[2] >> 5 & 1) return 2u; } return 0u; }();   // 1 monitorx, 2 umonitor
double ticks_per_micro = [] { LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); u64 t = __rdtsc(); do QueryPerformanceCounter(&b); while (b.QuadPart - a.QuadPart < f.QuadPart / 500); return (double)(__rdtsc() - t) * f.QuadPart / 1e6 / (b.QuadPart - a.QuadPart); }();   // 2 ms at the start
USES("mwaitx") static void arm_x(const volatile void* p) { _mm_monitorx((void*)p, 0, 0); }
USES("mwaitx") static void rest_x(u64 n) { _mm_mwaitx(2, 0, (u32)std::min<u64>(n, 0x7FFFFFFF)); }
USES("waitpkg") static void arm_u(const volatile void* p) { _umonitor((void*)p); }
USES("waitpkg") static void rest_u(u64 n) { _umwait(1, __rdtsc() + n); }
bool can_rest() { return rest_kind != 0; }
void rest_arm(const volatile void* p) { if (rest_kind == 1) arm_x(p); else if (rest_kind == 2) arm_u(p); }
void rest(u64 n) { if (rest_kind == 1) rest_x(n); else if (rest_kind == 2) rest_u(n); else for (int i = 0; i < 16; i++) _mm_pause(); }
void clock_init() {  // waits exact to 1 ms; Windows 11 ignores that for programs without a visible window unless they say otherwise
    timeBeginPeriod(1); PROCESS_POWER_THROTTLING_STATE s{ PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION | PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0 }; SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof s);
}
SYS(141, timer_usleep) { sleep_micros(A64(0)); return OK; }
SYS(142, timer_sleep) { sleep_micros((u64)A(0) * 1000000); return OK; }
SYS(144, time_get_timezone) { TIME_ZONE_INFORMATION z; bool summer = GetTimeZoneInformation(&z) == TIME_ZONE_ID_DAYLIGHT; st32(m + A(0), (u32)-z.Bias); st32(m + A(1), summer ? (u32)-z.DaylightBias : 0); return OK; }
SYS(145, time_get_current_time) { FILETIME f; GetSystemTimePreciseAsFileTime(&f); u64 t = ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000ull; st64(m + A(0), t / 10000000); st64(m + A(1), t % 10000000 * 100); return OK; }
SYS(147, time_get_timebase_frequency) { return 79800000; }
LIB(sys_time_get_system_time) { return micros(); }

// ---- where threads run
static std::vector<Cpu> cpus() {
    ULONG n = 0; GetSystemCpuSetInformation(nullptr, 0, &n, GetCurrentProcess(), 0); std::vector<char> b(n); std::vector<Cpu> r; if (!n || !GetSystemCpuSetInformation((PSYSTEM_CPU_SET_INFORMATION)b.data(), n, &n, GetCurrentProcess(), 0)) return r;
    for (ULONG i = 0; i < n;) { auto* p = (PSYSTEM_CPU_SET_INFORMATION)(b.data() + i); if (p->Type == CpuSetInformation) { auto& c = p->CpuSet; u32 core = c.Group << 8 | c.CoreIndex; bool seen = false; for (auto& x : r) seen |= x.core == core; r.push_back({ c.Id, core, (u32)c.Group << 8 | c.LastLevelCacheIndex, c.EfficiencyClass, !seen, !c.Parked }); } i += p->Size; } return r;
}
u32 processors() {                                                    // affinity (this process's group only) and default CPU sets, whichever leaves fewer
    DWORD_PTR own = 0, all = 0; ULONG sets = 0; u32 n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); if (GetProcessAffinityMask(GetCurrentProcess(), &own, &all) && own && own != all) n = std::min(n, (u32)std::popcount((u64)own));
    GetProcessDefaultCpuSets(GetCurrentProcess(), nullptr, 0, &sets); if (sets) n = std::min(n, (u32)sets); return std::max(n, 1u);
}
// The SPUs are what a picture waits for, and two of them on one core slow each other down. With TMX_PLACE=1 they get the first logical processors of the fast cores that share one
// cache (the one with the most cores awake), main, graphics and SpuPostFX the second ones: a choice of several, not a fixed place for each. Without it Windows decides, as it does
// when there are too few such cores or somebody has restricted this process (Process Lasso, start /affinity). Measured without a window on two chiplets: 3 to 6 % shorter pictures.
Places places_for(const std::vector<Cpu>& all) {
    Places best; u32 fast = 0, most = 0; for (auto& c : all) fast = std::max(fast, c.kind);
    for (auto& a : all) { Places p; u32 awake = 0; for (auto& c : all) if (c.cache == a.cache && c.kind == fast) { (c.first ? p.spu : p.other).push_back(c.set); awake += c.first && c.awake; } if (p.spu.size() >= 6 && (best.spu.empty() || awake > most)) { best = p; most = awake; } } return best;
}
void place_thread(bool spu) {
    static const Places places = [] { const char* e = getenv("TMX_PLACE"); if (!e || strcmp(e, "1") || processors() < GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) return Places(); return places_for(cpus()); }();
    auto& v = spu ? places.spu : places.other; if (!v.empty() && !SetThreadSelectedCpuSets(GetCurrentThread(), v.data(), (ULONG)v.size())) log("Windows does not place this thread (error %lu)", GetLastError());
}

// The sound engine works in bursts of a few milliseconds, and one that ends too late is a hole in the sound: Windows gives it a processor first. Its load is one thread's at most. TMX_SOUND_PRIORITY=0: like all others
void place_sound() { static const char* const e = getenv("TMX_SOUND_PRIORITY"); if (!(e && *e == '0') && !SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST)) log("Windows does not let the sound go first (error %lu)", GetLastError()); }

// ---- thread local storage: { 0x30 bytes for the system, the program's image, zeros }; r13 points 0x7000 behind the image's start
void tls_layout(u32 image, u32 file_size, u32 memory_size) { tls_image = image; tls_file = file_size; tls_size = memory_size; }
u32 tls_create() { u32 at = library_memory.take(tls_size + 0x30 + 0x80, 128); if (at) memcpy(g + at + 0x30, g + tls_image, tls_file); return at; }
LIB(sys_initialize_tls) { if (c.r[13]) return OK; tls_layout(A(1), A(2), A(3)); Thread& t = self(c); t.tls = tls_create(); c.r[13] = t.tls + 0x30 + 0x7000; return OK; }

// ---- life of a thread
Thread* thread_create(const char* name, u32 entry, u64 arg, s32 priority, u32 stack_size, bool joinable, std::function<void(Thread&)> native) {
    Thread* t = new Thread; stack_size = stack_size < 0x4000 ? 0x4000 : (stack_size + 0xFFF) & ~0xFFFu; t->stack = stack_memory.take(stack_size, 0x1000); if (!t->stack) { delete t; return nullptr; }
    t->stack_size = stack_size; t->tls = tls_create(); t->entry = entry; t->arg = arg; t->priority = priority; t->joinable = joinable; t->native = std::move(native); strncpy_s(t->name, name ? name : "", 27);
    AcquireSRWLockExclusive(&all_lock); t->id = ++next_id; all[t->id] = t; ReleaseSRWLockExclusive(&all_lock);
    t->cpu.thread = t; t->cpu.r[1] = t->stack + stack_size - 0x100; t->cpu.r[3] = arg; t->cpu.r[13] = t->tls + 0x30 + 0x7000; return t;
}
static DWORD WINAPI thread_main(void* p) { ULONG keep = 1 << 16; SetThreadStackGuarantee(&keep);      // so that a stack that is used up can still be told (failure.cpp: crash)
   
    Thread& t = *(Thread*)p; mine = &t; enter_guest_float_mode(); wchar_t w[32]; swprintf_s(w, L"%hs", t.name); SetThreadDescription(GetCurrentThread(), w); if (!strcmp(t.name, "main") || !strcmp(t.name, "graphics") || !strcmp(t.name, "SpuPostFX")) place_thread(false); if (!strncmp(t.name, "brb", 3)) place_sound();
    if (t.native) { t.native(t); thread_exit(t, 0); }
    t.cpu.r[2] = ld32(g + t.entry + 4); call(t.cpu, g, 0, (u32)ld32(g + t.entry)); thread_exit(t, t.cpu.r[3]);
}
void thread_start(Thread* t) {                                        // a thread that nobody joins may be gone, and t with it, as soon as it runs
    HANDLE h = CreateThread(nullptr, 32 << 20, thread_main, t, STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED, nullptr); if (!h) stop("Windows gives no more threads (error %lu)", GetLastError()); t->host = h; ResumeThread(h);
}
static void forget(Thread* t) { for (auto& j : t->jumps) _aligned_free(j.second); if (t->host) CloseHandle(t->host); delete t; }
void thread_exit(Thread& t, u64 value) {
    stack_memory.give(t.stack); library_memory.give(t.tls); AcquireSRWLockExclusive(&all_lock); t.exit_value = value; t.finished = true; mine = nullptr;
    if (!t.joinable) { all.erase(t.id); ReleaseSRWLockExclusive(&all_lock); forget(&t); } else { WakeAllConditionVariable(&thread_ended); ReleaseSRWLockExclusive(&all_lock); }
    ExitThread(0);                                                    // the host stack below holds translated code only, nothing in it needs undoing
}
static u64 create(Ppu& c, u8* m) {
    s32 priority = (s32)A(3); if (priority < 0 || priority > 3071) return EINVAL_; u32 flags = (u32)A64(5); if (flags & ~3u) return EINVAL_;
    Thread* t = thread_create(A(6) ? text(m, A(6)) : "", A(1), A64(2), priority, (u32)A64(4), flags & 1); if (!t) return ENOMEM_;
    log("thread %08X \"%s\" starts at %X, priority %d, stack %X", t->id, t->name, (u32)ld32(m + A(1)), priority, t->stack_size); st64(m + A(0), t->id); thread_start(t); return OK;
}
LIB(sys_ppu_thread_create) { return create(c, m); }
LIB(sys_ppu_thread_exit) { thread_exit(self(c), A64(0)); }
LIB(sys_ppu_thread_get_id) { st64(m + A(0), self(c).id); return OK; }
LIB(sys_ppu_thread_once) {  // { state } 0 = not done; the others wait until it is
    static SRWLOCK lock = SRWLOCK_INIT; static CONDITION_VARIABLE done = CONDITION_VARIABLE_INIT; u32 once = A(0), f = A(1); AcquireSRWLockExclusive(&lock); while (ld32(m + once) == 1) SleepConditionVariableSRW(&done, &lock, INFINITE, 0);
    if (ld32(m + once)) { ReleaseSRWLockExclusive(&lock); return OK; } st32(m + once, 1); ReleaseSRWLockExclusive(&lock); guest_call(c, f, {}); AcquireSRWLockExclusive(&lock); st32(m + once, 2); ReleaseSRWLockExclusive(&lock); WakeAllConditionVariable(&done); return OK;
}
SYS(43, ppu_thread_yield) { SwitchToThread(); return OK; }
SYS(44, ppu_thread_join) {
    Thread& me = self(c); AcquireSRWLockExclusive(&all_lock); struct Open { ~Open() { ReleaseSRWLockExclusive(&all_lock); } } open_; auto i = all.find(A(0)); if (i == all.end()) return ESRCH_; Thread* t = i->second;
    if (t == &me) return EDEADLK_; if (!t->joinable || t->joiner) return EINVAL_; t->joiner = &me.wait; me.on = t->id; me.doing = "end of a thread"; while (!t->finished) SleepConditionVariableSRW(&thread_ended, &all_lock, INFINITE, 0); me.doing = nullptr;
    if (A(1)) st64(m + A(1), t->exit_value); all.erase(t->id); forget(t); return OK;
}
SYS(45, ppu_thread_detach) { AcquireSRWLockExclusive(&all_lock); auto i = all.find(A(0)); u64 r = OK; if (i == all.end()) r = ESRCH_; else if (!i->second->joinable || i->second->joiner) r = EINVAL_; else if (i->second->finished) { forget(i->second); all.erase(i); } else i->second->joinable = false; ReleaseSRWLockExclusive(&all_lock); return r; }
SYS(47, ppu_thread_set_priority) { AcquireSRWLockShared(&all_lock); auto i = all.find(A(0)); bool ok = i != all.end(); if (ok) i->second->priority = (s32)A(1); ReleaseSRWLockShared(&all_lock); return ok ? OK : ESRCH_; }
SYS(48, ppu_thread_get_priority) { AcquireSRWLockShared(&all_lock); auto i = all.find(A(0)); bool ok = i != all.end(); if (ok) st32(m + A(1), (u32)i->second->priority); ReleaseSRWLockShared(&all_lock); return ok ? OK : ESRCH_; }
SYS(49, ppu_thread_get_stack_information) { st32(m + A(0), self(c).stack); st32(m + A(0) + 4, self(c).stack_size); return OK; }

u64 guest_call(Ppu& c, u32 descriptor, std::initializer_list<u64> args) {
    u64 toc = c.r[2], lr = c.lr, ctr = c.ctr; int i = 3; for (u64 a : args) c.r[i++] = a; c.r[1] -= 0x100; st64(g + (u32)c.r[1], c.r[1] + 0x100); st64(g + (u32)c.r[1] + 0x110, lr); c.r[2] = ld32(g + descriptor + 4); c.lr = 0; call(c, g, 0, (u32)ld32(g + descriptor));
    c.r[1] += 0x100; c.r[2] = toc; c.lr = lr; c.ctr = ctr; return c.r[3];
}
}

// ---- what translated code calls
namespace tmx {
using namespace rt;
u64 timebase() { static const u64 f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return (u64)x.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); t.QuadPart = slowed(t.QuadPart); return (u64)t.QuadPart / f * 79800000 + (u64)t.QuadPart % f * 79800000 / f; }
bool store_conditional(Ppu& c, u8* m, u32 ea, u64 x, u32 size) {
    bool held = c.res_size == size && c.res_addr == ea; c.res_size = 0; volatile LONG* line = (volatile LONG*)&line_version(ea); u32 v = c.res_version; if (!held || InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v) return false;
    bool ok; if (size == 4) ok = (u32)InterlockedCompareExchange((volatile LONG*)(m + ea), (LONG)_byteswap_ulong((u32)x), (LONG)_byteswap_ulong((u32)c.res_value)) == _byteswap_ulong((u32)c.res_value);
    else ok = (u64)InterlockedCompareExchange64((volatile LONG64*)(m + ea), (LONG64)_byteswap_uint64(x), (LONG64)_byteswap_uint64(c.res_value)) == _byteswap_uint64(c.res_value);
    InterlockedExchange(line, (LONG)(ok ? v + 2 : v)); if (ok && line_sleepers.load(std::memory_order_relaxed)) line_changed(ea, size); return ok;
}
void* jump_buffer(Ppu& c, u32 b) { void*& p = self(c).jumps[(b + 15) & ~15u]; if (!p) p = _aligned_malloc(sizeof(jmp_buf), 16); return p; }
void long_jump(Ppu& c, u32 b) { auto& j = self(c).jumps; auto i = j.find((b + 15) & ~15u); if (i == j.end()) stop("longjmp to %X, which this thread has not set", b); longjmp((_JBTYPE*)i->second, 1); }
}

// ---- the report of all threads
namespace tmx::rt {
std::string guest_stack(const Ppu& c) {
    std::string s; char b[32]; snprintf(b, sizeof b, "lr %llX", c.lr); s = b; u32 sp = (u32)c.r[1];
    for (int i = 0; i < 24 && readable(sp, 24); i++) { u32 up = (u32)ld64(g + sp); if (up <= sp || up - sp > 0x100000 || !readable(up, 24)) break; u64 lr = ld64(g + up + 16); if (lr) { snprintf(b, sizeof b, " < %llX", lr); s += b; } sp = up; }
    return s;
}
void report_threads(FILE* f) {
    bool got = TryAcquireSRWLockShared(&all_lock); if (!got) fprintf(f, "(the list of threads is in use)\n");
    for (auto& [id, t] : all) { fprintf(f, "  %08X %-28s priority %4d  ", id, t->name, t->priority); const char* d = t->doing; if (t->finished) fprintf(f, "ended\n"); else if (d) fprintf(f, "waits for %s %X; %s\n", d, t->on, guest_stack(t->cpu).c_str()); else fprintf(f, "%s; %s\n", t == mine ? "THIS ONE" : "runs", guest_stack(t->cpu).c_str()); }
    if (got) ReleaseSRWLockShared(&all_lock);
}
}
