// The folders of an older version of the port get their names of today (take_over_folders): folders_test EMPTY_FOLDER       with whatever game.txt calls `renamed`; nothing of a game is needed
#include "../src/sources.h"
#include <cstdio>
#include <fstream>
#include <windows.h>
using namespace tmx; using namespace tmx::ui;
static int checks, failed; static void check(bool ok, const char* what, int line, const std::string& more) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s   %s\n", line, what, more.c_str()); } }
#define CHECK(x) check(bool(x), #x, __LINE__, said())
static std::vector<std::string> told; static std::string said() { std::string s; for (auto& x : told) s += x + " | "; return s; }
static void put(const fs::path& p, const std::string& text) { std::error_code e; fs::create_directories(p.parent_path(), e); std::ofstream(p, std::ios::binary) << text; }
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
int wmain(int n, wchar_t** a) {
    if (n < 2) return 2; const fs::path t = fs::absolute(a[1]) / L"data \u00DC"; auto& all = game_file().renamed; if (all.empty()) { printf("no renamed folders in game.txt\n"); return 0; } std::error_code e;
    auto fill = [&](const fs::path& d) { for (auto& x : all) { put(d / fs::u8path(x.before) / "one.elf", "1 " + x.before); put(d / fs::u8path(x.before) / "spu/two.bin", "2 " + x.before); } };
    CHECK(!has_old_folders(t / "a")); told = take_over_folders(t / "a"); CHECK(told.empty() && !fs::exists(t / "a", e));                                 // a new place
    fill(t / "b"); put(t / "b/user/settings.ini", "x"); CHECK(has_old_folders(t / "b")); told = take_over_folders(t / "b"); CHECK(told.size() == all.size()); for (auto& x : all) { const fs::path now = t / "b" / fs::u8path(x.now); CHECK(get(now / "one.elf") == "1 " + x.before && get(now / "spu/two.bin") == "2 " + x.before); CHECK(!fs::exists(t / "b" / fs::u8path(x.before), e)); }
    CHECK(get(t / "b/user/settings.ini") == "x"); CHECK(!has_old_folders(t / "b")); told = take_over_folders(t / "b"); CHECK(told.empty());                // once is enough
    fill(t / "c"); put(t / "c" / fs::u8path(all[0].now) / "one.elf", "new"); told = take_over_folders(t / "c"); CHECK(get(t / "c" / fs::u8path(all[0].now) / "one.elf") == "new" && get(t / "c" / fs::u8path(all[0].before) / "one.elf") == "1 " + all[0].before); CHECK(said().find("left alone") != std::string::npos);      // nothing is overwritten
    fill(t / "d"); { const fs::path f = t / "d" / fs::u8path(all[0].before) / "one.elf"; HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); told = take_over_folders(t / "d"); CHECK(said().find("could not be renamed") != std::string::npos && fs::exists(f, e)); CloseHandle(h); } told = take_over_folders(t / "d"); CHECK(!has_old_folders(t / "d"));      // a file in it is open: the next start does it
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
