// TMX_PROFILE=file;thread|thread;from;seconds     where threads of the port work (names from their beginning; seconds since the start): once a millisecond each is held for some microseconds and asked for its place and the way there.
// The file: lines "millisecond thread address address ...", the innermost first, addresses inside the program; file.modules: whose the others are. tools/profile_read.py names them. The Linux version: linux/profile.cpp
#ifndef __linux__
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>
namespace {
constexpr int DEEP = 16, MOST = 8; struct Sample { int k; unsigned at; unsigned long long way[DEEP]; }; struct One { std::string name; HANDLE h = nullptr; };
// Nothing here may take memory or a lock while the other thread is held: it may be the one who has it
void look(HANDLE h, Sample& s) {
    if (SuspendThread(h) == (DWORD)-1) return; alignas(16) CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; if (GetThreadContext(h, &c)) for (int i = 0; i < DEEP && c.Rip; i++) {
        s.way[i] = c.Rip; DWORD64 base; PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr); __try { if (!f) { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; } else { void* data; DWORD64 frame; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr); } } __except (EXCEPTION_EXECUTE_HANDLER) { break; } }
    ResumeThread(h);
}
void run(std::string file, std::string names, double from, double seconds) {
    SetThreadDescription(GetCurrentThread(), L"profile"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); LARGE_INTEGER f, t0, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    auto until = [&](double at) { QueryPerformanceCounter(&t); double left = at - (double)(t.QuadPart - t0.QuadPart) / (double)f.QuadPart; if (left <= 0) return; LARGE_INTEGER w; w.QuadPart = -(long long)(left * 1e7); SetWaitableTimer(timer, &w, 0, nullptr, nullptr, FALSE); WaitForSingleObject(timer, INFINITE); };
    One all[MOST]; int n = 0; for (size_t a = 0; a <= names.size() && n < MOST;) { const size_t b = std::min(names.find('|', a), names.size()); all[n++].name = names.substr(a, b - a); a = b + 1; } until(from);
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e{}; e.dwSize = sizeof e; for (BOOL more = Thread32First(list, &e); more; more = Thread32Next(list, &e)) if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != GetCurrentThreadId()) {
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID); PWSTR w = nullptr; bool taken = false; if (h && SUCCEEDED(GetThreadDescription(h, &w)) && w) { std::string name; for (PWSTR p = w; *p; p++) name += (char)*p; LocalFree(w); for (int k = 0; k < n && !taken; k++) if (!all[k].h && !name.compare(0, all[k].name.size(), all[k].name)) { all[k].h = h; taken = true; } } if (h && !taken) CloseHandle(h); }
    CloseHandle(list); const int rounds = (int)(seconds * 1000); std::vector<Sample> got((size_t)rounds * n); size_t have = 0;
    for (int i = 0; i < rounds; i++) { until(from + i / 1000.0); for (int k = 0; k < n; k++) if (all[k].h) { Sample& s = got[have++]; s.k = k; s.at = (unsigned)i; look(all[k].h, s); } }
    const unsigned long long base = (unsigned long long)GetModuleHandleW(nullptr); if (FILE* o = fopen(file.c_str(), "w")) { for (size_t i = 0; i < have; i++) { fprintf(o, "%u %d", got[i].at, got[i].k); for (auto x : got[i].way) if (x) fprintf(o, " %llx", x - base); fputc('\n', o); } fclose(o); }
    if (FILE* o = fopen((file + ".modules").c_str(), "w")) { for (int k = 0; k < n; k++) fprintf(o, "thread %d %s%s\n", k, all[k].name.c_str(), all[k].h ? "" : " (not found)"); HANDLE m = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId()); MODULEENTRY32W x{}; x.dwSize = sizeof x; for (BOOL more = Module32FirstW(m, &x); more; more = Module32NextW(m, &x)) fprintf(o, "module %llx %lx %ls\n", (unsigned long long)x.modBaseAddr - base, x.modBaseSize, x.szExePath); CloseHandle(m); fclose(o); }
}
struct Start { Start() { const char* e = getenv("TMX_PROFILE"); if (!e) return; std::string s = e, p[4]; int i = 0; for (char c : s) if (c == ';' && i < 3) i++; else p[i] += c; std::thread(run, p[0], p[1], atof(p[2].c_str()), atof(p[3].c_str())).detach(); } } start;
}
#endif
