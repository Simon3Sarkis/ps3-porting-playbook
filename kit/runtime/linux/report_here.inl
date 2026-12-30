// "Save a report" on the Steam Deck: whose it is (to take it out), what machine it is, and where its files lie. Included by launcher/src/report.cpp
}
#include <pwd.h>
#include <unistd.h>
#include <fstream>
namespace tmx::ui {
// The Deck's own account is called "deck", its name in the network "steamdeck", its owner "Steam Deck User". These say nothing about anybody, and taken out they would tear holes into every line that speaks of the machine
static bool of_everybody(const string& s) { string l; for (char c : s) l += small_(c); for (auto w : { "deck", "steam", "steamdeck", "steamos", "user", "root" }) if (l == w) return true; return false; }
void know_somebody(Cleaner& c, const string& name) {                   // a name of one or more words: the whole, unless it has only such words
    string part; std::vector<string> own; bool all = true; for (char k : name + " ") if (letter(k)) part += k; else if (!part.empty()) { if (of_everybody(part)) all = false; else own.push_back(part); part.clear(); } if (all) c.word(name); else for (auto& w : own) c.word(w);
}
void know_this_pc(Cleaner& c) {
    for (const char* n : { "USER", "LOGNAME", "HOSTNAME" }) if (const char* s = getenv(n); s && *s) know_somebody(c, s); char b[256]{}; if (!gethostname(b, sizeof b - 1) && *b) know_somebody(c, b);
    if (const passwd* p = getpwuid(getuid())) { if (p->pw_name) know_somebody(c, p->pw_name); if (p->pw_gecos) { string g = p->pw_gecos; if (string s = g.substr(0, g.find(',')); !s.empty()) know_somebody(c, s); } }
    if (const char* h = getenv("HOME"); h && *h) { string s = h; know_somebody(c, s.substr(s.find_last_of('/') + 1)); }
}
static string about(const std::vector<std::pair<string, string>>& more) {
    string t = game_file().title + ", Steam Deck version: a report\nMade on the player's own machine and looked at before it is passed on. Names, folders and numbers of devices were taken out.\n\n"; auto line = [&](const string& a, const string& b) { if (!b.empty()) t += a + ": " + b + "\n"; }; for (auto& [a, b] : more) line(a, b);
    auto first = [](const fs::path& file, const char* from) { std::ifstream f(file); for (string l; std::getline(f, l);) if (l.starts_with(from)) { size_t k = *from ? l.find_first_of(":=") : string::npos; string v = k == string::npos ? l : l.substr(k + 1); std::erase(v, '"'); while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1); return v; } return string(); };
    line("machine", first("/sys/devices/virtual/dmi/id/product_name", "")); if (string p = first("/proc/cpuinfo", "model name"); !p.empty()) line("processor", p + ", " + std::to_string(std::thread::hardware_concurrency()) + " threads"); auto gb = [&](const char* k) { return atof(first("/proc/meminfo", k).c_str()) / (1 << 20); }; if (gb("MemTotal") > 0) line("memory", std::format("{:.1f} GB, {:.1f} GB of it free", gb("MemTotal"), gb("MemAvailable")));
    line("system", first("/etc/os-release", "PRETTY_NAME") + " " + first("/etc/os-release", "VERSION_ID") + [&] { const string b = first("/etc/os-release", "BUILD_ID"); return b.empty() ? b : ", build " + b; }() + ", kernel " + first("/proc/sys/kernel/osrelease", "")); line("shown by", getenv("GAMESCOPE_WAYLAND_DISPLAY") ? "Gaming Mode" : getenv("XDG_CURRENT_DESKTOP") ? "the desktop" : "");
    string s; std::error_code e; for (auto& d : fs::directory_iterator("/sys/class/drm", e)) if (first(d.path() / "status", "") == "connected") { const string n = d.path().filename().string(); s += (s.empty() ? "" : "; ") + n.substr(n.find('-') + 1) + " " + first(d.path() / "modes", ""); } line("displays", s); return t;      // only the socket and the size: a screen's own name may be somebody's
}
struct FileHere { string from, file, what; };
static std::vector<FileHere> files_here(const fs::path& data) {        // everything of the player lies in one folder, the log too (start.sh gives both)
    const char* u = getenv("TMX_USER"); const fs::path user = u && *u ? fs::path(u) : data / "player"; const char* l = getenv("TMX_LOG"); const fs::path log = l && *l ? fs::path(l) : user / "log.txt"; fs::path before = log; before.replace_extension(".before.txt");
    return { { log.string(), "log.txt", "Log of the game" }, { before.string(), "log_before.txt", "Log of the time before" }, { (user / "output.txt").string(), "output.txt", "What the start of the game said" }, { (user / "slow_places.txt").string(), "slow_places.txt", "The slowest places, noted by the game while it is played" }, { (user / "settings.ini").string(), "settings.ini", "Your settings" } };
}
