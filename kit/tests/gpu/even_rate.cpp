// even_test: rate.cpp as it is, with what it asks of the rest of the runtime made small here
#include "rate.cpp"
#include <thread>
namespace tmx::rt {
u64 micros() { static const u64 each = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (u64)f.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (u64)((double)t.QuadPart * 1e6 / (double)each); }
void sleep_micros(u64 us) { static thread_local HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(us * 10); if (SetWaitableTimerEx(h, &due, 0, nullptr, nullptr, nullptr, 0)) WaitForSingleObject(h, INFINITE); }
u32 processors() { return 32; }
}
