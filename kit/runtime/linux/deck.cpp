// Steam Deck: what the menus need to know about the system, and the start of the game once more
#include "../src/input.h"
#include "../../launcher/src/pc_settings.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <linux/close_range.h>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>
void place_as_at_first();                                              // threads.cpp
namespace tmx::rt { void log(const char* format, ...);
static std::string all_of(const char* file) { std::ifstream f(file, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static std::vector<char*> pieces(std::string& s) { std::vector<char*> v; for (size_t a = 0; a < s.size(); a += strlen(&s[a]) + 1) v.push_back(&s[a]); v.push_back(nullptr); return v; }      // "one\0two\0"
// The same program in the same process: Steam sees nothing of it. With the arguments and the surroundings it was started with, because the settings have been written into ours since, and there they would win over the file
void deck_again() {
    static std::string args = all_of("/proc/self/cmdline"), around = all_of("/proc/self/environ"); static char exe[4096]; const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1); if (n <= 0 || args.empty()) { log("the game cannot start itself once more"); return; } exe[n] = 0;
    log("the game starts once more"); fflush(nullptr); if (const char* l = getenv("TMX_LOG"); l && *l) { std::string was = l; if (was.ends_with(".txt")) was.resize(was.size() - 4); rename(l, (was + ".before.txt").c_str()); }      // as start.sh does
    if (syscall(SYS_close_range, 3u, ~0u, CLOSE_RANGE_CLOEXEC)) for (int i = 3; i < 1024; i++) close(i); place_as_at_first(); execve(exe, pieces(args).data(), pieces(around).data()); perror("the game cannot start once more");
}
namespace menus {
static bool gaming_mode() { const char* d = getenv("XDG_CURRENT_DESKTOP"); return getenv("SteamGamepadUI") || getenv("GAMESCOPE_WAYLAND_DISPLAY") || (d && !strcmp(d, "gamescope")); }
void deck_rows() {
    for (const char* k : { "screen_mode", "window_size" }) pc::grey(k, [] { return std::string(gaming_mode() ? "In Gaming Mode a game always fills the screen." : ""); });
    static const struct { const char* row; bool (*has)(const input::Device&); } kNeeds[] = { { "adaptive_triggers", [](auto& d) { return d.adaptive_triggers; } }, { "trigger_motors", [](auto& d) { return d.trigger_rumble; } }, { "light", [](auto& d) { return d.light; } }, { "motion", [](auto& d) { return d.motion; } } };
    for (auto& x : kNeeds) pc::grey(x.row, [has = x.has] { bool steam = false; for (auto& d : input::devices()) if (d.kind != input::KEYS && !d.twin) { if (!d.steam || has(d)) return std::string(); steam = true; } return std::string(steam ? "Steam Input does not pass this on to the game." : ""); });      // a controller that Steam does not stand before has what it has
}
}
}
