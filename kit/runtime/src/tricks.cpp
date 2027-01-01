// See tricks.h
#include "tricks.h"
#include "game.h"
#include "rt.h"
#include <atomic>
#include <cstdlib>
#include <filesystem>
namespace tmx::rt::tricks {
namespace fs = std::filesystem;
static const char kSaves[] = "/dev_hdd0/home/00000001/savedata";
static struct { const char *name, *variable; std::atomic<bool> on; } all[MOST] = { { "levels", "TMX_EXTRA_LEVELS" }, { "unlocked", "TMX_EXTRA_UNLOCKED" }, { "weapons", "TMX_EXTRA_WEAPONS" }, { "invincible", "TMX_EXTRA_INVINCIBLE" }, { "ammo", "TMX_EXTRA_AMMO" } };
static bool is_on(const char* variable) { const char* e = getenv(variable); return e && !strcmp(e, "1"); }
static std::atomic<bool> whole;
bool on() { return whole.load(std::memory_order_relaxed); } bool on(Which w) { return on() && all[w].on.load(std::memory_order_relaxed); }
void decide(const std::string& user) {
    if (!here) return; if (const char* r = getenv("TMX_ROUND"); r && atoi(r) > 1 && getenv("TMX_EXTRAS_NOW")) return;      // handed on by the program before (handover)
    const char* asked = getenv("TMX_EXTRAS"); FILE* f = fopen((user + "/settings.ini").c_str(), "rb"); bool yes = false, mine = false; if (f) { char l[1024]; while (fgets(l, sizeof l, f)) { char a[32]{}, b[8]{}; if (*l == '[') mine = !_strnicmp(l, "[extras]", 8); else if (mine && sscanf(l, " %31[a-z] = %7[0-9]", a, b) == 2 && !strcmp(a, "on")) yes = !strcmp(b, "1"); } fclose(f); }
    _putenv_s("TMX_EXTRAS_NOW", (asked ? !strcmp(asked, "1") : yes) ? "1" : "0");      // a word of its own, written anew by the first program of each start: a game that starts itself again gives on what was said to it
}
static bool bring(const std::string& path) {                          // the first time: what the normal game has. Under another name until it is whole, so that a full drive or a pulled plug leaves nothing half
    const fs::path from = fs::u8path(paths.user + path), to = fs::u8path(paths.user + "/extras" + path); fs::path half = to; half += "~new"; std::error_code e; if (fs::exists(to, e) || !fs::exists(from, e)) return true;
    fs::create_directories(to.parent_path(), e); fs::remove_all(half, e); e.clear(); fs::copy(from, half, fs::copy_options::recursive, e); if (!e) fs::rename(half, to, e); if (e) { const std::string why = e.message(); fs::remove_all(half, e); log("extras: %s cannot be copied (%s): that part begins anew", path.c_str(), why.c_str()); return false; } return true;
}
void start() {
    if (!here) return; for (auto& x : all) x.on = is_on(x.variable); if (!is_on("TMX_EXTRAS_NOW")) return; whole = true; bring(kSaves); for (auto& f : files()) bring(f);
    std::string s; for (auto& x : all) if (x.on) s += std::string(s.empty() ? "" : ", ") + x.name; log("extras: ON in this start (%s). A saved game of its own, no trophies or achievements", s.empty() ? "nothing chosen" : s.c_str());
}
bool set(const std::string& name, const std::string& value) {
    if (value != "0" && value != "1") return false; for (auto& x : all) if (name == x.name) { if (x.on.exchange(value == "1") != (value == "1") && on()) log("extras: %s %s", x.name, value == "1" ? "on" : "off"); return true; } return name == "on";
}
bool moved(const std::string& s) { if (!on()) return false; if (s.starts_with(kSaves) && (s.size() == sizeof kSaves - 1 || s[sizeof kSaves - 1] == '/')) return true; for (auto& f : files()) if (s == f) return true; return false; }
}
