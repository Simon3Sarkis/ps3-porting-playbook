// Stands in for tmx_code.dll (TMX_CODE=this file) in program_test.py, part `stops`: fails in the very first call, as a DLL did that was made with a wrong module.cpp. No picture is ever drawn, so no graphics card is needed.
// BAD_CODE: null (jumps to address 0), stack (uses up its stack), raise (an exception that is nobody's business), fast (Windows ends the program at once); version (says that it belongs to another version)
#include <cstdlib>
#include <cstring>
#include <windows.h>
#pragma clang diagnostic ignored "-Winfinite-recursion"              // it is meant: until the stack is used up
static volatile int depth; static __declspec(noinline) int deeper(int n) { volatile char big[4000]; big[0] = (char)n; depth = n; int r = deeper(n + 1) + big[0]; return r + big[(unsigned)r % 4000]; }
extern "C" __declspec(dllexport) const void* tmx_game_code(const void*, unsigned) {
    char how[20] = ""; GetEnvironmentVariableA("BAD_CODE", how, sizeof how);
    if (!strcmp(how, "null")) { void (*volatile f)() = nullptr; f(); } if (!strcmp(how, "stack")) return (const void*)(size_t)deeper(1); if (!strcmp(how, "raise")) RaiseException(0xE0545354, EXCEPTION_NONCONTINUABLE, 0, nullptr); if (!strcmp(how, "fast")) __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    return nullptr;
}
