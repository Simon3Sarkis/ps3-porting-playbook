// Stands in for RPCS3 where the unpacking of the update is tested without the real packages, or with an RPCS3 that does not do its work.
// FAKE=hang, window or nothing: it doesn't. FAKE=key, late: a file it cannot decrypt (late: FAKE_OUT comes after all). FAKE=install: a made-up package (made_up.py) is "installed" by copying the folder FAKE_UPDATE and writing the package's version into it, and each one asks for the one before, as the real ones do; everything else goes to the real program FAKE_REAL. FAKE_NOTE: a file where it writes down where it ran.
// FAKE=unlock: what --decrypt is asked for lies in the folder FAKE_OPEN under the name it gives (GAME.SELF -> GAME.elf). FAKE_ASKS=GAME.SELF: for this one it wants a line first, as the real one does, and compares it with the file FAKE_RIGHT; FAKE_HOW=console: it opens a console of its own for that and reads only there. FAKE_THEN=nothing, window or hang: it got the line and then makes nothing. Whatever it is told it also notes and says: nothing of that may stay.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <windows.h>
namespace fs = std::filesystem;
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static std::string version_in(const fs::path& sfo) { std::string s = get(sfo); size_t i = s.find("01.0", 20); return i == s.npos ? "" : s.substr(i, 5); }      // APP_VER is the first of them
int wmain(int n, wchar_t** a) {
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); const wchar_t* own = _wgetenv(L"RPCS3_CONFIG_DIR"); if (const char* note = getenv("FAKE_NOTE")) if (FILE* f = fopen(note, "a, ccs=UTF-8")) { fwprintf(f, L"%ls|%ls|%ls\n", me, own ? L"told where" : L"not told", n > 1 ? a[1] : L""); fclose(f); }
    const char* how = getenv("FAKE"); std::string h = how ? how : ""; if (h == "hang") Sleep(600000); if (h == "window") MessageBoxA(nullptr, "Is this seen by anybody?", "RPCS3: Fatal Error", MB_OK);
    if ((h == "key" || h == "late") && n > 2 && own) {                // as the real one with a file it has no key for: it notes that and waits for ever. late: the file comes all the same
        fs::create_directories(fs::path(own) / "log"); { std::ofstream f(fs::path(own) / "log/RPCS3.log"); f << "E Failed to decrypt the file\n"; } if (h == "key") Sleep(600000);
        Sleep(1500); std::ofstream(_wgetenv(L"FAKE_OUT"), std::ios::binary) << "made-up"; return 0; }
    if (h == "unlock" && n > 2 && !wcscmp(a[1], L"--decrypt") && own) {
        const fs::path in = a[2], open = fs::path(_wgetenv(L"FAKE_OPEN")) / in.filename().replace_extension(".elf"); auto var = [](const char* v) { const char* x = getenv(v); return std::string(x ? x : ""); }; const HANDLE typed = GetStdHandle(STD_INPUT_HANDLE); const bool pipe = GetFileType(typed) == FILE_TYPE_PIPE; std::string line = "-";
        if (in.filename() == fs::path(var("FAKE_ASKS"))) {
            HANDLE from = typed; if (var("FAKE_HOW") == "console") { FreeConsole(); AllocConsole(); from = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); }
            line.clear(); char c; DWORD got; while (line.size() < 200 && ReadFile(from, &c, 1, &got, nullptr) && got && c != '\n') if (c != '\r') line += c;
            fs::create_directories(fs::path(own) / "log"); for (const char* f : { "log/RPCS3.log", "log/RPCS3.log.gz", "log/TTY.log", "RPCS3.log", "TTY.log" }) std::ofstream(fs::path(own) / f) << "\xC2\xB7" "E {main} it was told " << line << "\n"; printf("it was told %s\n", line.c_str()); fflush(stdout); }
        std::string right = get(_wgetenv(L"FAKE_RIGHT") ? _wgetenv(L"FAKE_RIGHT") : L""); const bool ok = line == "-" || line == right; if (FILE* f = fopen(getenv("FAKE_NOTE"), "a, ccs=UTF-8")) { fwprintf(f, L"%ls: %ls, %ls\n", in.filename().c_str(), line == "-" ? L"asks nothing" : ok ? L"was told the right line" : L"was told something else", pipe ? L"something to read" : L"nothing to read"); fclose(f); }
        if (line != "-") { const std::string then = var("FAKE_THEN"); if (then == "hang") Sleep(600000); if (then == "window") MessageBoxA(nullptr, "Is this seen by anybody?", "RPCS3: Fatal Error", MB_OK); if (then == "nothing") return 1; } if (!ok) return 1;
        std::ofstream(in.parent_path() / open.filename(), std::ios::binary) << get(open); return 0; }
    if (h == "install" && n > 2 && !wcscmp(a[1], L"--headless") && own) {
        std::string k = get(fs::path(a[2]).parent_path().parent_path() / "PKGDIR/PKG00/INSTALL.PKG"); if (k.size() < 0xF0) return 1; std::string version, needs; size_t at = 0xC0; auto be = [&](size_t i) { return (size_t)(unsigned char)k[i] << 24 | (size_t)(unsigned char)k[i + 1] << 16 | (size_t)(unsigned char)k[i + 2] << 8 | (unsigned char)k[i + 3]; }; auto text = [&](size_t i) { char t[8]; snprintf(t, sizeof t, "%02x.%02x", (unsigned char)k[i], (unsigned char)k[i + 1]); return std::string(t); };
        for (size_t i = 0, many = be(12); i < many && at + 8 < k.size(); i++) { size_t what = be(at), len = be(at + 4); if (what == 8) version = text(at + 14); if (what == 11) needs = text(at + 8); at += 8 + len; }
        fs::path game = fs::path(own) / "dev_hdd0/game" / k.substr(0x37, 9); std::string have = fs::exists(game / "PARAM.SFO") ? version_in(game / "PARAM.SFO") : ""; printf("made-up package %s, needs \"%s\", there is \"%s\"\n", version.c_str(), needs.c_str(), have.c_str()); if (have != needs) { printf("Reason: Game install failed\n"); return 1; }
        std::error_code e; fs::create_directories(game, e); fs::copy(_wgetenv(L"FAKE_UPDATE"), game, fs::copy_options::recursive | fs::copy_options::overwrite_existing, e); std::string s = get(game / "PARAM.SFO"); size_t i = s.find("01.06"); if (e || i == s.npos) return 1; s.replace(i, 5, version); std::ofstream(game / "PARAM.SFO", std::ios::binary) << s; return 0; }
    if (const wchar_t* real = _wgetenv(L"FAKE_REAL")) { std::wstring c = L"\"" + std::wstring(real) + L"\""; for (int i = 1; i < n; i++) c += L" \"" + std::wstring(a[i]) + L"\""; STARTUPINFOW s{ sizeof s }; PROCESS_INFORMATION p; if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &s, &p)) return 9; WaitForSingleObject(p.hProcess, INFINITE); DWORD r = 0; GetExitCodeProcess(p.hProcess, &r); return (int)r; }
    printf("nothing was installed\n"); return 0;
}
