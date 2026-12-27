// PROGRAM.exe in the folder of a game: starts build\runtime\tmx.exe there, so that a port that was built on this PC opens with a double click. Built by tools/make_exe.py.
// Nothing of the game is in it. It is not the program for players: that one brings the setup along (launcher/src, tools/make_release.ps1).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
static bool is_set(const wchar_t* name) { return GetEnvironmentVariableW(name, nullptr, 0) || GetLastError() != ERROR_ENVVAR_NOT_FOUND; }
static void give(const wchar_t* name, const wchar_t* value) { if (!is_set(name)) SetEnvironmentVariableW(name, value); }      // what somebody has set already stays
static int sorry(const std::wstring& text) { wchar_t title[300] = L""; LoadStringW(GetModuleHandleW(nullptr), 1, title, 300); if (!is_set(L"TMX_NO_BOX")) MessageBoxW(nullptr, text.c_str(), title, MB_OK | MB_ICONERROR); return 1; }
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR more, int) {
    std::wstring here(32768, 0); here.resize(GetModuleFileNameW(nullptr, here.data(), (DWORD)here.size())); here.resize(here.find_last_of(L'\\'));      // the folder may be moved as a whole
    const std::wstring game = here + L"\\build\\runtime\\tmx.exe"; if (GetFileAttributesW(game.c_str()) == INVALID_FILE_ATTRIBUTES) return sorry(L"The game was not found:\n\n" + game + L"\n\nThis file has to stay in the folder of the port, and the port has to be built.");
    give(L"TMX_USER", L"user"); give(L"TMX_LOG", L"build\\run\\log.txt"); CreateDirectoryW((here + L"\\build\\run").c_str(), nullptr);       // saves and settings; the log, in a folder of its own as with the packed program, because the runtime keeps its tape of the controls beside it (tape.cpp)
    std::wstring line = L"\"" + game + L"\""; if (more && *more) line += L" " + std::wstring(more); STARTUPINFOW s{}; s.cb = sizeof s; PROCESS_INFORMATION p{};
    if (!CreateProcessW(game.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, here.c_str(), &s, &p)) { const DWORD e = GetLastError(); return sorry(L"Windows could not start the game (error " + std::to_wstring(e) + L"):\n\n" + game); }      // tmx.exe is a console program: no black window beside the game
    AllowSetForegroundWindow(p.dwProcessId); DWORD code = 0; if (WaitForSingleObject(p.hProcess, 5000) == WAIT_OBJECT_0) GetExitCodeProcess(p.hProcess, &code); CloseHandle(p.hThread); CloseHandle(p.hProcess); if (!code) return 0;
    wchar_t log[2000] = L""; GetEnvironmentVariableW(L"TMX_LOG", log, 2000); return sorry(L"The game ended at once (code " + std::to_wstring(code) + L"). The reason is at the end of its log:\n\n" + log);      // before it draws, the game itself shows no window with the reason (stop() in core.cpp)
}
