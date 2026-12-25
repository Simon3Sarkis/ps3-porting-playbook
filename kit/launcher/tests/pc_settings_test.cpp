// pc_settings_test.exe EMPTY_FOLDER     the settings as the menus in the game use them: lists, changes, saving, defaults for this PC, several threads
#include "pc_settings.h"
#include "options.h"
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <map>
#include <thread>
#include <windows.h>
using namespace tmx; static int checks, failed;
#define CHECK(x) (checks++, (x) ? (void)0 : (void)(failed++, printf("FAILED line %d: %s\n", __LINE__, #x)))
static std::string in_file(const std::wstring& f, const char* part, const char* name) { std::string t, v; ui::Ini i; if (!ui::read_file(f, t)) return "no file"; i.parse(t); return i.find(part, name, v) ? v : "nothing"; }
int wmain(int n, wchar_t** a) {
    if (n < 2) return printf("pc_settings_test.exe EMPTY_FOLDER\n"), 2; std::filesystem::path d = a[1]; std::filesystem::create_directories(d); std::wstring f = (d / "settings.ini").wstring(); DeleteFileW(f.c_str());
    // before start: defaults, nothing on the drive
    CHECK(pc::value("vsync") == "1"); CHECK(!pc::save()); CHECK(!pc::restart_needed()); pc::Row r;
    // the first start
    std::map<std::string, std::string> told; pc::on_change([&](auto& p, auto& k, auto& v) { told[p + "/" + k] = v; }); pc::start(f); CHECK(std::filesystem::exists(f)); CHECK(pc::value("screen_mode") == "1"); CHECK(in_file(f, "picture", "fullscreen") == "1"); CHECK(!pc::restart_needed());
    // lists
    auto pages = pc::pages(); CHECK(!pages.empty() && pages[0] == "Display"); size_t sum = 0; for (auto& p : pages) { auto v = pc::rows(p); CHECK(!v.empty()); sum += v.size(); for (auto& x : v) { CHECK(x.page == p && !x.label.empty() && x.index >= 0 && x.index < (int)x.choices.size()); CHECK(x.is_key || x.choices.size() > 1); CHECK(x.text() == x.choices[(size_t)x.index].label); CHECK(x.original >= 0); } } CHECK(sum == pc::rows().size()); CHECK(!pc::row("nothing", r)); for (auto& x : ui::options()) CHECK(pc::row(x.key, r) == x.ready);
    // a change for the next start: not told, saved by itself, and wanted at the next start only while it differs
    CHECK(pc::row("vsync", r) && r.index == 1 && !r.live); CHECK(pc::set("vsync", 0)); CHECK(pc::value("vsync") == "0"); CHECK(told.empty()); CHECK(pc::restart_needed() && pc::restart_needed("vsync") && !pc::restart_needed("sound")); CHECK(in_file(f, "picture", "vsync") == "1"); Sleep(900); CHECK(in_file(f, "picture", "vsync") == "0"); CHECK(pc::set("vsync", 1)); CHECK(!pc::restart_needed());
    // what is refused
    CHECK(!pc::set("vsync", 2)); CHECK(!pc::set("vsync", -1)); CHECK(!pc::set_value("vsync", "yes")); CHECK(!pc::set("nothing", 0)); CHECK(!pc::set_value("vsync", "1\n[keys]")); for (auto& x : ui::options()) if (!x.ready) CHECK(!pc::set_value(x.key, x.values[0].value));
    // live ones are told at once, and only when they change
#if TMX_INPUT_LAYER
    CHECK(pc::row("vibration", r) && r.live); CHECK(pc::set("vibration", 0) && told["controls/vibration"] == "0"); told.clear(); CHECK(pc::set("vibration", 0) && told.empty()); CHECK(!pc::restart_needed());
    CHECK(pc::set_keys("key_pause", "Esc, F5") && told["keys/pause"] == "Esc, F5"); CHECK(!pc::set_keys("key_pause", "Esc, Nonsense")); CHECK(!pc::set_keys("vsync", "W")); CHECK(!pc::set("key_pause", 0)); CHECK(pc::value("key_pause") == "Esc, F5"); CHECK(pc::key_name(VK_LSHIFT) == "Left Shift"); auto u = pc::key_used_by("f5"); CHECK(u.size() == 1 && u[0] == "Pause"); CHECK(pc::key_used_by("F5", "key_pause").empty()); CHECK(pc::set_keys("key_previous", "Q, Wheel up"));
    // defaults of one page, then all
    CHECK(pc::set("sound", 0)); pc::defaults("Controls"); CHECK(pc::value("vibration") == "100" && pc::value("sound") == "0" && pc::value("key_pause") == "Esc, F5"); pc::defaults(); CHECK(pc::value("sound") == "1" && pc::value("key_pause") == "Esc" && pc::value("screen_mode") == "1"); for (auto& x : pc::rows()) CHECK(x.index == x.original);
#endif
    // what suits which PC
    { ui::Option e{ "gpu_effects", "Graphics", "", "", "picture", "effects", "cpu", true, true, { { "", "cpu" }, { "", "gpu" } } }; CHECK(pc::suits(e, { 2560, 1440, 24000 }) == "gpu"); CHECK(pc::suits(e, { 1920, 1080, 512 }) == "cpu"); e.values.pop_back(); CHECK(pc::suits(e, { 2560, 1440, 24000 }) == "cpu"); }
    { ui::Option e{ "frame_rate", "Performance", "", "", "picture", "fps", "30", true, true, { { "", "30" }, { "", "display" }, { "", "unlimited" } } }; CHECK(pc::suits(e, { 2560, 1440, 24000 }) == "unlimited"); CHECK(pc::suits(e, { 1280, 800, 0 }) == "unlimited"); e.values.pop_back(); CHECK(pc::suits(e, { 2560, 1440, 24000 }) == "30"); }
    ui::Option o{ "resolution", "Graphics", "", "", "", "", "1280x704", true, false, { { "", "1280x704" }, { "", "1920x1080" }, { "", "2560x1440" }, { "", "3840x2160" } } }; CHECK(pc::suits(o, { 3840, 2160, 24000 }) == "3840x2160"); CHECK(pc::suits(o, { 3840, 2160, 4000 }) == "2560x1440"); CHECK(pc::suits(o, { 1920, 1080, 24000 }) == "1920x1080"); CHECK(pc::suits(o, { 1920, 1200, 8000 }) == "1920x1080"); CHECK(pc::suits(o, { 3440, 1440, 12000 }) == "2560x1440"); CHECK(pc::suits(o, { 1920, 1080, 512 }) == "1280x704"); CHECK(pc::suits(o, {}) == "1280x704");
    // many threads, and the end writes what is waiting
    { std::vector<std::thread> t; for (int i = 0; i < 8; i++) t.emplace_back([i] { for (int k = 0; k < 300; k++) { pc::set("vsync", (i + k) & 1); (void)pc::rows("Display"); (void)pc::restart_needed(); } }); for (auto& x : t) x.join(); } pc::set("vsync", 0); pc::set("sound", 0); pc::finish(); CHECK(in_file(f, "picture", "vsync") == "0" && in_file(f, "sound", "on") == "0");
    // who has the setup: RecompLauncher, when it started the game
    { const char* was = getenv("RECOMPLAUNCHER"); std::string keep = was ? was : ""; for (auto [x, mine] : { std::pair("", true), { "0", true }, { "1", false }, { "yes", false } }) { _putenv((std::string("RECOMPLAUNCHER=") + x).c_str()); CHECK(pc::can_set_up() == mine); } _putenv(("RECOMPLAUNCHER=" + keep).c_str()); }
    pc::Leave l = pc::Leave::quit; int times = 0; pc::on_leave([&](pc::Leave w) { l = w; times++; }); pc::setup_again(); CHECK(l == pc::Leave::setup); pc::restart(); CHECK(l == pc::Leave::restart && times == 2);
    pc::Pc p = pc::this_pc(); printf("%d checks, %d failed (this PC: %d x %d, %d MB on the graphics card)\n", checks, failed, p.width, p.height, p.graphics_memory); return failed != 0;
}
