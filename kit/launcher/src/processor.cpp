// Before anything else of the program: does this processor know the instructions that the game's part is compiled with? Even the start of that part would crash without them.
// Only Windows itself may be called here, and this file is compiled without those instructions. TMX_OLD_PROCESSOR=1 pretends, for tests.
#include <windows.h>
#include "prepare.h"
#include "launcher_names.h"
static int __cdecl processor_first() {
    if (tmx::ui::cpu_can() && !GetEnvironmentVariableW(L"TMX_OLD_PROCESSOR", nullptr, 0)) return 0; static const char say[] = "This PC's processor is too old for this port: it needs AVX2 and FMA (Intel from 2013, AMD from 2015).\n"; DWORD n; HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE); if (h && h != INVALID_HANDLE_VALUE) WriteFile(h, say, sizeof say - 1, &n, nullptr);
    if (!wcsstr(GetCommandLineW(), L"--prepare") && !wcsstr(GetCommandLineW(), L"--hidden") && !GetEnvironmentVariableW(L"RECOMPLAUNCHER", nullptr, 0)) MessageBoxA(nullptr, say, GAME_TITLE, MB_ICONERROR | MB_SETFOREGROUND); TerminateProcess(GetCurrentProcess(), 3); return 3;
}
#pragma section(".CRT$XIB", long, read)
extern "C" __declspec(allocate(".CRT$XIB")) int (__cdecl* const processor_is_first)() = processor_first;
#pragma comment(linker, "/include:processor_is_first")
