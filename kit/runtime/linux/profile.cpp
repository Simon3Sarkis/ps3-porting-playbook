// TMX_PROFILE=file;thread;from;seconds     where one thread of the port works (its name's beginning; seconds since the start): once a millisecond a signal asks it for its place and the way there. No rights are needed for that.
// The file: lines of addresses inside the program, separated by spaces, the innermost first; deck-native/prof.py names them
#include "host.h"
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <string>
#include <sys/prctl.h>
#include <sys/uio.h>
#include <thread>
#include <ucontext.h>
#include <vector>
namespace {
constexpr int DEEP = 12, MOST = 8; struct Sample { unsigned long long at[DEEP]; }; struct Thread { std::string name; int id = 0; std::vector<Sample> samples; }; Thread threads[MOST]; std::atomic<int> how_many, now{ -1 }; std::atomic<unsigned> busy;
void look(int, siginfo_t*, void* context) {
    int e = errno; const int n = now.load(), me = (int)syscall(SYS_gettid); for (int k = 0; k < how_many; k++) if (threads[k].id == me) {
        if (n >= 0 && (size_t)n < threads[k].samples.size()) { auto& r = ((ucontext_t*)context)->uc_mcontext.gregs; Sample& s = threads[k].samples[(size_t)n]; s.at[0] = (unsigned long long)r[REG_RIP]; unsigned long long bp = (unsigned long long)r[REG_RBP], f[2];
            for (int i = 1; i < DEEP; i++) { iovec a{ f, 16 }, b{ (void*)bp, 16 }; if (process_vm_readv(getpid(), &a, 1, &b, 1, 0) != 16 || !f[1]) break; s.at[i] = f[1]; if (f[0] <= bp) break; bp = f[0]; } }
        busy &= ~(1u << k); break; }
    errno = e;
}
// names: one, or several with | between them: then every line of the file begins with the number of the millisecond and that of the thread, so that one sees what all of them did at one moment
void run(std::string file, std::string names, double from, double seconds) {
    prctl(PR_SET_NAME, "profile"); long long start = tmx::host::clock_now(); auto until = [&](double t) { long long end = start + (long long)(t * 1e9); timespec x{ (time_t)(end / 1000000000), (long)(end % 1000000000) }; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &x, nullptr) == EINTR) {} };
    int n = 0; for (size_t a = 0; a <= names.size() && n < MOST;) { const size_t b = std::min(names.find('|', a), names.size()); threads[n++].name = names.substr(a, b - a); a = b + 1; } struct sigaction a{}; a.sa_sigaction = look; a.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART; sigaction(SIGPROF, &a, nullptr); until(from);
    if (DIR* d = opendir("/proc/self/task")) { while (dirent* e = readdir(d)) { char p[64], c[32]{}; snprintf(p, sizeof p, "/proc/self/task/%.20s/comm", e->d_name); if (FILE* f = fopen(p, "r")) { if (!fgets(c, sizeof c, f)) c[0] = 0; fclose(f); } for (int k = 0; k < n; k++) if (!threads[k].id && !strncmp(c, threads[k].name.c_str(), threads[k].name.size())) { threads[k].id = atoi(e->d_name); break; } } closedir(d); }
    for (int k = 0; k < n; k++) { if (!threads[k].id) fprintf(stderr, "profile: no thread %s\n", threads[k].name.c_str()); threads[k].samples.resize((size_t)(seconds * 1000)); } how_many = n;
    for (int i = 0; i < (int)(seconds * 1000); i++) { until(from + i / 1000.0); now = i; for (int k = 0; k < n; k++) if (threads[k].id && !(busy.fetch_or(1u << k) >> k & 1) && syscall(SYS_tgkill, getpid(), threads[k].id, SIGPROF)) threads[k].id = 0; } until(from + seconds + .1);
    Dl_info me{}; dladdr((void*)&run, &me); unsigned long long base = (unsigned long long)me.dli_fbase; if (FILE* f = fopen(file.c_str(), "w")) { for (int i = 0; i < (int)(seconds * 1000); i++) for (int k = 0; k < n; k++) { const Sample& s = threads[k].samples[(size_t)i]; if (!s.at[0]) continue; if (n > 1) fprintf(f, "%d %d ", i, k); for (auto x : s.at) if (x) fprintf(f, "%llx ", x - base); fputc('\n', f); } fclose(f); }
    if (FILE* f = fopen((file + ".maps").c_str(), "w")) { if (FILE* m = fopen("/proc/self/maps", "r")) { char l[512]; while (fgets(l, sizeof l, m)) { unsigned long long x, y; char r[8], n_[300] = ""; if (sscanf(l, "%llx-%llx %7s %*s %*s %*s %299[^\n]", &x, &y, r, n_) >= 3 && r[2] == 'x') fprintf(f, "%llx %llx %s\n", x - base, y - base, n_); } fclose(m); } fclose(f); }      // whose the other addresses are
}
struct Start { Start() { const char* e = getenv("TMX_PROFILE"); if (!e) return; std::string s = e, p[4]; int i = 0; for (char c : s) if (c == ';' && i < 3) i++; else p[i] += c; std::thread(run, p[0], p[1], atof(p[2].c_str()), atof(p[3].c_str())).detach(); } } start;
}
