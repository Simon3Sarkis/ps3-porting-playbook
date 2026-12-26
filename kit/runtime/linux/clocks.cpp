// Clocks. The fast one counts in steps of 100 nanoseconds, as Windows' does on every PC of today: the port's own calculations stay the same
#include "host.h"
using namespace tmx::host;
static constexpr long long k1601 = 116444736000000000ll;
static FILETIME file_time(long long t) { return { (DWORD)t, (DWORD)(t >> 32) }; } static long long number(const FILETIME& f) { return (long long)((unsigned long long)f.dwHighDateTime << 32 | f.dwLowDateTime); }
BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return TRUE; }
BOOL QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = clock_now() / 100; return TRUE; }
ULONGLONG GetTickCount64() { return (ULONGLONG)clock_now() / 1000000; }
DWORD GetTickCount() { return (DWORD)GetTickCount64(); }
void GetSystemTimePreciseAsFileTime(FILETIME* f) { timespec t; clock_gettime(CLOCK_REALTIME, &t); *f = file_time(t.tv_sec * 10000000ll + t.tv_nsec / 100 + k1601); }
void GetSystemTimeAsFileTime(FILETIME* f) { GetSystemTimePreciseAsFileTime(f); }
static void fill(SYSTEMTIME* s, const tm& t, int ms) { *s = { (WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday, (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, (WORD)ms }; }
void GetLocalTime(SYSTEMTIME* s) { timespec t; clock_gettime(CLOCK_REALTIME, &t); tm x; localtime_r(&t.tv_sec, &x); fill(s, x, (int)(t.tv_nsec / 1000000)); }
void GetSystemTime(SYSTEMTIME* s) { timespec t; clock_gettime(CLOCK_REALTIME, &t); tm x; gmtime_r(&t.tv_sec, &x); fill(s, x, (int)(t.tv_nsec / 1000000)); }
BOOL FileTimeToSystemTime(const FILETIME* f, SYSTEMTIME* s) { long long n = number(*f) - k1601, sec = n / 10000000, rest = n % 10000000; if (rest < 0) { rest += 10000000; sec--; } time_t t = sec; tm x; if (!gmtime_r(&t, &x)) return FALSE; fill(s, x, (int)(rest / 10000)); return TRUE; }
BOOL SystemTimeToFileTime(const SYSTEMTIME* s, FILETIME* f) { tm x{}; x.tm_year = s->wYear - 1900; x.tm_mon = s->wMonth - 1; x.tm_mday = s->wDay; x.tm_hour = s->wHour; x.tm_min = s->wMinute; x.tm_sec = s->wSecond; time_t t = timegm(&x); *f = file_time(t * 10000000ll + s->wMilliseconds * 10000ll + k1601); return TRUE; }
BOOL FileTimeToLocalFileTime(const FILETIME* f, FILETIME* to) { long long n = number(*f); time_t t = (n - k1601) / 10000000; tm x; localtime_r(&t, &x); *to = file_time(n + x.tm_gmtoff * 10000000ll); return TRUE; }
DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION* z) {              // minutes: world time = local time + Bias + (StandardBias or DaylightBias)
    *z = {}; time_t now = time(nullptr); tm x; localtime_r(&now, &x); long summer = x.tm_gmtoff, winter = x.tm_gmtoff; bool two = false;
    for (int i = 1; i <= 12; i++) { time_t t = now + i * 2629746ll; tm y; localtime_r(&t, &y); if (y.tm_gmtoff != x.tm_gmtoff) two = true; if (y.tm_isdst > 0) summer = y.tm_gmtoff; else winter = y.tm_gmtoff; }
    if (x.tm_isdst > 0) summer = x.tm_gmtoff; else winter = x.tm_gmtoff; z->Bias = (LONG)(-winter / 60); z->DaylightBias = two ? (LONG)((winter - summer) / 60) : -60; return !two ? TIME_ZONE_ID_UNKNOWN : x.tm_isdst > 0 ? TIME_ZONE_ID_DAYLIGHT : TIME_ZONE_ID_STANDARD;
}
// ---- the runtime's own sleeps (waits.h): exact to some microseconds here, so also used for short ones
namespace tmx::rt {
extern const unsigned real_sleeps; const unsigned real_sleeps = [] { const char* e = getenv("TMX_WAITS"); return e && *e ? (unsigned)atoi(e) : 15u; }();
void sleep_while(const volatile unsigned* at, unsigned seen, unsigned long long us) { tmx::host::futex_wait(at, seen, us ? tmx::host::clock_now() + (long long)us * 1000 : -1); }
void sleep_roughly(unsigned long long us) { long long end = tmx::host::clock_now() + (long long)us * 1000; timespec t{ (time_t)(end / 1000000000), (long)(end % 1000000000) }; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) == EINTR) {} }
}
#include <sys/resource.h>
static const long long made_at = [] { timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 10000000ll + t.tv_nsec / 100 + k1601; }();                  // of this process, closely enough: when its variables were filled
BOOL GetProcessTimes(HANDLE, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user) { rusage r{}; getrusage(RUSAGE_SELF, &r); auto t = [](const timeval& v) { return file_time(v.tv_sec * 10000000ll + v.tv_usec * 10); }; *made = file_time(made_at); *ended = {}; *kernel = t(r.ru_stime); *user = t(r.ru_utime); return TRUE; }
BOOL SystemTimeToTzSpecificLocalTime(const void*, const SYSTEMTIME* u, SYSTEMTIME* h) { FILETIME a, b; return SystemTimeToFileTime(u, &a) && FileTimeToLocalFileTime(&a, &b) && FileTimeToSystemTime(&b, h); }
BOOL QueryThreadCycleTime(HANDLE, unsigned long long* c) { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); *c = (unsigned long long)(t.tv_sec * 1000000000ll + t.tv_nsec); return TRUE; }      // of the calling thread, in nanoseconds and not in cycles
