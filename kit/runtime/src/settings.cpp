// user/settings.ini: the player's settings, read once at the start. Settings in the environment (TMX_...) win over it, so automatic runs do not depend on it. A missing file is made with the defaults and explanations.
#ifndef TMX_SETTINGS_RULE_ONLY                                        // the menus and the setup take in the table and fits() from here (launcher/src/options.cpp): one table, one rule
#include "game.h"
#include "game_file.h"
#include "rt.h"
#include "input.h"
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace tmx::rt {
struct Setting { const char *part, *name, *variable, *otherwise, *text; int kind; double low, high; };   // kind: 0 on or off, 1 a number, 2 a size, 3 one of the words in `text` behind the last colon, 4 the shape of the picture, 5 a frame rate: a whole number, display or unlimited, 6 any text
static const Setting kSettings[] = {
    { "picture", "fullscreen", "TMX_FULLSCREEN", "0", "1: the whole screen from the start. Alt+Enter or F11 switches at any time", 0, 0, 0 },
    { "picture", "window", "TMX_WINDOW_SIZE", "1280x720", "size of the window", 2, 0, 0 },
    { "picture", "aspect", "TMX_ASPECT", "16:9", "shape of the picture. 16:9: as on the console, with black bars on other screens. auto: as the window or the screen. Or 16:10, 21:9, 32:9, any other two numbers from 4:3 to 5:1", 4, 1.333, 5 },
    { "picture", "fov", "TMX_FOV", "1", "how much the camera sees, 1 as on the console, 1.2 a good deal more. 0.5 to 2", 1, 0.5, 2 },
    { "picture", "fov_weapon", "TMX_FOV_WEAPON", "1", "the same for the weapon and the hands of a game seen through the player's eyes, 1 as on the console, larger numbers draw them smaller. 0.5 to 2; auto: whatever fits the view, for games that know it", 1, 0.5, 2 },
    { "picture", "detail", "TMX_DETAIL", "original", "how much of the distant world is drawn; high: seen twice as far; less is less work for the processor: high, original, reduced, low", 3, 0, 0 },
    { "picture", "hud_size", "TMX_HUD_SIZE", "1", "the size of the signs on the screen, 1 as on the console. 0.5 to 1.5", 1, 0.5, 1.5 },
    { "picture", "crosshair_shake", "TMX_CROSSHAIR_SHAKE", "1", "0: the crosshair stays still while firing. 1: as on the console", 0, 0, 0 },
    { "picture", "crosshair_size", "TMX_CROSSHAIR_SIZE", "1", "the size of the crosshair, 1 as on the console. 0.25 to 2", 1, 0.25, 2 },
    { "picture", "hud", "TMX_HUD", "centre", "where the signs stand in a wide picture: centre, edges", 3, 0, 0 },
    { "picture", "vsync", "TMX_VSYNC", "1", "1: no torn pictures. 0: a little less delay", 0, 0, 0 },
    { "picture", "camera", "TMX_CAMERA", "free", "the camera behind a car. free: it stays above the ground and out of rocks and slopes. ground: only above the ground. console: it may sink into both, as on the console, and the picture is partly black then. One of: free, ground, console", 3, 0, 0 },
    { "picture", "resolution", "TMX_RESOLUTION", "1280x720", "size of everything that is drawn, for a picture of 16:9; a wider one gets more. display: as large as the window or the screen. One of: 1280x720, 1920x1080, 2560x1440, 3840x2160, display", 3, 0, 0 },
    { "picture", "effects", "TMX_EFFECTS", "cpu", "who computes light, smoke, glow, blur and edges. cpu: as on the console, always at 1280x704, so the 3D picture is not sharper than that. gpu: the graphics card, at the full resolution. One of: cpu, gpu", 3, 0, 0 },
    { "picture", "edges", "TMX_EDGES", "1", "only with effects = gpu. How edges are smoothed: 0 not at all, 1 as on the console, 2 better", 1, 0, 2 },
    { "picture", "motion_blur", "TMX_MOTION_BLUR", "1", "only with effects = gpu. 0: no motion blur", 0, 0, 0 },
    { "picture", "grain", "TMX_GRAIN", "1", "0: no film grain", 0, 0, 0 },
    { "picture", "camera_sway", "TMX_CAMERA_SWAY", "1", "0: the view of a game seen through the player's eyes stays still while walking and standing", 0, 0, 0 },
    { "picture", "button_layout", "TMX_BUTTON_LAYOUT", "original", "the set of buttons that was chosen last; what counts stands in [buttons]: original, modern", 3, 0, 0 },
    { "picture", "flashlight_shadows", "TMX_FLASHLIGHT_SHADOWS", "original", "for games with a flashlight that casts shadows only in some places. all: everywhere: original, all", 3, 0, 0 },
    { "picture", "zoom_view", "TMX_ZOOM_VIEW", "original", "for games seen through the player's eyes: what aiming does to the picture. modern: a little closer and gently: original, modern", 3, 0, 0 },
    { "picture", "zoom_button", "TMX_ZOOM_BUTTON", "toggle", "for games that zoom by one press and leave it by another. hold: only while the button is down: toggle, hold", 3, 0, 0 },
    { "picture", "crouch_button", "TMX_CROUCH_BUTTON", "hold", "for games that crouch as long as the button is held. pad: one press on a controller, press: one press everywhere: hold, pad, press", 3, 0, 0 },
    { "picture", "sprint_button", "TMX_SPRINT_BUTTON", "hold", "for games that sprint while a button is held. toggle: one press sprints until the player stands still, uses a weapon or presses again: hold, toggle", 3, 0, 0 },
    { "picture", "effects_style", "TMX_EFFECTS_STYLE", "original", "for a new edition of an older game that changed some effects. original: as in this edition. ps2: as on the PlayStation 2. Read at the start of the game. One of: original, ps2", 3, 0, 0 },
    { "picture", "diagonal_speed", "TMX_DIAGONAL_SPEED", "1", "for games that walk slower diagonally. 1: as fast as straight on, 0: as on the console", 0, 0, 0 },
    { "picture", "glow", "TMX_GLOW", "1", "only with effects = gpu. 0: no glow around bright things", 0, 0, 0 },
    { "picture", "draw_distance", "TMX_DRAW_DISTANCE", "100", "how far away things are drawn, and drawn finely, in percent. 100: as on the console. More work for the processor. One of: 100, 150, 200", 3, 0, 0 },
    { "picture", "distance_blur", "TMX_DISTANCE_BLUR", "1", "only with effects = gpu. 0: far things stay sharp", 0, 0, 0 },
    { "picture", "fps", "TMX_FPS", "30", "pictures a second, the speed of the game stays the same: 30 (as on the console), 60, 120, any other whole number up to 240, display, unlimited", 5, 30, 240 },
    { "picture", "sync_apart", "TMX_SYNC_APART", "1", "only with vsync = 1. 1: the call that waits for the screen is made by a thread of its own, so the next picture is not held up; needs a graphics card with two queues. 0: as in earlier versions. Read at the start of the game", 0, 0, 0 },
    { "picture", "even_frames", "TMX_EVEN_FRAMES", "0", "1: evens out the pictures at a limit (fps, above 30) that the PC reaches. Costs up to one picture of delay. Does nothing without a limit, where the PC does not reach it, or with vsync = 1 on a screen with a fixed rate or with fps = display", 0, 0, 0 },
    { "picture", "even_pace", "TMX_EVEN_PACE", "2", "above 30 pictures a second each picture is shown at its moment, so cars and camera move evenly. 2: only with vsync = 0. 1: with vsync = 1 too, if the screen has a variable rate; not tested yet. 0: never, each picture as soon as it is ready", 1, 0, 2 },
    { "picture", "scale", "TMX_SCALE", "1", "internal resolution, in parts of the resolution. Below 1 only the 3D scene is drawn smaller and brought up again, signs and menus stay sharp: for weak graphics cards. Above 1 everything is drawn larger and scaled down: finer, smoother edges. 0.25 = 25 %, 1 = 100 %, 2 = 200 %. 0.25 to 4; what is too much for the graphics card counts as the most that it can do", 1, 0.25, 4 },
    { "picture", "upscaling", "TMX_UPSCALING", "off", "the 3D scene is drawn smaller, and the program of a maker of graphics cards makes the large picture out of it and of the pictures before: less work for the graphics card, and smooth edges. The internal resolution and `edges` do not count then. fsr3 is built in; the others need the maker's files in user/upscalers, and without them fsr3 runs. One of: off, fsr3, fsr4, dlss, xess", 3, 0, 0 },
    { "picture", "upscaling_quality", "TMX_UPSCALING_QUALITY", "quality", "how much smaller the scene is drawn, with the maker's own names. native: not smaller, only smoothed. One of: native, ultra_quality_plus, ultra_quality, quality, balanced, performance, ultra_performance", 3, 0, 0 },
    { "picture", "filtering", "TMX_FILTERING", "0", "for a game that offers it: how sharp grounds and walls seen from the side stay: 0 = each texture as the game asks, or 2 to 16 for the 3D scene", 1, 0, 16 },
    { "picture", "dlss_preset", "TMX_DLSS_PRESET", "default", "only with upscaling = dlss: which of NVIDIA's models makes the picture. default: the one that NVIDIA has chosen for each quality. One of: default, j, k, l, m", 3, 0, 0 },
    { "picture", "hdr", "TMX_HDR", "0", "1: HDR, lights brighter than white, if the display has it and it is switched on in Windows. Only with effects = gpu", 0, 0, 0 },
    { "picture", "hdr_peak", "TMX_HDR_PEAK", "auto", "HDR: the brightest light of the display in nits, 250 to 10000; auto: what the display says", 6, 0, 0 },
    { "picture", "hdr_scene", "TMX_HDR_SCENE", "200", "HDR: white in the 3D scene, in nits. 80 to 500", 1, 80, 500 },
    { "picture", "hdr_menus", "TMX_HDR_MENUS", "200", "HDR: white in menus, signs and films, in nits. 80 to 500", 1, 80, 500 },
    { "picture", "hdr_black", "TMX_HDR_BLACK", "0", "HDR: the darkest steps a little brighter, for displays that swallow them. 0 to 1", 1, 0, 1 },
    { "picture", "hdr_look", "TMX_HDR_LOOK", "middle", "HDR: how far lights go beyond white. One of: faithful, middle, strong", 3, 0, 0 },
    { "picture", "colour_exposure", "TMX_COLOUR_EXPOSURE", "0", "colours of the 3D scene, only with effects = gpu, 0 is the original. Brightness in stops, -3 to 3", 1, -3, 3 },
    { "picture", "colour_contrast", "TMX_COLOUR_CONTRAST", "0", "contrast, -100 to 100", 1, -100, 100 },
    { "picture", "colour_highlights", "TMX_COLOUR_HIGHLIGHTS", "0", "bright parts, -100 to 100", 1, -100, 100 },
    { "picture", "colour_shadows", "TMX_COLOUR_SHADOWS", "0", "dark parts, -100 to 100", 1, -100, 100 },
    { "picture", "colour_saturation", "TMX_COLOUR_SATURATION", "0", "strength of the colours, -100 to 100", 1, -100, 100 },
    { "picture", "colour_temperature", "TMX_COLOUR_TEMPERATURE", "0", "colder to warmer, -100 to 100", 1, -100, 100 },
    { "picture", "colour_gamma", "TMX_COLOUR_GAMMA", "0", "middle tones, -100 to 100", 1, -100, 100 },
    { "picture", "colour_black", "TMX_COLOUR_BLACK", "0", "black level, -100 to 100", 1, -100, 100 },
    { "picture", "overlay", "TMX_OVERLAY", "off", "numbers in a corner, F2 changes them: off, counter, basic, advanced", 3, 0, 0 },
    { "sound", "on", "TMX_SOUND", "1", "0: silent", 0, 0, 0 },
    { "sound", "loops", "TMX_SOUND_LOOPS", "1", "1: the busiest parts of the sound engine run as code of this port, faster. 0: as translated from the game; big fights then have short gaps in the sound. If the game should ever stop inside the sound, try 0", 0, 0, 0 },
    { "sound", "reserve", "TMX_SOUND_RING", "8", "how many blocks the sound engine works ahead. 16 helps when a busy or slow PC has gaps in the sound, but everything is heard 0.04 s later: 8, 16", 3, 0, 0 },
    { "sound", "device", "TMX_SOUND_DEVICE", "auto", "where the sound is played. auto: the output that Windows uses; the game's own menu writes the number of another one here", 6, 0, 0 },
    { "sound", "speakers", "TMX_SPEAKERS", "auto", "for how many speakers a game mixes that can do surround sound itself; read at the start of the game. auto: as many as the output has, or two where a game leaves surround to the player. With fewer speakers than chosen the others are folded in: auto, stereo, 5.1, 7.1", 3, 0, 0 },
    { "sound", "night_mode", "TMX_NIGHT_MODE", "0", "1: quiet and loud come closer together, for playing at a low volume", 0, 0, 0 },
    { "game", "pause_background", "TMX_PAUSE_BACKGROUND", "1", "1: the game pauses when another window comes to the front. 0: it plays on", 0, 0, 0 },
    { "game", "notify_updates", "TMX_NOTIFY_UPDATES", "1", "1: the game asks the page of the port once at each start whether there is a newer version, and says so in the main menu. Nothing about you is sent, nothing is loaded. 0: only when you choose Check for updates", 0, 0, 0 },
    { "game", "skip_films", "TMX_SKIP_FILMS", "0", "for a game that offers it: 1: a button ends every film, also one that was never seen", 1, 0, 1 },
    { "game", "skip_intro", "TMX_SKIP_INTRO", "0", "1: no logos at the start, straight to the main menu; the warning about health and the legal notices are only seen for a moment. 0: as on the console; a button skips each of them", 0, 0, 0 },
    { "game", "mouse_aim_assist", "TMX_MOUSE_AIM_ASSIST", "0", "0: the game's aim assist rests while the mouse aims; a controller keeps it. 1: also with the mouse", 0, 0, 0 },
    { "game", "stick_speed", "TMX_STICK_SPEED", "0", "how fast the right stick turns the view: 1 to 10, the game's own scale, up to 20 beyond it; 0: the value of the game's own page", 1, 0, 20 },
    { "game", "haptics", "TMX_GAME_HAPTICS", "1", "for a game without vibration of its own: 1: shots, hits, explosions and steps in the hands, made of the game's own effects (it sets haptics under [controls] to full); 0: a controller that lies still", 0, 0, 0 },
    { "game", "haptics_strength", "TMX_GAME_HAPTICS_STRENGTH", "100", "how strong, in percent: 25 to 150", 1, 25, 150 },
    { "extras", "on", "TMX_EXTRAS", "0", "1: from the next start on the extras below count. The game then has a saved game of its own (the folder extras) and gives no achievements", 0, 0, 0 },
    { "extras", "levels", "TMX_EXTRA_LEVELS", "0", "1: every level can be chosen", 0, 0, 0 },
    { "extras", "unlocked", "TMX_EXTRA_UNLOCKED", "0", "1: what the game gives as a reward is there", 0, 0, 0 },
    { "extras", "weapons", "TMX_EXTRA_WEAPONS", "0", "1: all weapons", 0, 0, 0 },
    { "extras", "invincible", "TMX_EXTRA_INVINCIBLE", "0", "1: the player loses no health", 0, 0, 0 },
    { "extras", "ammo", "TMX_EXTRA_AMMO", "0", "1: ammunition never runs out", 0, 0, 0 },
    { "game", "photo_invert", "TMX_PHOTO_INVERT", "0", "1: up and down with the mouse are the other way round in the photo mode", 0, 0, 0 },
    { "game", "mouse_dpi", "TMX_MOUSE_DPI", "800", "the DPI that the mouse is set to: only for the centimetres of a full turn that the menu shows, 100 to 32000", 1, 100, 32000 },
    { "game", "language", "TMX_LANGUAGE", "auto", "texts and voices. auto = as Windows, if the game has that language, else English; which of these it has, its menu says: auto, english, french, spanish, german, italian, dutch, portuguese", 3, 0, 0 },
};
static std::string lower(std::string s) { for (char& x : s) if (x >= 'A' && x <= 'Z') x += 32; return s; }
static std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == s.npos ? "" : s.substr(a, b - a + 1); }
#ifndef TMX_SETTINGS_RULE_ONLY
static bool fits(const Setting& s, const std::string& v);
static std::string defaults() {
    std::string o = "; " + game_file().title + ": the settings of this PC version, read when the game starts. Everything behind ; is explanation.\n; Without this file the game makes a new one with the settings it came with.\n", part;
    for (auto& s : kSettings) { if (part != s.part) o += "\n[" + (part = s.part) + "]\n"; const char* own = game.standard ? game.standard(s.part, s.name) : nullptr; std::string l = std::string(s.name) + " = " + (own && fits(s, own) ? own : s.otherwise); l.resize(std::max<size_t>(l.size() + 1, 28), ' '); o += l + "; " + s.text + "\n"; }
    // the input layer's options: [controls] by their own names, [keys] and [buttons] for the lists of keys and of controller buttons
    static const char* const kParts[3][3] = { { "controls", "", "" }, { "keys", "key.", "; Action = keys, separated by commas, at most four; none: no key. The names of keys are those on the keyboard: W, 5, F3, Space, Left Shift, Up arrow, Numpad 5, Comma, Left mouse button, Wheel up ...\n; The actions mean the same in all three control layouts of the game (its menu: Options, Controls). The first 24 are the single buttons of the controller.\n" }, { "buttons", "pad.", "; Button or action = buttons of the controller, by their place: Pad bottom, right, left, top, L1, R1, L2, R2, select, start, d-pad up ..., touchpad, share, paddle left 1 ...\n" } };
    std::vector<input::Option> all = input::options(); for (auto& p : kParts) { o += "\n[" + std::string(p[0]) + "]\n" + p[2]; for (auto& x : all) {
        bool key = x.name.starts_with("key."), pad = x.name.starts_with("pad."); if (*p[1] ? !x.name.starts_with(p[1]) : key || pad) continue; const char* own = game.standard ? game.standard(p[0], x.name.c_str() + strlen(p[1])) : nullptr; std::string l = x.name.substr(strlen(p[1])) + " = " + (own ? own : x.standard), t = x.title; if (!x.help.empty()) t += ". " + x.help; if (!x.choices.empty()) { t += " ("; for (size_t i = 0; i < x.choices.size(); i++) t += (i ? ", " : "") + x.choices[i]; t += ")"; } else if (x.from != x.to) t += " (" + std::to_string(x.from) + " to " + std::to_string(x.to) + ")";
        l.resize(std::max<size_t>(l.size() + 1, 40), ' '); o += l + "; " + t + "\n"; } } return o;
}
// Only what the game wants otherwise than the kit for a new player: that has to count at the very first start too, when the file was just made
static std::string owns() {
    std::string o; if (!game.standard) return o; for (auto& s : kSettings) if (const char* own = game.standard(s.part, s.name); own && fits(s, own)) o += "[" + std::string(s.part) + "]\n" + s.name + " = " + own + "\n";
    for (auto& x : input::options()) { const size_t k = x.name.starts_with("key.") || x.name.starts_with("pad.") ? 4 : 0; const char* part = !k ? "controls" : x.name[0] == 'k' ? "keys" : "buttons"; if (const char* own = game.standard(part, x.name.c_str() + k)) o += "[" + std::string(part) + "]\n" + x.name.substr(k) + " = " + own + "\n"; } return o;
}
#endif
static bool fits(const Setting& s, const std::string& v) {
    if (!strcmp(s.name, "draw_distance") && (v == "maximum" || v == "300")) return true;       // from an older file: distance.cpp takes both as 200
    if (!strcmp(s.name, "fov_weapon") && v == "auto") return true;
    if (s.kind == 6) return !v.empty() && v.size() < 200;
    if (s.kind == 0) return v == "0" || v == "1"; if (s.kind == 1) { char* e; double x = strtod(v.c_str(), &e); return !v.empty() && !*e && x >= s.low && x <= s.high; } if (s.kind == 2) { unsigned a, b; int n = 0; return sscanf(v.c_str(), "%ux%u%n", &a, &b, &n) == 2 && n == (int)v.size() && a >= 320 && b >= 180 && a <= 16384 && b <= 16384; }
    if (s.kind == 5 && (v == "display" || v == "unlimited")) return true; if (s.kind == 5) { int n = 0, x = 0; return sscanf(v.c_str(), "%d%n", &x, &n) == 1 && n == (int)v.size() && x >= s.low && x <= s.high; }
    if (s.kind == 4) { double a, b; int n = 0; return v == "auto" || (sscanf(v.c_str(), "%lf:%lf%n", &a, &b, &n) == 2 && n == (int)v.size() && b > 0 && a / b >= s.low && a / b <= s.high); }
    std::string t = s.text; t = t.substr(t.rfind(':') + 1) + ","; return t.find(" " + v + ",") != t.npos;
}
#ifndef TMX_SETTINGS_RULE_ONLY
// Takes over what `text` says. Everything it cannot use is told with its line, and the default stays. When a name stands there several times: here the first one that can be used counts (the variable is there then), in the parts of the input layer the last one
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
std::string settings_told() { std::string o; for (auto& s : kSettings) { const char* own = game.standard ? game.standard(s.part, s.name) : nullptr; o += "o " + std::string(s.variable) + "=" + (own && fits(s, own) ? own : s.otherwise) + "\n"; } return o; }      // measure.cpp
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
    // The first version had no "triggers", but a build of 22 December could write it into such a file. The new names stand in today's defaults and would win: so they get its answer here (as input_options.cpp does it)
    if (auto n = [&](const char* w) { for (size_t i = all.size(); i--;) if (all[i].part == "controls" && all[i].name == w) return (int)i; return -1; }; n("triggers") >= 0 && n("adaptive_triggers") < 0 && n("trigger_motors") < 0)
        if (const std::string v = lower(all[(size_t)n("triggers")].value); v == "off" || v == "resistance" || v == "vibration") { std::erase_if(all, [](auto& x) { return x.part == "controls" && x.name == "triggers"; }); all.push_back({ "controls", "adaptive_triggers", v == "off" ? "off" : "medium", false }); all.push_back({ "controls", "trigger_motors", v == "vibration" ? "on" : "off", false }); }
    if (!first) return ""; std::string text = defaults(); auto rest = [&](const std::string& p) { for (auto& x : all) if (!x.used && x.part == p) { out += x.name + " = " + x.value + "\n"; x.used = true; } }; part = "";
    for (size_t a = 0; a < text.size();) {                                // today's file line by line, with the old values in it. What it does not know stays at the end of its part, for whoever does
        size_t b = std::min(text.find('\n', a), text.size()); std::string l = text.substr(a, b - a), bare = trim(l.substr(0, l.find(';'))); a = b + 1; if (l.empty() || bare.starts_with("[")) { rest(part); if (bare.starts_with("[")) part = lower(trim(bare.substr(1, bare.find(']') - 1))); out += l + "\n"; continue; }
        size_t e = bare.find('='), c = l.find(';'); if (e != bare.npos) { std::string n = lower(trim(bare.substr(0, e))); const Entry* last = nullptr; for (auto& x : all) if (x.part == part && x.name == n) { x.used = true; last = &x; } if (last) { std::string s = n + " = " + last->value; if (c != l.npos) { s.resize(std::max(s.size() + 1, c), ' '); s += l.substr(c); } l = s; } } out += l + "\n"; }
    rest(part); std::string again; for (auto& x : all) if (!x.used) { if (again != x.part) out += "\n[" + (again = x.part) + "]\n"; out += x.name + " = " + x.value + "\n"; x.used = true; } return out;
}
void settings_load() {
    std::string name = paths.user + "/settings.ini"; for (size_t i = name.find_first_of("/\\"); i != name.npos; i = name.find_first_of("/\\", i + 1)) if (i) CreateDirectoryA(name.substr(0, i).c_str(), nullptr);
    if (GetFileAttributesA(name.c_str()) == INVALID_FILE_ATTRIBUTES) { std::string d = defaults(); FILE* f = fopen(name.c_str(), "wb"); if (!f || fwrite(d.data(), 1, d.size(), f) != d.size()) log("%s cannot be written, the settings are the defaults", name.c_str()); if (f) fclose(f); settings_apply(owns(), true); return; }
    FILE* f = fopen(name.c_str(), "rb"); if (!f) { log("%s cannot be read, the settings are the defaults", name.c_str()); return; } std::string t; char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); void settings_wrong(const std::string&);
    if (std::string s = settings_renewed(t); !s.empty()) {
        std::string aside; for (int i = 1; i < 100; i++) { aside = paths.user + "/settings.old" + (i > 1 ? std::to_string(i) : "") + ".ini"; if (GetFileAttributesA(aside.c_str()) == INVALID_FILE_ATTRIBUTES) break; } t = s; bool ok = MoveFileA(name.c_str(), aside.c_str());
        if (ok) { FILE* n = fopen(name.c_str(), "wb"); ok = n && fwrite(s.data(), 1, s.size(), n) == s.size(); if (n) ok &= !fclose(n); } std::string where = aside.substr(aside.rfind('/') + 1); if (ok) { log("settings.ini was one of the first version. Its keys mean something else now and start anew, the rest is taken over. The old file is %s", where.c_str()); settings_wrong("it was from an older version: the keys start anew, the rest is kept. The old file is " + where); } else log("settings.ini is one of the first version and cannot be renewed on the disk (Windows error %lu)", GetLastError());
    }
    if (game.settings_before) if (std::string s = game.settings_before(t); !s.empty()) { t = s; const std::string beside = name + ".new"; FILE* n = fopen(beside.c_str(), "wb"); bool ok = n && fwrite(s.data(), 1, s.size(), n) == s.size(); if (n) ok &= !fclose(n); if (!ok || !MoveFileExA(beside.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING)) log("settings.ini could not be written again, what was put right counts for this start"); }
    // A game whose console had no vibration got haptics later. Whoever had turned "vibration" down to nothing wants a controller that lies still
    { std::string part; bool none = false, has = false; for (size_t a = 0; a < t.size();) { const size_t e = std::min(t.find('\n', a), t.size()); std::string l = trim(t.substr(a, e - a)); a = e + 1; l = trim(l.substr(0, l.find(';'))); if (l.starts_with("[")) { part = lower(trim(l.substr(1, l.find(']') - 1))); continue; } const size_t q = l.find('='); if (q == l.npos) continue; const std::string n = lower(trim(l.substr(0, q))); if (part == "controls" && n == "vibration") none = trim(l.substr(q + 1)) == "0"; has |= part == "game" && n == "haptics"; } if (none && !has) t += "\n[game]\nhaptics = 0\n"; }
    for (auto& w : settings_apply(t, true)) { log("settings.ini, %s", w.c_str()); settings_wrong(w); }
}
#endif
}
