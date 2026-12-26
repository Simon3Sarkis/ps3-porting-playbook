// Locks, condition variables, waits on an address, events, timers, handles: all on futexes, so that whoever waits really sleeps
#include "host.h"
#include <climits>
#include <linux/membarrier.h>
#include <map>
#include <mutex>
using namespace tmx::host;

// ==== SRWLOCK: state 0 = free, W = one writer, else the number of readers. `waiting` = how many sleep (a wake is only needed then)
static constexpr unsigned W = 0x80000000u; using Word = std::atomic<unsigned>;
static Word& state(SRWLOCK* l) { return *(Word*)&l->state; } static Word& waiting(SRWLOCK* l) { return *(Word*)&l->waiting; }
BOOLEAN TryAcquireSRWLockExclusive(SRWLOCK* l) { unsigned z = 0; return state(l).compare_exchange_strong(z, W, std::memory_order_acquire); }
BOOLEAN TryAcquireSRWLockShared(SRWLOCK* l) { unsigned s = state(l).load(std::memory_order_relaxed); while (!(s & W)) if (state(l).compare_exchange_weak(s, s + 1, std::memory_order_acquire)) return TRUE; return FALSE; }
template <class Try> static void acquire(SRWLOCK* l, Try attempt) {
    for (int i = 0; i < 40; i++) { if (attempt()) return; _mm_pause(); }   // most locks here are held for less than a microsecond
    waiting(l).fetch_add(1); for (;;) { unsigned s = state(l).load(); if (attempt()) break; if (s) futex_wait(&l->state, s, -1); } waiting(l).fetch_sub(1);
}
void AcquireSRWLockExclusive(SRWLOCK* l) { if (!TryAcquireSRWLockExclusive(l)) acquire(l, [l] { return TryAcquireSRWLockExclusive(l); }); }
void AcquireSRWLockShared(SRWLOCK* l) { if (!TryAcquireSRWLockShared(l)) acquire(l, [l] { return TryAcquireSRWLockShared(l); }); }
void ReleaseSRWLockExclusive(SRWLOCK* l) { state(l).store(0); if (waiting(l).load()) futex_wake(&l->state, INT_MAX); }   // all: readers and writers sleep on the same word
void ReleaseSRWLockShared(SRWLOCK* l) { if (state(l).fetch_sub(1) == 1 && waiting(l).load()) futex_wake(&l->state, INT_MAX); }

// ==== condition variables: `turn` counts the wakes. It may wake somebody for nothing, as Windows' may
BOOL SleepConditionVariableSRW(CONDITION_VARIABLE* c, SRWLOCK* l, DWORD ms, ULONG flags) {
    auto& turn = *(Word*)&c->turn; auto& sleepers = *(Word*)&c->sleepers; bool shared = flags & CONDITION_VARIABLE_LOCKMODE_SHARED; long long end = end_of(ms); sleepers.fetch_add(1); unsigned t = turn.load();
    if (shared) ReleaseSRWLockShared(l); else ReleaseSRWLockExclusive(l); bool woken = futex_wait(&c->turn, t, end) || turn.load() != t; sleepers.fetch_sub(1);
    if (shared) AcquireSRWLockShared(l); else AcquireSRWLockExclusive(l); if (!woken) SetLastError(ERROR_TIMEOUT); return woken;
}
void WakeConditionVariable(CONDITION_VARIABLE* c) { ((Word*)&c->turn)->fetch_add(1); if (((Word*)&c->sleepers)->load()) futex_wake(&c->turn, 1); }
void WakeAllConditionVariable(CONDITION_VARIABLE* c) { ((Word*)&c->turn)->fetch_add(1); if (((Word*)&c->sleepers)->load()) futex_wake(&c->turn, INT_MAX); }

// ==== waits on an address (4 bytes only: nothing in the port asks for another size)
BOOL WaitOnAddress(volatile void* at, PVOID compare, SIZE_T size, DWORD ms) { if (size != 4) { fprintf(stderr, "WaitOnAddress with %zu bytes\n", size); abort(); } unsigned v; memcpy(&v, compare, 4); if (futex_wait(at, v, end_of(ms))) return TRUE; SetLastError(ERROR_TIMEOUT); return FALSE; }
void WakeByAddressAll(PVOID at) { futex_wake(at, INT_MAX); }
void WakeByAddressSingle(PVOID at) { futex_wake(at, 1); }
// TMX_BARRIER=0: instead of interrupting every processor that runs a thread of ours, wait until their stores have long left them (some 100 ns). No rule promises a time for that, so it is only for callers that sleep for a set time at most: a wake that got lost costs them that
void FlushProcessWriteBuffers() { static const bool calls = [] { const char* e = getenv("TMX_BARRIER"); return !e || strcmp(e, "0"); }(); if (!calls) { _mm_mfence(); for (int i = 0; i < 20; i++) _mm_pause(); _mm_mfence(); return; }
    static const bool ready = [] { return syscall(SYS_membarrier, MEMBARRIER_CMD_REGISTER_PRIVATE_EXPEDITED, 0, 0) == 0; }(); if (!ready || syscall(SYS_membarrier, MEMBARRIER_CMD_PRIVATE_EXPEDITED, 0, 0)) { fprintf(stderr, "no membarrier: %d\n", errno); abort(); } }   // without it the SPUs' waits would lose wakes

