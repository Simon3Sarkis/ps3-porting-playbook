// When the port itself fails: which exception, in which module, on which thread, and how that thread came there. An address alone says nothing once it lies in a DLL of the driver or of Windows
#ifdef _WIN32                                                          // Linux: runtime/linux/failure.cpp
#include "rt.h"

namespace tmx::rt {
void pads_quiet(bool close); extern bool (*program_stopped)(const char* why);                       // launcher/overlay/program.h
static thread_local bool walking;
static std::string place(u64 at) {
    char f[MAX_PATH] = "?", l[MAX_PATH + 32]; HMODULE m = nullptr; if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char*)at, &m) || !m) { snprintf(l, sizeof l, "no module at %llX", at); return l; }
    if (m == GetModuleHandleW(nullptr)) { snprintf(l, sizeof l, "exe+%llX", at - (u64)m); return l; }
    GetModuleFileNameA(m, f, MAX_PATH); const char* s = strrchr(f, '\\'); snprintf(l, sizeof l, "%s+%llX", s ? s + 1 : f, at - (u64)m); return l;
}
static bool up(CONTEXT& c) {                                          // to the caller. The stack may be ruined: then Windows' own code fails in here, and that is not to be reported again
    __try {
        u64 base, frame; void* data; SIZE_T n; if (auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) { RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr); return true; }
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)c.Rsp, &c.Rip, 8, &n)) return false; c.Rsp += 8; return true;      // a function that needs no entry, or a jump to where no code is
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static std::string places(CONTEXT c) {
    std::string t; walking = true; for (int i = 0, lost = 0; i < 32 && c.Rip && lost < 2; i++) { std::string p = place(c.Rip); lost = p.compare(0, 9, "no module") ? 0 : lost + 1; t += (i ? " < " : "") + p; u64 at = c.Rsp; if (!up(c) || c.Rsp <= at) break; }
    walking = false; return t;
}
static std::string who(HANDLE t) {                                    // the name, or where it was started: a thread of the driver has none
    char l[400]; wchar_t* w = nullptr; if (SUCCEEDED(GetThreadDescription(t, &w)) && w && *w) { snprintf(l, sizeof l, "\"%ls\" (%lu)", w, GetThreadId(t)); return l; }
    using Ask = LONG(WINAPI*)(HANDLE, int, void*, ULONG, ULONG*); void* from = nullptr; if (auto ask = (Ask)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread")) ask(t, 9, &from, sizeof from, nullptr); return "without a name (" + std::to_string(GetThreadId(t)) + "), started at " + place((u64)from);
}
static CONTEXT over; static HANDLE over_thread;
static DWORD WINAPI overflow(void*) { log("STOPPED: host stack overflow at %s, thread %s; came from %s", place(over.Rip).c_str(), who(over_thread).c_str(), places(over).c_str()); pads_quiet(false); if (program_stopped) program_stopped("a thread of the port needed more stack than it has"); finish(4, "stopped"); }
static LONG CALLBACK crash(EXCEPTION_POINTERS* e) {
    if (walking) return EXCEPTION_CONTINUE_SEARCH; auto& x = *e->ExceptionRecord; u32 code = x.ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW) { over = *e->ContextRecord; over_thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId()); CreateThread(nullptr, 0, overflow, nullptr, 0, nullptr); for (;;) Sleep(1000); }      // hardly any stack is left here
    bool access = code == EXCEPTION_ACCESS_VIOLATION, last = code >> 28 == 0xC && x.ExceptionFlags & EXCEPTION_NONCONTINUABLE;      // last: Windows itself gives up (a damaged heap, a stack that cannot be unwound) and would end the program without a word
    if (!access && !last && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO) return EXCEPTION_CONTINUE_SEARCH;      // a C++ exception, a debugger's message: whoever throws it catches it
    std::string at = place((u64)x.ExceptionAddress), more = ", thread " + who(GetCurrentThread()) + "; came from " + places(*e->ContextRecord); if (!access) stop("%s: exception %08X at %s%s", last ? "Windows ends the program" : "the port itself failed", code, at.c_str(), more.c_str());
    const char* what = x.ExceptionInformation[0] == 8 ? "jump to" : x.ExceptionInformation[0] ? "write to" : "read from"; u64 a = x.ExceptionInformation[1], guest = a - (u64)g;
    if (guest < 0x100010000ull) stop("%s guest address %llX, which has no memory (host code at %s)%s", what, guest, at.c_str(), more.c_str()); stop("the port itself failed: exception %08X at %s, %s address %llX%s", code, at.c_str(), what, a, more.c_str());
}
void failures_start() { AddVectoredExceptionHandler(1, crash); }
}
#endif
