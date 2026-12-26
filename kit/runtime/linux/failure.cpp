// When the port itself fails, on Linux: which signal, in which module, on which thread, and how that thread came there (the runtime keeps frame pointers for this)
#include "../src/rt.h"
#include "host.h"
#include <csignal>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <ucontext.h>
namespace tmx::rt {
extern bool (*program_stopped)(const char* why);                       // launcher/overlay/program.h
static std::string place(u64 at) { char l[400]; Dl_info i{}; static char own; Dl_info me{}; dladdr(&own, &me); if (!dladdr((void*)at, &i) || !i.dli_fbase) { snprintf(l, sizeof l, "no module at %llX", at); return l; } const char* s = i.dli_fname ? strrchr(i.dli_fname, '/') : nullptr; snprintf(l, sizeof l, "%s+%llX", i.dli_fbase == me.dli_fbase ? "exe" : s ? s + 1 : "?", at - (u64)i.dli_fbase); return l; }
static bool look(u64 at, void* to, size_t n) { iovec a{ to, n }, b{ (void*)at, n }; return process_vm_readv(getpid(), &a, 1, &b, 1, 0) == (ssize_t)n; }   // a ruined stack does not make a second failure
static std::string places(u64 ip, u64 bp, u64 sp) {
    std::string t = place(ip); if (t.compare(0, 9, "no module") == 0) { u64 back; if (look(sp, &back, 8)) t += " < " + place(back); }   // a jump to where no code is: who made it stands on the stack
    for (int i = 0; i < 32; i++) { u64 f[2]; if (!look(bp, f, 16) || !f[1]) break; std::string p = place(f[1]); if (p.compare(0, 9, "no module") == 0) break; t += " < " + p; if (f[0] <= bp) break; bp = f[0]; } return t;
}
static void crash(int n, siginfo_t* s, void* context) {
    auto& r = ((ucontext_t*)context)->uc_mcontext.gregs; u64 ip = (u64)r[REG_RIP], bp = (u64)r[REG_RBP], sp = (u64)r[REG_RSP], a = (u64)s->si_addr; char name[32] = "?"; pthread_getname_np(pthread_self(), name, sizeof name);
    std::string at = place(ip), who, more; if (void* f = host::nameless_start()) who = "without a name (" + std::to_string(GetCurrentThreadId()) + "), started at " + place((u64)f); else who = "\"" + std::string(name) + "\" (" + std::to_string(GetCurrentThreadId()) + ")"; more = ", thread " + who + "; came from " + places(ip, bp, sp);
    if (n == SIGABRT) stop("the port ended itself (abort) at %s%s", at.c_str(), more.c_str()); if (n != SIGSEGV && n != SIGBUS) stop("the port itself failed: signal %d at %s%s", n, at.c_str(), more.c_str());
    if (a - (sp - 0x20000) < 0x21000) { log("STOPPED: host stack overflow at %s%s", at.c_str(), more.c_str()); if (program_stopped) program_stopped("a thread of the port needed more stack than it has"); finish(4, "stopped"); } const char* what = a == ip ? "jump to" : r[REG_ERR] & 2 ? "write to" : "read from"; u64 guest = a - (u64)g;
    if (s->si_code == SI_KERNEL) stop("the port itself failed: exception C0000005 at %s, an address that cannot exist%s", at.c_str(), more.c_str()); if (guest < 0x100010000ull) stop("%s guest address %llX, which has no memory (host code at %s)%s", what, guest, at.c_str(), more.c_str()); stop("the port itself failed: exception C0000005 at %s, %s address %llX%s", at.c_str(), what, a, more.c_str());
}
void failures_start() { struct sigaction a{}; a.sa_sigaction = crash; a.sa_flags = SA_SIGINFO | SA_ONSTACK; sigemptyset(&a.sa_mask); for (int n : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT }) sigaction(n, &a, nullptr); signal(SIGPIPE, SIG_IGN); }
}
namespace tmx::host {
static constexpr size_t kStack = 256 << 10; static thread_local void* room;   // a stack of its own for crash(): the thread's may be used up
void thread_begins() { void* p = mmap(nullptr, kStack, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) return; room = p; stack_t s{}; s.ss_sp = p; s.ss_size = kStack; sigaltstack(&s, nullptr); }
void thread_ends() { if (!room) return; stack_t s{}; s.ss_flags = SS_DISABLE; sigaltstack(&s, nullptr); munmap(room, kStack); room = nullptr; }
}
