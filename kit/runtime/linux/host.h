// Inside the Linux layer: what its files share. Handles are pointers to these objects; two small negative numbers are "this process" and "this thread", as on Windows.
#pragma once
#define TMX_HOST
#include <windows.h>
#include <atomic>
#include <string>
#include <functional>
#include <cerrno>
#include <ctime>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
namespace tmx::host {
struct Handle {                                                       // `ready` is the futex: 1 = a wait for it returns
    std::atomic<int> users{ 1 }; std::atomic<unsigned> ready{ 0 }; const char kind; bool manual = true;
    explicit Handle(char k) : kind(k) {} virtual ~Handle() {}
    virtual long long until() { return -1; }                          // a timer: when it is due (nanoseconds of the clock), -1 = nothing by itself
    virtual bool take();                                              // try to end a wait
};
inline Handle* of(HANDLE h) { return h && (intptr_t)h > 0 ? (Handle*)h : nullptr; }
inline long long clock_now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
// sleeps while *at == value, until the moment `end` (-1: for ever). false: the time is over
inline bool futex_wait(const volatile void* at, unsigned value, long long end) {
    timespec t{ (time_t)(end / 1000000000), (long)(end % 1000000000) }; long r = syscall(SYS_futex, at, FUTEX_WAIT_BITSET_PRIVATE, value, end < 0 ? nullptr : &t, nullptr, FUTEX_BITSET_MATCH_ANY); return !(r < 0 && errno == ETIMEDOUT);
}
inline void futex_wake(const volatile void* at, int n) { syscall(SYS_futex, at, FUTEX_WAKE_PRIVATE, n, nullptr, nullptr, 0); }
inline long long end_of(DWORD ms) { return ms == INFINITE ? -1 : clock_now() + ms * 1000000ll; }
void became_ready(Handle*);                                           // after ready was set: wakes whoever waits
int fail(DWORD error);                                                // SetLastError and 0
void* nameless_start();                                               // where this thread began, if nobody gave it a name (Linux lets it inherit its creator's)
DWORD error_of(int e);                                                // errno as a Windows number
std::string utf8(const wchar_t*); std::wstring wide(const char*); std::wstring wide(const std::string&);
std::string real_path(const std::string& windows_path);               // slashes turned, capital letters as they are on the disk (as far as the path exists)
bool written_runs(void* at, size_t size, const std::function<void(unsigned from, unsigned to)>& tell);      // memory.cpp: like GetWriteWatch, without forgetting
void thread_begins(); void thread_ends();                             // failure.cpp: the stack for signals
}
