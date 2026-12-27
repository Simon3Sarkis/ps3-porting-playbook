// The report of the port's own failures: this program starts itself, fails in one way after the other and looks at what the report says. It must name the module, the thread and the way there, and it must end, also on a ruined stack
#include "test.h"
#include <intrin.h>
#include <thread>
namespace tmx::rt { void failures_start(); }
#pragma clang diagnostic ignored "-Winfinite-recursion"
__declspec(noinline) static int deeper(volatile char* p) { volatile char b[4000]; b[0] = p ? p[0] : 0; return deeper(b) + b[0]; }
__declspec(noinline) static void ruin() { volatile char* p = (volatile char*)_AddressOfReturnAddress(); for (int i = 0; i < 3000; i++) p[i] = 0x41; *(volatile int*)0x10 = 1; }
// its caller is found by way of a register that is no longer right: Windows' own code for the way up fails there, inside the report
__declspec(noinline) static void frame(size_t n) { volatile char* p = (volatile char*)_alloca(n); p[0] = p[n - 1] = 1; __asm__ volatile("movq $0x1000, %%rbp\n movl $1, 0x10" ::: "memory"); }
static void fail(const std::string& how) {
    failures_start(); if (how == "own") *(volatile int*)0x10 = 1; if (how == "guest") g[0x7FF00000] = 1; if (how == "nowhere") ((void (*volatile)())0x10)(); if (how == "ruined") ruin(); if (how == "frame") frame(strlen(how.c_str()) * 100); if (how == "deep") deeper(nullptr);
    if (how == "windows") { auto f = (void(WINAPI*)(void*, size_t, int))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlFillMemory"); f((void*)0x10, 100, 1); }
    if (how == "named") std::thread([] { SetThreadDescription(GetCurrentThread(), L"a helper"); *(volatile int*)0x10 = 1; }).join(); if (how == "nameless") { CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { *(volatile int*)0x10 = 1; return 0; }, nullptr, 0, nullptr)); Sleep(20000); }
}
static void failures(Ppu&) {
    if (const char* how = getenv("TMX_FAILS"); how && *how) { fail(how); return; }
    char me[MAX_PATH]; GetModuleFileNameA(nullptr, me, MAX_PATH);
    auto child = [&](const char* how, int& code) {
        _putenv((std::string("TMX_FAILS=") + how).c_str()); std::string t; u64 a = micros(); FILE* f = /* cmd takes the outer quotes away: the name of a game may hold & or () */ _popen(("\"\"" + std::string(me) + "\" failures\"").c_str(), "rb"); char b[4096];
        for (size_t n; f && (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); code = f ? _pclose(f) : -1; _putenv("TMX_FAILS="); CHECK(micros() - a < 15000000); return t; };
    struct { const char* how; int code; const char* words[4]; } all[] = {
        { "own", 3, { "the port itself failed: exception C0000005 at exe+", "write to address 10, thread ", "; came from exe+", " < exe+" } }, { "guest", 3, { "write to guest address 7FF00000, which has no memory (host code at exe+", "; came from exe+", " < exe+" } },
        { "windows", 3, { "C0000005 at ntdll.dll+", "; came from ntdll.dll+", " < exe+" } }, { "nowhere", 3, { "C0000005 at no module at 10, jump to address 10", "came from no module at 10 < exe+" } }, { "named", 3, { "thread \"a helper\" (", "; came from exe+" } },
        { "nameless", 3, { "thread without a name (", "started at exe+", "; came from exe+" } }, { "ruined", 3, { "C0000005 at exe+", "; came from exe+" } }, { "frame", 3, { "C0000005 at exe+", "; came from exe+" } },
        { "deep", 4, { "host stack overflow at exe+", "; came from exe+", " < exe+" } } };
    for (auto& x : all) { int code; std::string t = child(x.how, code); bool good = code == x.code; for (auto* w : x.words) good &= !w || t.find(w) != t.npos; CHECK(good); if (!good) printf("  %s: exit %d\n%s\n", x.how, code, t.substr(0, 1500).c_str()); }
}
static Test t1("failures", failures);
