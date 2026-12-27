// Stands in for tmx.exe in starter_test.py: writes down how it was started
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <initializer_list>
int wmain(int n, wchar_t** a) {
    if (n > 1 && !wcscmp(a[1], L"fail")) return 3; if (n > 1 && !wcscmp(a[1], L"stay")) Sleep(9000);
    FILE* f = _wfopen(L"started.part", L"wb"); if (!f) return 1; wchar_t w[2000]; auto put = [&](const wchar_t* k, const wchar_t* v) { char b[6000]; WideCharToMultiByte(CP_UTF8, 0, v, -1, b, sizeof b, nullptr, nullptr); fprintf(f, "%ls=%s\n", k, b); };
    GetCurrentDirectoryW(2000, w); put(L"folder", w); for (const wchar_t* k : { L"TMX_USER", L"TMX_LOG" }) { w[0] = 0; GetEnvironmentVariableW(k, w, 2000); put(k, w); } for (int i = 1; i < n; i++) put(L"argument", a[i]);
    put(L"window", GetConsoleWindow() && IsWindowVisible(GetConsoleWindow()) ? L"yes" : L"no"); fclose(f); return !MoveFileExW(L"started.part", L"started.txt", MOVEFILE_REPLACE_EXISTING);
}
