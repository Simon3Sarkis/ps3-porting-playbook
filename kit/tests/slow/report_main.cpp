// The report's parts of a made-up player, with stand-ins for the rest of the launcher: report_main FOLDER OUT  writes the .zip into OUT and says its parts. slow_test.py reads it again
#include "../../launcher/src/options.h"
#include "../../launcher/src/report.h"
#include "../../launcher/src/sources.h"
#include "../../runtime/src/game_file.h"
#include <cstdio>
#include <fstream>
#include <sstream>
namespace tmx { const GameFile& game_file() { static const GameFile g = [] { GameFile x; x.title = "Boat"; x.version = "1.0"; return x; }(); return g; } }
namespace tmx::ui {
std::wstring program_name() { return L"Boat"; } std::string utf8(const fs::path& p) { const auto s = p.u8string(); return { s.begin(), s.end() }; }
}
#ifdef __linux__
#include <windows.h>
BOOL GetMonitorInfoW(HMONITOR, MONITORINFO*) { return FALSE; } BOOL EnumDisplaySettingsW(LPCWSTR, DWORD, DEVMODEW*) { return FALSE; } void* tmx_vulkan(void*, const char*) { return nullptr; } namespace tmx::host { void thread_begins() {} void thread_ends() {} }
#endif
int main(int, char** a) {
    using namespace tmx::ui; Cleaner c; know_this_pc(c); c.word("Annabelle Smithers"); const auto v = report_parts(fs::path(a[1]), {}, {}, &c); for (auto& p : v) printf("%s: %s\n", p.file.c_str(), p.what.c_str());
    fs::path out; const std::string e = report_save(v, fs::path(a[2]), out); if (!e.empty()) { puts(e.c_str()); return 1; } return 0;
}
