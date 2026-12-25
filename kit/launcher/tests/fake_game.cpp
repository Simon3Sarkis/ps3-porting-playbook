// Stands in for the game in launcher_test ("Twisted Metal.exe" --engine): does with the variables what runtime/src/prepare.cpp promises. FAKE: ok, bad, crash, slow (asked to stop it takes half a second more, as the driver may, and writes stopped.txt). What TMX_DISC is goes to seen.txt
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <windows.h>
int main(int n, char** a) {
    if (n != 2 || strcmp(a[1], "--engine")) return 8; const wchar_t* f = _wgetenv(L"FAKE"); std::wstring how = f ? f : L""; if (const wchar_t* d = _wgetenv(L"TMX_DISC")) { char s[600] = ""; WideCharToMultiByte(CP_UTF8, 0, d, -1, s, 600, nullptr, nullptr); if (FILE* o = fopen("seen.txt", "wb")) { fputs(s, o); fclose(o); } }
    const wchar_t* file = _wgetenv(L"TMX_SHADER_PROGRESS"); if (!getenv("TMX_BUILD_SHADERS") || !file) return 9; if (how == L"bad") { FILE* o = fopen("build/run/log.txt", "wb"); if (o) { fputs("   0.123456 -            Reading\n   1.250000 -            No such card is here\n", o); fclose(o); } return 1; } if (how == L"crash") return (int)0xC0000005;
    HANDLE stop = nullptr; if (const char* s = getenv("TMX_SHADER_STOP")) stop = OpenEventA(SYNCHRONIZE, FALSE, s); if (!stop) return 7;
    for (int i = 0; i <= 40; i++) { std::wstring part = std::wstring(file) + L".part"; if (FILE* o = _wfopen(part.c_str(), L"wb")) { fprintf(o, "%d %d\n%d\n", i, i ? 40 : 0, 40 - i); fclose(o); MoveFileExW(part.c_str(), file, MOVEFILE_REPLACE_EXISTING); } if (!WaitForSingleObject(stop, how == L"slow" ? 1000 : 40)) { Sleep(500); if (FILE* o = fopen("stopped.txt", "wb")) { fputs("whole", o); fclose(o); } return 2; } } return 0;
}
