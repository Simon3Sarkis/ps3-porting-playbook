// user/settings.ini: the player's settings, read once at the start. Settings in the environment (TMX_...) win over it, so automatic runs do not depend on it. A missing file is made with the defaults and explanations.
#include "game_file.h"
#include "rt.h"
#include "input.h"
#include <algorithm>

namespace tmx::rt {
struct Setting { const char *part, *name, *variable, *otherwise, *text; int kind; double low, high; };   // kind: 0 on or off, 1 a number, 2 a size, 3 one of the words in `text` behind the last colon, 4 the shape of the picture, 5 a frame rate: a whole number, display or unlimited
static const Setting kSettings[] = {
    { "picture", "fullscreen", "TMX_FULLSCREEN", "0", "1: the whole screen from the start. Alt+Enter or F11 switches at any time", 0, 0, 0 },
    { "picture", "window", "TMX_WINDOW_SIZE", "1280x720", "size of the window at the start", 2, 0, 0 },
    { "picture", "aspect", "TMX_ASPECT", "16:9", "shape of the picture. 16:9: as on the console, with black bars on other screens. auto: as the window or the screen. Or 16:10, 21:9, 32:9, any other two numbers from 4:3 to 5:1", 4, 1.333, 5 },
    { "picture", "fov", "TMX_FOV", "1", "how much the camera sees, 1 as on the console, 1.2 a good deal more. 0.5 to 2", 1, 0.5, 2 },
    { "picture", "hud", "TMX_HUD", "centre", "where the signs stand in a wide picture: centre, edges", 3, 0, 0 },
    { "picture", "vsync", "TMX_VSYNC", "1", "1: no torn pictures. 0: a little less delay", 0, 0, 0 },
    { "picture", "camera", "TMX_CAMERA", "free", "the camera behind a car. free: it stays above the ground and out of rocks and slopes. ground: only above the ground. console: it may sink into both, as on the console, and the picture is partly black then. One of: free, ground, console", 3, 0, 0 },
    { "picture", "resolution", "TMX_RESOLUTION", "1280x720", "size of everything that is drawn, for a picture of 16:9; a wider one gets more. display: as large as the window or the screen. One of: 1280x720, 1920x1080, 2560x1440, 3840x2160, display", 3, 0, 0 },
    { "picture", "effects", "TMX_EFFECTS", "cpu", "who computes light, smoke, glow, blur and edges. cpu: as on the console, always at 1280x704, so the 3D picture is not sharper than that. gpu: the graphics card, at the full resolution. One of: cpu, gpu", 3, 0, 0 },
    { "picture", "edges", "TMX_EDGES", "1", "only with effects = gpu. How edges are smoothed: 0 not at all, 1 as on the console, 2 better", 1, 0, 2 },
    { "picture", "motion_blur", "TMX_MOTION_BLUR", "1", "only with effects = gpu. 0: no motion blur", 0, 0, 0 },
    { "picture", "glow", "TMX_GLOW", "1", "only with effects = gpu. 0: no glow around bright things", 0, 0, 0 },
    { "picture", "distance_blur", "TMX_DISTANCE_BLUR", "1", "only with effects = gpu. 0: far things stay sharp", 0, 0, 0 },
    { "picture", "fps", "TMX_FPS", "30", "pictures a second, the speed of the game stays the same: 30 (as on the console), 60, 120, any other whole number up to 240, display, unlimited", 5, 30, 240 },
    { "picture", "scale", "TMX_SCALE", "1", "2: everything is drawn at twice the resolution and averaged, for smoother edges. 1 to 4", 1, 1, 4 },
    { "picture", "overlay", "TMX_OVERLAY", "off", "numbers in a corner, F2 changes them: off, basic, advanced", 3, 0, 0 },
    { "sound", "on", "TMX_SOUND", "1", "0: silent", 0, 0, 0 },
    { "game", "language", "TMX_LANGUAGE", "auto", "texts and voices. auto = as Windows, if the game has that language, else English: auto, english, french, spanish", 3, 0, 0 },
};
static std::string lower(std::string s) { for (char& x : s) if (x >= 'A' && x <= 'Z') x += 32; return s; }
static std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == s.npos ? "" : s.substr(a, b - a + 1); }
static std::string defaults() {
    std::string o = "; " + game_file().title + ": the settings of this PC version, read when the game starts. Everything behind ; is explanation.\n; Without this file the game makes a new one with the settings it came with.\n", part;
    for (auto& s : kSettings) { if (part != s.part) o += "\n[" + (part = s.part) + "]\n"; std::string l = std::string(s.name) + " = " + s.otherwise; l.resize(std::max<size_t>(l.size() + 1, 28), ' '); o += l + "; " + s.text + "\n"; }
    // the input layer's options: [controls] by their own names, [keys] and [buttons] for the lists of keys and of controller buttons
    static const char* const kParts[3][3] = { { "controls", "", "" }, { "keys", "key.", "; Action = keys, separated by commas, at most four; none: no key. The names of keys are those on the keyboard: W, 5, F3, Space, Left Shift, Up arrow, Numpad 5, Comma, Left mouse button, Wheel up ...\n; The actions mean the same in all three control layouts of the game (its menu: Options, Controls). The first 24 are the single buttons of the controller.\n" }, { "buttons", "pad.", "; Button or action = buttons of the controller, by their place: Pad bottom, right, left, top, L1, R1, L2, R2, select, start, d-pad up ..., touchpad, share, paddle left 1 ...\n" } };
    std::vector<input::Option> all = input::options(); for (auto& p : kParts) { o += "\n[" + std::string(p[0]) + "]\n" + p[2]; for (auto& x : all) {
        bool key = x.name.starts_with("key."), pad = x.name.starts_with("pad."); if (*p[1] ? !x.name.starts_with(p[1]) : key || pad) continue; std::string l = x.name.substr(strlen(p[1])) + " = " + x.standard, t = x.title; if (!x.help.empty()) t += ". " + x.help; if (!x.choices.empty()) { t += " ("; for (size_t i = 0; i < x.choices.size(); i++) t += (i ? ", " : "") + x.choices[i]; t += ")"; } else if (x.from != x.to) t += " (" + std::to_string(x.from) + " to " + std::to_string(x.to) + ")";
        l.resize(std::max<size_t>(l.size() + 1, 40), ' '); o += l + "; " + t + "\n"; } } return o;
}
static bool fits(const Setting& s, const std::string& v) {
    if (s.kind == 0) return v == "0" || v == "1"; if (s.kind == 1) { char* e; double x = strtod(v.c_str(), &e); return !v.empty() && !*e && x >= s.low && x <= s.high; } if (s.kind == 2) { unsigned a, b; int n = 0; return sscanf(v.c_str(), "%ux%u%n", &a, &b, &n) == 2 && n == (int)v.size() && a >= 320 && b >= 180 && a <= 16384 && b <= 16384; }
    if (s.kind == 5 && (v == "display" || v == "unlimited")) return true; if (s.kind == 5) { int n = 0, x = 0; return sscanf(v.c_str(), "%d%n", &x, &n) == 1 && n == (int)v.size() && x >= s.low && x <= s.high; }
    if (s.kind == 4) { double a, b; int n = 0; return v == "auto" || (sscanf(v.c_str(), "%lf:%lf%n", &a, &b, &n) == 2 && n == (int)v.size() && b > 0 && a / b >= s.low && a / b <= s.high); }
    std::string t = s.text; t = t.substr(t.rfind(':') + 1) + ","; return t.find(" " + v + ",") != t.npos;
}
// Takes over what `text` says. Everything it cannot use is told with its line, and the default stays
std::vector<std::string> settings_apply(const std::string& text, bool to_environment) {
    std::vector<std::string> wrong; std::string part; int line = 0;
    for (size_t a = 0; a < text.size();) {
        size_t b = std::min(text.find('\n', a), text.size()); std::string l = text.substr(a, b - a); a = b + 1; line++; if (line == 1 && l.starts_with("\xEF\xBB\xBF")) l = l.substr(3); l = trim(l.substr(0, l.find(';'))); if (l.empty()) continue; auto bad = [&](const std::string& why) { wrong.push_back("line " + std::to_string(line) + ": " + why); };
        if (l[0] == '[') { part = lower(trim(l.substr(1, l.find(']') - 1))); if (part != "keys" && std::none_of(std::begin(kSettings), std::end(kSettings), [&](auto& s) { return part == s.part; }) && part != "buttons" && part != "controls") bad("there is no part [" + part + "]"); continue; }
        size_t e = l.find('='); if (e == l.npos) { bad("\"" + l + "\" has no ="); continue; } std::string n = lower(trim(l.substr(0, e))), v = lower(trim(l.substr(e + 1)));
        if (part == "keys" || part == "buttons" || part == "controls") { if (!input::set((part == "keys" ? "key." : part == "buttons" ? "pad." : "") + n, v)) bad(n + " cannot be \"" + v + "\""); continue; }
        auto s = std::find_if(std::begin(kSettings), std::end(kSettings), [&](auto& x) { return part == x.part && n == x.name; }); if (s == std::end(kSettings)) { bad("there is no setting \"" + n + "\" in [" + part + "]"); continue; } if (!fits(*s, v)) { bad(n + " cannot be \"" + v + "\""); continue; }
        if (to_environment && !getenv(s->variable)) _putenv_s(s->variable, v.c_str());
    } return wrong;
}
std::string settings_defaults() { return defaults(); }
// The first version of this file had a part [mouse], and under [keys] a line for each button of the console's controller with the keys that pressed it. Those names still exist, for single buttons beside the actions, so
// read as today's file it would put two jobs on one key. Its keys are therefore left behind, and everything else is taken over into a new file. "" = it is not one of those
std::string settings_renewed(const std::string& old) {
    struct Entry { std::string part, name, value; bool used; }; std::vector<Entry> all; std::string part, out; bool first = false;
    for (size_t a = 0; a < old.size();) {
        size_t b = std::min(old.find('\n', a), old.size()); std::string l = old.substr(a, b - a); if (!a && l.starts_with("\xEF\xBB\xBF")) l = l.substr(3); a = b + 1; l = trim(l.substr(0, l.find(';'))); if (l.empty()) continue; if (l[0] == '[') { part = lower(trim(l.substr(1, l.find(']') - 1))); first |= part == "mouse"; continue; }
        size_t e = l.find('='); if (e == l.npos) continue; Entry x{ part, lower(trim(l.substr(0, e))), trim(l.substr(e + 1)), false }; if (x.value.empty()) continue;
        if (part == "mouse") { char n[16]; if (x.name == "steering" && lower(x.value) == "steer") all.push_back({ "controls", "mouse_car", "steer", false }); double pace = atof(x.value.c_str()); if (x.name == "pace" && pace > 0 && pace != 1) { snprintf(n, sizeof n, "%d", (int)std::clamp(pace * 100 + 0.5, 10.0, 500.0)); all.push_back({ "controls", "mouse_speed", n, false }); } continue; }
        bool button = false; for (int t = 0; t < input::INPUTS; t++) button |= x.name == input::target_name((input::Target)t); if (part != "keys" || !button) all.push_back(x); }
    if (!first) return ""; std::string text = defaults(); auto rest = [&](const std::string& p) { for (auto& x : all) if (!x.used && x.part == p) { out += x.name + " = " + x.value + "\n"; x.used = true; } }; part = "";
    for (size_t a = 0; a < text.size();) {                                // today's file line by line, with the old values in it. What it does not know stays at the end of its part, for whoever does
        size_t b = std::min(text.find('\n', a), text.size()); std::string l = text.substr(a, b - a), bare = trim(l.substr(0, l.find(';'))); a = b + 1; if (l.empty() || bare.starts_with("[")) { rest(part); if (bare.starts_with("[")) part = lower(trim(bare.substr(1, bare.find(']') - 1))); out += l + "\n"; continue; }
        size_t e = bare.find('='), c = l.find(';'); if (e != bare.npos) { std::string n = lower(trim(bare.substr(0, e))); const Entry* last = nullptr; for (auto& x : all) if (x.part == part && x.name == n) { x.used = true; last = &x; } if (last) { std::string s = n + " = " + last->value; if (c != l.npos) { s.resize(std::max(s.size() + 1, c), ' '); s += l.substr(c); } l = s; } } out += l + "\n"; }
    rest(part); std::string again; for (auto& x : all) if (!x.used) { if (again != x.part) out += "\n[" + (again = x.part) + "]\n"; out += x.name + " = " + x.value + "\n"; x.used = true; } return out;
}
void settings_load() {
    std::string name = paths.user + "/settings.ini"; for (size_t i = name.find_first_of("/\\"); i != name.npos; i = name.find_first_of("/\\", i + 1)) if (i) CreateDirectoryA(name.substr(0, i).c_str(), nullptr);
    if (GetFileAttributesA(name.c_str()) == INVALID_FILE_ATTRIBUTES) { std::string d = defaults(); FILE* f = fopen(name.c_str(), "wb"); if (!f || fwrite(d.data(), 1, d.size(), f) != d.size()) log("%s cannot be written, the settings are the defaults", name.c_str()); if (f) fclose(f); return; }
    FILE* f = fopen(name.c_str(), "rb"); if (!f) { log("%s cannot be read, the settings are the defaults", name.c_str()); return; } std::string t; char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); void settings_wrong(const std::string&);
    if (std::string s = settings_renewed(t); !s.empty()) {
        std::string aside; for (int i = 1; i < 100; i++) { aside = paths.user + "/settings.old" + (i > 1 ? std::to_string(i) : "") + ".ini"; if (GetFileAttributesA(aside.c_str()) == INVALID_FILE_ATTRIBUTES) break; } t = s; bool ok = MoveFileA(name.c_str(), aside.c_str());
        if (ok) { FILE* n = fopen(name.c_str(), "wb"); ok = n && fwrite(s.data(), 1, s.size(), n) == s.size(); if (n) ok &= !fclose(n); } std::string where = aside.substr(aside.rfind('/') + 1); if (ok) { log("settings.ini was one of the first version. Its keys mean something else now and start anew, the rest is taken over. The old file is %s", where.c_str()); settings_wrong("it was from an older version: the keys start anew, the rest is kept. The old file is " + where); } else log("settings.ini is one of the first version and cannot be renewed on the disk (Windows error %lu)", GetLastError());
    }
    for (auto& w : settings_apply(t, true)) { log("settings.ini, %s", w.c_str()); settings_wrong(w); }
}
}