// ==== handles
namespace tmx::host {
static std::atomic<unsigned> any_turn{ 0 }, any_sleepers{ 0 };        // those who wait for one of several things sleep on one common word; there are two such threads in the port
bool Handle::take() { if (manual) return ready.load() != 0; unsigned one = 1; return ready.compare_exchange_strong(one, 0); }
void became_ready(Handle* h) { futex_wake(&h->ready, INT_MAX); if (any_sleepers.load()) { any_turn.fetch_add(1); futex_wake(&any_turn, INT_MAX); } }
struct Event : Handle { std::string name; Event() : Handle('E') {} ~Event(); };
static std::mutex names_lock; static std::map<std::string, Event*> names; Event::~Event() { if (!name.empty()) { std::lock_guard l(names_lock); names.erase(name); } }
struct Timer : Handle {
    std::atomic<long long> due{ -1 }, every{ 0 }; Timer() : Handle('T') {} long long until() override { return due.load(); }
    bool take() override { long long d = due.load(); if (d >= 0 && clock_now() >= d) { long long e = every.load(); if (due.compare_exchange_strong(d, e ? d + e : -1)) { if (!manual) return true; ready.store(1); return true; } } return Handle::take(); }
};
static bool wait_one(Handle* h, long long end) {
    for (;;) { if (h->take()) return true; long long due = h->until(), stop = due < 0 ? end : end < 0 ? due : due < end ? due : end; if (!futex_wait(&h->ready, 0, stop) && end >= 0 && clock_now() >= end) return h->take(); }
}
}
HANDLE CreateEventA(SECURITY_ATTRIBUTES*, BOOL manual, BOOL set, LPCSTR name) { auto* e = new Event; e->manual = manual; e->ready = set ? 1 : 0; if (name && *name) { std::lock_guard l(names_lock); e->name = name; names[name] = e; } SetLastError(0); return e; }
HANDLE CreateEventW(SECURITY_ATTRIBUTES* s, BOOL manual, BOOL set, LPCWSTR name) { return CreateEventA(s, manual, set, name ? utf8(name).c_str() : nullptr); }
HANDLE OpenEventA(DWORD, BOOL, LPCSTR name) { std::lock_guard l(names_lock); auto i = names.find(name); if (i == names.end()) { fail(ERROR_FILE_NOT_FOUND); return nullptr; } i->second->users++; return i->second; }   // events of other programs do not exist here
BOOL SetEvent(HANDLE h) { Handle* o = of(h); if (!o) return fail(ERROR_INVALID_HANDLE); o->ready.store(1); became_ready(o); return TRUE; }
BOOL ResetEvent(HANDLE h) { Handle* o = of(h); if (!o) return fail(ERROR_INVALID_HANDLE); o->ready.store(0); return TRUE; }
HANDLE CreateWaitableTimerExW(SECURITY_ATTRIBUTES*, LPCWSTR, DWORD flags, DWORD) { auto* t = new Timer; t->manual = flags & CREATE_WAITABLE_TIMER_MANUAL_RESET; return t; }
BOOL SetWaitableTimerEx(HANDLE h, const LARGE_INTEGER* due, LONG period, void*, void*, void*, ULONG) { auto* t = (Timer*)of(h); if (!t || t->kind != 'T') return fail(ERROR_INVALID_HANDLE); t->ready = 0; t->every = period * 1000000ll; t->due = due->QuadPart <= 0 ? clock_now() - due->QuadPart * 100 : clock_now(); futex_wake(&t->ready, INT_MAX); if (any_sleepers.load()) { any_turn.fetch_add(1); futex_wake(&any_turn, INT_MAX); } return TRUE; }
BOOL SetWaitableTimer(HANDLE h, const LARGE_INTEGER* due, LONG period, void*, void*, BOOL) { return SetWaitableTimerEx(h, due, period, nullptr, nullptr, nullptr, 0); }
DWORD WaitForSingleObject(HANDLE h, DWORD ms) { Handle* o = of(h); if (!o) { fail(ERROR_INVALID_HANDLE); return WAIT_FAILED; } if (o->take()) return WAIT_OBJECT_0; if (!ms) return WAIT_TIMEOUT; return wait_one(o, end_of(ms)) ? WAIT_OBJECT_0 : WAIT_TIMEOUT; }
DWORD WaitForMultipleObjects(DWORD n, const HANDLE* h, BOOL all, DWORD ms) {
    long long end = end_of(ms); for (DWORD i = 0; i < n; i++) if (!of(h[i])) { fail(ERROR_INVALID_HANDLE); return WAIT_FAILED; }
    if (all) { for (DWORD i = 0; i < n; i++) if (!wait_one(of(h[i]), end)) return WAIT_TIMEOUT; return WAIT_OBJECT_0; }   // one after the other: enough for threads and events that stay set
    struct Count { Count() { any_sleepers++; } ~Count() { any_sleepers--; } } count;
    for (;;) {
        unsigned t = any_turn.load(); long long stop = end; for (DWORD i = 0; i < n; i++) { if (of(h[i])->take()) return WAIT_OBJECT_0 + i; long long due = of(h[i])->until(); if (due >= 0 && (stop < 0 || due < stop)) stop = due; }
        if (end >= 0 && clock_now() >= end) return WAIT_TIMEOUT; futex_wait(&any_turn, t, stop);
    }
}
BOOL CloseHandle(HANDLE h) { Handle* o = of(h); if (!o) return h == GetCurrentProcess() || h == GetCurrentThread() ? TRUE : fail(ERROR_INVALID_HANDLE); if (!--o->users) delete o; return TRUE; }
