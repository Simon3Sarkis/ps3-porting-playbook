#include "game_file.h"
#include "options.h"
#include <filesystem>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <windows.h>
#include <rex/ui/virtual_key.h>
namespace tmx::ui {
bool show_unready = false;
// THE TABLE. To switch an option on: teach the game to read [part] name with these values (kSettings in the game's settings.cpp), then turn `no` into `yes`.
// Until then players do not see it, and it is never written into the file, because the game reports entries it does not know.
// The wording is that of the launcher of our other ports, so that the same row says the same thing everywhere.
// TMX_INPUT_LAYER=1 (launcher/build.py --input-layer): the game is built with the input layer (input.cpp), which reads [controls] and [keys] with other names than the first version's [mouse] and [keys].
#ifndef TMX_INPUT_LAYER
#define TMX_INPUT_LAYER 0
#endif
// TMX_OVERLAY=1 (--overlay): the runtime has the performance overlay and the menu (launcher/overlay).
#ifndef TMX_OVERLAY
#define TMX_OVERLAY 0
#endif
static constexpr bool yes = true, no = false, live = true, start = false, layer = TMX_INPUT_LAYER, over = TMX_OVERLAY; static const char *const kLight = "DualSense and DualShock 4 light bar.", *const kDrift = "Ignores small stick movements: for worn sticks that drift.";
#if TMX_INPUT_LAYER
static char here(char c) { static const char* const rows[3] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" }; static const UINT first[3] = { 0x10, 0x1E, 0x2C }; for (int r = 0; r < 3; r++) if (const char* p = strchr(rows[r], c)) { UINT v = MapVirtualKeyW(first[r] + (UINT)(p - rows[r]), MAPVK_VSC_TO_VK); return v >= 'A' && v <= 'Z' ? (char)v : c; } return c; }
#endif
std::vector<Option>& options() {
    static std::vector<Option> t = [] {
        auto percent = [](int from, int to, int step, int own, const char* tip) { std::vector<Value> v; for (int i = from; i <= to; i += step) v.push_back({ i == 0 ? "Off" : std::to_string(i) + "%" + (i == own ? " (original)" : ""), std::to_string(i), tip }); return v; };
        std::vector<Option> o = {
    // ---- Display
    { "monitor", "Display", "Display", "The monitor the game is shown on.", "picture", "monitor", "0", no, start, { { "Main display", "0", "The one Windows calls the main display." } } },
    { "screen_mode", "Display", "Screen mode", "A window on the desktop, or the whole screen. Alt+Enter or F11 switches in the game.", "picture", "fullscreen", "0", yes, start, { { "Windowed", "0", "A window on the desktop. Alt+Enter or F11 switches at any time." }, { "Borderless fullscreen", "1", "Covers the screen without changing the display mode. Quick to switch." } } },
    { "window_size", "Display", "Window size", "How big the window is when the game starts.", "picture", "window", "1280x720", yes, start, { { "1280 x 720", "1280x720", "" } } },
    { "vsync", "Display", "Vsync", "On: no tearing, slightly more latency.", "picture", "vsync", "1", yes, start, { { "Off", "0", "Lowest latency; the picture may tear." }, { "On", "1", "No tearing; slightly more latency." } } },
    { "aspect", "Display", "Aspect ratio", "Wider shapes show more of the arena.", "picture", "aspect", "16:9", yes, live, { { "16:9 (original)", "16:9", "As on the console; black bars on other displays." }, { "Auto (your display)", "auto", "The shape of your display or window." }, { "16:10", "16:10", "" }, { "21:9", "21:9", "Ultrawide." }, { "32:9", "32:9", "Super ultrawide." } } },
    { "fov", "Display", "Field of view", "How much the camera sees.", "picture", "fov", "1", yes, live, { { "80%", "0.8", "Closer." }, { "90%", "0.9", "" }, { "100% (original)", "1", "As on the console." }, { "110%", "1.1", "" }, { "120%", "1.2", "" }, { "130%", "1.3", "Things look smaller." } } },
    { "hud", "Display", "HUD position", "Where map, weapons and health stand in a wide picture.", "picture", "hud", "centre", yes, live, { { "Centre (original)", "centre", "Together, as far from the middle as on the console." }, { "Edges", "edges", "At the sides of the picture." } } },
    // HDR is not in the table on purpose: the game's own picture is made for ordinary displays, and stretching it would not be real HDR.
    { "camera", "Display", "Camera behind the car", "Where the ground or a rock is in its way.", "picture", "camera", "free", yes, start, { { "Stays outside", "free", "Above the ground and out of rocks and slopes." }, { "Above the ground", "ground", "Rocks and slopes as on the console." }, { "As on the console (original)", "console", "It may sink into both; part of the picture is black then." } } },
    { "overlay", "Display", "Performance overlay", "Basic: frame rate. Advanced: also frame time, CPU, GPU, memory.", "picture", "overlay", "off", over, live, { { "Off (original)", "off", "No overlay (F2 toggles it too)." }, { "Basic", "basic", "Frames per second, in a corner the game's HUD doesn't use." }, { "Advanced", "advanced", "Also frame time and its graph, CPU and GPU use, RAM and VRAM." } } },
    { "language", "Display", "Language", "The language of the game's texts and voices.", "game", "language", "auto", yes, start, { { "Automatic (Windows)", "auto", "The language of Windows if the game has it, else English." }, { "English", "english", "" }, { "French", "french", "" }, { "Spanish", "spanish", "" } } },      // what the player's files hold (localization/*.loc)
    // ---- Graphics
    { "preset", "Graphics", "Quality", "Sets the rows below together.", "graphics", "preset", "original", no, start, { { "As on the console", "original", "Resolution, filtering and effects of the PS3 version." }, { "High", "high", "Sharper picture, better filtering, smoother edges." }, { "Highest", "highest", "Everything up. For strong graphics cards." } } },
    { "resolution", "Graphics", "Resolution", "The size everything is drawn at. The 3D scene needs \"Effects on the graphics card\" for it, menus and signs don't.", "picture", "resolution", "1280x720", yes, live, { { "1280 x 720 (original)", "1280x720", "As on the console." }, { "1920 x 1080 (1080p)", "1920x1080", "" }, { "2560 x 1440 (1440p)", "2560x1440", "" }, { "3840 x 2160 (4K)", "3840x2160", "" }, { "Display", "display", "As large as your display or window." } } },
    { "supersampling", "Graphics", "Supersampling", "Draws everything bigger than the resolution and averages it: smoother edges. Costs graphics card time.", "picture", "scale", "1", yes, live, { { "Off (original)", "1", "Drawn at the resolution itself." }, { "2x", "2", "Four times the pixels, averaged: smooth edges." }, { "3x", "3", "Nine times the pixels, averaged." }, { "4x", "4", "Sixteen times the pixels, averaged. For strong graphics cards." } } },
    { "gpu_effects", "Graphics", "Effects on the graphics card", "Light, smoke, glow, blur and edges.", "picture", "effects", "cpu", yes, live, { { "Off (original)", "cpu", "The processor makes them, at the console's size." }, { "On", "gpu", "Takes work off the processor, and the 3D scene gets the full resolution." } } },
    { "antialiasing", "Graphics", "Anti-aliasing", "Smooths jagged edges.", "picture", "edges", "1", yes, live, { { "Off", "0", "Needs \"Effects on the graphics card\"." }, { "MLAA (original)", "1", "The game's own, as on the console." }, { "Finer", "2", "Cleaner edges than the original. Needs \"Effects on the graphics card\"." } } },
    { "filtering", "Graphics", "Texture filtering", "Anisotropic filtering: sharper ground and walls at shallow angles.", "graphics", "anisotropy", "0", no, live, { { "Game default", "0", "Each texture filtered as the game asks." }, { "2x", "2", "" }, { "4x", "4", "" }, { "8x", "8", "" }, { "16x", "16", "Sharper ground and walls at shallow angles." } } },
    { "shadows", "Graphics", "Shadows", "The size of the shadow pictures.", "graphics", "shadows", "1", no, start, { { "As on the console", "1", "" }, { "Fine", "2", "Twice as sharp." }, { "Very fine", "4", "Four times as sharp." } } },
    // ---- Effects: the game's own, one by one
    { "motion_blur", "Effects", "Motion blur", "", "picture", "motion_blur", "1", yes, live, { { "Off", "0", "Needs \"Effects on the graphics card\"." }, { "On (original)", "1", "As on the console." } } },
    { "depth_of_field", "Effects", "Depth of field", "", "picture", "distance_blur", "1", yes, live, { { "Off", "0", "Needs \"Effects on the graphics card\"." }, { "On (original)", "1", "As on the console." } } },
    { "bloom", "Effects", "Bloom", "The glow around bright things.", "picture", "glow", "1", yes, live, { { "Off", "0", "Needs \"Effects on the graphics card\"." }, { "On (original)", "1", "As on the console." } } },
    { "grain", "Effects", "Film grain and dirt", "", "effects", "grain", "1", no, live, { { "Off", "0", "" }, { "On (original)", "1", "" } } },
    { "shake", "Effects", "Camera shake", "", "effects", "shake", "1", no, live, { { "Off", "0", "" }, { "On (original)", "1", "" } } },
    // ---- Performance
    { "frame_rate", "Performance", "Frame rate", "The game keeps its normal speed.", "picture", "fps", "30", yes, start, { { "30 FPS (as on the console)", "30", "The console's frame rate." }, { "60 FPS", "60", "Up to 60 times a second." }, { "90 FPS", "90", "Up to 90 times a second." }, { "120 FPS", "120", "Up to 120 times a second." }, { "144 FPS", "144", "Up to 144 times a second." }, { "Display", "display", "As often as your display can show." }, { "Unlocked", "unlimited", "As many as this PC can." } } },
    { "display_type", "Performance", "Display type", "", "picture", "variable_refresh", "0", no, live, { { "Fixed refresh rate", "0", "Each frame is held for its share of refreshes." }, { "Variable (G-Sync / FreeSync / VRR)", "1", "The display refreshes when the game has a new frame, so any frame rate below its top rate is even." } } },
    // ---- Audio
    { "sound", "Audio", "Sound", "Everything the game plays.", "sound", "on", "1", yes, start, { { "Off", "0", "Silent." }, { "On", "1", "Through this PC's sound output." } } },
    { "volume", "Audio", "Volume", "Everything the game plays.", "sound", "volume", "100", no, live, percent(0, 100, 10, 100, "Everything the game plays, through this PC's sound output.") },
    { "speakers", "Audio", "Speakers", "", "sound", "speakers", "stereo", no, start, { { "Stereo", "stereo", "Two channels, for speakers and headphones." }, { "Surround 5.1 (original)", "surround", "The game's own 5.1 mix, when the sound device has six channels (else stereo)." } } },
    // ---- Controls
    // Names and values are those of the input layer (runtime/src/input_options.cpp), whose options() has more of them than a player needs here. Which controller plays needs no row: every one that is connected gets a place by itself
    { "pictures", "Controls", "Button pictures", "Which buttons the game's menus and hints show.", "controls", "pictures", "auto", layer, live, { { "Automatic", "auto", "The buttons of the controller used last, or the keys after a key press or mouse use. Every PlayStation controller keeps the original pictures." }, { "PlayStation (original)", "playstation", "Always PlayStation buttons." }, { "Xbox", "xbox", "Always Xbox buttons." }, { "Nintendo Switch", "nintendo", "Always Nintendo buttons." }, { "Keyboard", "keyboard", "Always the keys." } } },
    { "vibration", "Controls", "Vibration", "Rumble strength; 100% as on the console.", "controls", "vibration", "100", layer, live, percent(0, 100, 25, 100, "The game's vibration, or weaker.") },
    { "triggers", "Controls", "Trigger effects", "", "controls", "triggers", "off", layer, live, { { "Off (original)", "off", "The triggers feel as on the console." }, { "Resistance (DualSense)", "resistance", "The DualSense's triggers push back a little, like a real pedal." }, { "Vibrate with the game", "vibration", "The triggers buzz with the game's rumble: DualSense trigger motors, Xbox One / Series impulse triggers." } } },
    { "light", "Controls", "Light bar", "", "controls", "light", "player", layer, live, { { "By player (original)", "player", "Each player's own colour." }, { "Off", "off", "No light." }, { "White", "white", kLight }, { "Red", "red", kLight }, { "Blue", "blue", kLight }, { "Green", "green", kLight }, { "Yellow", "yellow", kLight }, { "Orange", "orange", kLight }, { "Purple", "purple", kLight } } },
    { "nintendo", "Controls", "Nintendo buttons", "Which button of a Switch controller confirms.", "controls", "nintendo_labels", "off", layer, live, { { "By position (original)", "off", "Switch Pro / Joy-Con: the bottom button confirms, as cross does on a PlayStation controller." }, { "By label", "on", "Switch Pro / Joy-Con: A confirms and B goes back, as on a Switch." } } },
    { "deadzone", "Controls", "Stick deadzone", "Ignores small stick movements: for worn sticks that drift.", "controls", "dead_zone", "0", layer, live, { { "Game's own (original)", "0", "Only the game's own deadzone." }, { "5%", "5", kDrift }, { "10%", "10", kDrift }, { "15%", "15", kDrift }, { "20%", "20", kDrift }, { "25%", "25", kDrift }, { "30%", "30", kDrift } } },
    { "stick_response", "Controls", "Stick response", "How the sticks steer.", "controls", "stick_response", "original", layer, live, { { "As on the console (original)", "original", "The game ignores the first third of each stick, for old controllers." }, { "Direct", "direct", "The car answers to the first touch of the stick, and steers finer." } } },
    { "motion", "Controls", "Turbo dash by motion", "", "controls", "motion", "on", layer, live, { { "Off", "off", "Moving the controller does nothing." }, { "On (original)", "on", "A quick flick forward with a controller that has motion sensors is the turbo dash." } } },
    { "keyboard_player", "Controls", "Keyboard plays as", "Which player drives with keyboard and mouse. In menus they always work.", "controls", "keyboard_player", "player 1", layer, live, { { "Nobody", "off", "Nobody drives with them. In menus they still work." }, { "Player 1", "player 1", "" }, { "Player 2", "player 2", "For split screen." }, { "Player 3", "player 3", "For split screen." }, { "Player 4", "player 4", "For split screen." } } },
#if TMX_INPUT_LAYER
    { "mouse", "Controls", "Mouse in a car", "What moving the mouse does while driving. It always aims and flies.", "controls", "mouse_car", "look", yes, live, { { "Nothing", "off", "Its buttons still fire." }, { "Looks around", "look", "Moves the camera and springs back." }, { "Steers the car", "steer", "Moving the mouse left and right steers." } } },
    { "mouse_pace", "Controls", "Mouse sensitivity", "For aiming, flying and looking around.", "controls", "mouse_speed", "100", yes, live, percent(25, 300, 25, -1, "") },
    { "invert_y", "Controls", "Invert mouse up and down", "For flying and aiming with the mouse.", "controls", "invert_y", "off", yes, live, { { "Off", "off", "" }, { "On", "on", "" } } },
#else
    { "mouse", "Controls", "Mouse", "What moving the mouse does.", "mouse", "steering", "off", yes, start, { { "Buttons only", "off", "Moving the mouse does nothing; its buttons fire." }, { "Steers the car", "steer", "Moving the mouse left and right steers." } } },
    { "mouse_pace", "Controls", "Mouse sensitivity", "How strongly the mouse steers.", "mouse", "pace", "1", yes, start, { { "0.25", "0.25", "" }, { "0.5", "0.5", "" }, { "0.75", "0.75", "" }, { "1 (default)", "1", "" }, { "1.25", "1.25", "" }, { "1.5", "1.5", "" }, { "2", "2", "" }, { "3", "3", "" } } },
#endif
        };
#if TMX_INPUT_LAYER
        // The keys of the input layer: what a key does, the same in all three control layouts of the game. Letters are places on an American keyboard and become the letter that lies there, as in the layer
        static const struct { const char *button, *label, *keys, *help; } keys[] = {
            { "forward", "Gas", "W", "Also flies forward." }, { "back", "Reverse", "S", "Also flies back." }, { "steer_left", "Steer left", "A", "" }, { "steer_right", "Steer right", "D", "" }, { "brake", "Brake", "C", "" }, { "tight_turn", "Tight turn", "Space", "" }, { "turbo", "Turbo", "Left Shift", "" }, { "dash", "Turbo dash", "G", "" }, { "jump", "Jump", "Left Ctrl", "" },
            { "fire", "Fire weapon", "Left mouse button", "" }, { "sidearm", "Fire sidearm", "Right mouse button", "" }, { "previous", "Previous weapon", "Q, Wheel up", "" }, { "next", "Next weapon", "E, Wheel down", "" }, { "special", "Switch special weapon", "R", "" }, { "target", "Change target", "Tab, Middle mouse button", "" },
            { "freeze", "Freeze", "1, Up arrow", "" }, { "shield", "Shield", "2, Right arrow", "" }, { "rear_fire", "Rear fire", "3, Down arrow", "" }, { "mine", "Mine", "4, Left arrow", "" }, { "look_left", "Look left", "Numpad 4", "" }, { "look_right", "Look right", "Numpad 6", "" }, { "look_up", "Look up", "Numpad 8", "" }, { "look_down", "Look down", "Numpad 2", "" },
            { "rise", "Fly higher", "Space", "" }, { "sink", "Fly lower", "C", "" }, { "camera", "Camera", "V", "" }, { "pause", "Pause", "Esc", "" }, { "lights", "Headlights", "Z", "" }, { "doors", "Open doors", "X", "" }, { "detonate", "Detonate remote bombs", "B", "" }, { "lean_back", "Wheelie, zoom out", "F", "Pulls the left stick back." }, { "lean_forward", "Take off, zoom in", "T", "Pushes the left stick forward: hold it after a jump to start flying." } };
        for (auto& k : keys) { std::string v = k.keys; for (size_t i = 0; i < v.size(); i++) if (v[i] >= 'A' && v[i] <= 'Z' && (i + 1 == v.size() || v[i + 1] == ',') && (!i || v[i - 1] == ' ')) v[i] = here(v[i]); o.push_back({ std::string("key_") + k.button, "Keys", k.label, k.help, "keys", k.button, v, yes, live, {}, true }); }
#else
        // The keys. What the buttons do is said for the controls the game starts with (Classic TM); the defaults are those of the game's key_bindings (pads.cpp)
        static const struct { const char *button, *label, *keys, *help; } keys[] = {
            { "square", "Gas", "W", "Square. Twice: turbo." }, { "circle", "Brake", "S, Backspace", "Circle. Twice: reverse. Back in menus." }, { "lx-", "Steer left", "A", "Left stick." }, { "lx+", "Steer right", "D", "Left stick." }, { "cross", "Tight turn", "Space, Enter", "Cross. Select in menus." },
            { "r2", "Main weapon", "Mouse1, F", "R2." }, { "l2", "Sidearm", "Mouse2, V", "L2." }, { "r1", "Next weapon", "E", "R1. With L1: jump." }, { "l1", "Previous weapon", "Q", "L1. With R1: jump." }, { "triangle", "Special weapon", "R", "Triangle: standard or alternative special. With L1: headlights." },
            { "up", "Freeze", "Up", "Direction pad up." }, { "right", "Shield", "Right", "Direction pad right." }, { "down", "Rear fire", "Down", "Direction pad down." }, { "left", "Mine", "Left", "Direction pad left." }, { "l3", "Turbo in flight", "Z", "Left stick pressed." }, { "r3", "Change target", "C", "Right stick pressed." },
            { "select", "Camera", "Tab", "SELECT." }, { "start", "Pause", "Escape", "START." }, { "ly-", "Fly forward", "T", "Left stick." }, { "ly+", "Fly back", "G", "Left stick." }, { "rx-", "Look left", "J", "Right stick." }, { "rx+", "Look right", "L", "Right stick." }, { "ry-", "Fly up", "I", "Right stick." }, { "ry+", "Fly down, reverse", "K, X", "Right stick." } };
        for (auto& k : keys) o.push_back({ std::string("key_") + k.button, "Keys", k.label, k.help, "keys", k.button, k.keys, yes, start, {}, true });
#endif
        return o;
    }(); return t;
}
static Option* find(std::string_view key) { for (auto& o : options()) if (o.key == key) return &o; return nullptr; }
void options_for_display(bool any) {
    struct Screens { std::vector<Value> v; int w = 0, h = 0; } s; if (!any) EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
        auto& s = *(Screens*)p; MONITORINFOEXW i{}; i.cbSize = sizeof i; if (!GetMonitorInfoW(m, &i)) return TRUE; DEVMODEW d{}; d.dmSize = sizeof d; if (!EnumDisplaySettingsW(i.szDevice, ENUM_CURRENT_SETTINGS, &d)) return TRUE; DISPLAY_DEVICEW n{}; n.cb = sizeof n; EnumDisplayDevicesW(i.szDevice, 0, &n, 0); bool main = i.dwFlags & MONITORINFOF_PRIMARY;
        std::string label = narrow(n.DeviceString[0] ? n.DeviceString : i.szDevice) + "  (" + std::to_string(d.dmPelsWidth) + " x " + std::to_string(d.dmPelsHeight) + ", " + std::to_string(d.dmDisplayFrequency) + " Hz)"; Value v{ label, "", "" }; if (main) { s.w = (int)d.dmPelsWidth; s.h = (int)d.dmPelsHeight; s.v.insert(s.v.begin(), v); } else s.v.push_back(v); return TRUE; }, (LPARAM)&s);
    if (!s.v.empty()) { for (size_t i = 0; i < s.v.size(); i++) { s.v[i].value = std::to_string(i); s.v[i].label = std::to_string(i + 1) + ": " + s.v[i].label; } find("monitor")->values = s.v; }
    auto& w = find("window_size")->values; w.clear(); static const int sizes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3200, 1800 }, { 3840, 2160 } };
    for (auto& z : sizes) if (z[0] == 1280 || !s.w || (z[0] <= s.w && z[1] <= s.h)) w.push_back({ std::to_string(z[0]) + " x " + std::to_string(z[1]) + (z[0] == s.w && z[1] == s.h ? "  (your display)" : ""), std::to_string(z[0]) + "x" + std::to_string(z[1]), "The size of the window when the game starts." });
}
// ---- files and text
std::string narrow(std::wstring_view w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
std::wstring widen(std::string_view s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
bool read_file(const std::wstring& p, std::string& o) { o.clear(); HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false; char b[65536]; DWORD n = 0; bool ok; while ((ok = ReadFile(f, b, sizeof b, &n, nullptr)) && n) o.append(b, n); CloseHandle(f); return ok; }
bool write_file(const std::wstring& p, const std::string& s) {
    std::wstring t = p + L"~new"; HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false; DWORD n = 0; bool ok = WriteFile(f, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size() && FlushFileBuffers(f); CloseHandle(f); if (ok) ok = MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING); if (!ok) DeleteFileW(t.c_str()); return ok;
}
static std::string trim(std::string_view s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == s.npos ? "" : std::string(s.substr(a, b - a + 1)); }
static std::string lower(std::string s) { for (char& x : s) if (x >= 'A' && x <= 'Z') x += 32; return s; }
static bool same(std::string_view a, std::string_view b) { return lower(std::string(a)) == lower(std::string(b)); }
void Ini::parse(const std::string& t) { lines.clear(); std::string s = t.starts_with("\xEF\xBB\xBF") ? t.substr(3) : t; for (size_t a = 0; a < s.size();) { size_t b = std::min(s.find('\n', a), s.size()); std::string l = s.substr(a, b - a); if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); a = b + 1; } }
std::string Ini::text() const { std::string o; for (auto& l : lines) o += l + "\n"; return o; }
static std::string head(const std::string& l) { std::string s = trim(std::string_view(l).substr(0, l.find(';'))); return s.size() > 1 && s[0] == '[' ? trim(std::string_view(s).substr(1, s.find(']') - 1)) : std::string(); }
const std::string* Ini::find(std::string_view part, std::string_view name, std::string& out) const {       // the last entry counts, as in the game
    std::string p; bool found = false; for (auto& l : lines) { if (std::string h = head(l); !h.empty()) { p = h; continue; } std::string s = l.substr(0, l.find(';')); size_t e = s.find('='); if (e != s.npos && same(p, part) && same(trim(std::string_view(s).substr(0, e)), name)) { out = trim(std::string_view(s).substr(e + 1)); found = true; } } return found ? &out : nullptr;
}
void Ini::set(std::string_view part, std::string_view name, const std::string& v) {
    std::string p; size_t last = lines.size(); bool have = false, in = false;
    for (size_t i = 0; i < lines.size(); i++) {
        std::string& l = lines[i]; if (std::string h = head(l); !h.empty()) { p = h; if ((in = same(p, part))) { have = true; last = i + 1; } continue; } if (!in) continue; size_t c = l.find(';'), e = l.substr(0, c).find('='); if (e == l.npos) { continue; } last = i + 1; if (!same(trim(std::string_view(l).substr(0, e)), name)) continue;
        std::string rest = c == l.npos ? "" : l.substr(c), n = trim(std::string_view(l).substr(0, e)) + " = " + v; if (!rest.empty()) n.resize(std::max(n.size() + 1, c), ' '); l = n + rest; in = false; for (size_t k = i + 1; k < lines.size(); k++) if (!head(lines[k]).empty()) break; else { std::string s = lines[k].substr(0, lines[k].find(';')); size_t q = s.find('='); if (q != s.npos && same(trim(std::string_view(s).substr(0, q)), name)) lines.erase(lines.begin() + k--); } return;
    }
    std::string n = std::string(name) + " = " + v; if (have) lines.insert(lines.begin() + last, n); else { if (!lines.empty() && !lines.back().empty()) lines.push_back(""); lines.push_back("[" + std::string(part) + "]"); lines.push_back(n); }
}
// ---- the names of keys, as the game's settings.cpp has them
#if TMX_INPUT_LAYER
static const struct { const char* name; int key; } kKeys[] = { { "Left mouse button", VK_LBUTTON }, { "Right mouse button", VK_RBUTTON }, { "Middle mouse button", VK_MBUTTON }, { "Mouse button 4", VK_XBUTTON1 }, { "Mouse button 5", VK_XBUTTON2 }, { "Space", VK_SPACE }, { "Enter", VK_RETURN }, { "Backspace", VK_BACK }, { "Esc", VK_ESCAPE }, { "Tab", VK_TAB }, { "Up arrow", VK_UP }, { "Down arrow", VK_DOWN }, { "Left arrow", VK_LEFT }, { "Right arrow", VK_RIGHT }, { "Left Shift", VK_LSHIFT }, { "Right Shift", VK_RSHIFT },
    { "Left Ctrl", VK_LCONTROL }, { "Right Ctrl", VK_RCONTROL }, { "Left Alt", VK_LMENU }, { "Right Alt", VK_RMENU }, { "Caps Lock", VK_CAPITAL }, { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "Page Up", VK_PRIOR }, { "Page Down", VK_NEXT }, { "Pause", VK_PAUSE }, { "Num Lock", VK_NUMLOCK }, { "Scroll Lock", VK_SCROLL }, { "Menu key", VK_APPS }, { "Comma", VK_OEM_COMMA },
    { "Numpad +", VK_ADD }, { "Numpad -", VK_SUBTRACT }, { "Numpad *", VK_MULTIPLY }, { "Numpad /", VK_DIVIDE }, { "Numpad .", VK_DECIMAL }, { "Numpad 0", VK_NUMPAD0 }, { "Numpad 1", VK_NUMPAD1 }, { "Numpad 2", VK_NUMPAD2 }, { "Numpad 3", VK_NUMPAD3 }, { "Numpad 4", VK_NUMPAD4 }, { "Numpad 5", VK_NUMPAD5 }, { "Numpad 6", VK_NUMPAD6 }, { "Numpad 7", VK_NUMPAD7 }, { "Numpad 8", VK_NUMPAD8 }, { "Numpad 9", VK_NUMPAD9 },
    { "Key 186", VK_OEM_1 }, { "Key 187", VK_OEM_PLUS }, { "Key 189", VK_OEM_MINUS }, { "Key 190", VK_OEM_PERIOD }, { "Key 191", VK_OEM_2 }, { "Key 192", VK_OEM_3 }, { "Key 219", VK_OEM_4 }, { "Key 220", VK_OEM_5 }, { "Key 221", VK_OEM_6 }, { "Key 222", VK_OEM_7 }, { "Key 226", VK_OEM_102 } };      // signs lie elsewhere on every keyboard: the layer takes them by number and shows what is printed on them
#else
static const struct { const char* name; int key; } kKeys[] = { { "Space", VK_SPACE }, { "Enter", VK_RETURN }, { "Backspace", VK_BACK }, { "Escape", VK_ESCAPE }, { "Tab", VK_TAB }, { "Up", VK_UP }, { "Down", VK_DOWN }, { "Left", VK_LEFT }, { "Right", VK_RIGHT }, { "LeftShift", VK_LSHIFT }, { "RightShift", VK_RSHIFT }, { "LeftCtrl", VK_LCONTROL }, { "RightCtrl", VK_RCONTROL }, { "LeftAlt", VK_LMENU }, { "RightAlt", VK_RMENU }, { "CapsLock", VK_CAPITAL },
    { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT }, { "Mouse1", VK_LBUTTON }, { "Mouse2", VK_RBUTTON }, { "Mouse3", VK_MBUTTON }, { "Mouse4", VK_XBUTTON1 }, { "Mouse5", VK_XBUTTON2 }, { "Comma", VK_OEM_COMMA }, { "Period", VK_OEM_PERIOD }, { "Minus", VK_OEM_MINUS }, { "Plus", VK_OEM_PLUS }, { "NumPlus", VK_ADD }, { "NumMinus", VK_SUBTRACT }, { "NumMultiply", VK_MULTIPLY }, { "NumDivide", VK_DIVIDE }, { "NumPeriod", VK_DECIMAL } };
#endif
std::string key_from_vk(int k) { if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) return std::string(1, (char)k); for (auto& x : kKeys) if (x.key == k) return x.name; if (k == VK_SHIFT) return key_from_vk(VK_LSHIFT); if (k == VK_CONTROL) return key_from_vk(VK_LCONTROL); if (k == VK_MENU) return key_from_vk(VK_LMENU); if (k >= VK_F1 && k <= VK_F24) return "F" + std::to_string(k - VK_F1 + 1); if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) return "Num" + std::to_string(k - VK_NUMPAD0); return ""; }
int vk_from_key(std::string n) { n = lower(n); if (n.size() == 1 && ((n[0] >= 'a' && n[0] <= 'z') || (n[0] >= '0' && n[0] <= '9'))) return n[0] >= 'a' ? n[0] - 32 : n[0]; for (auto& x : kKeys) if (lower(x.name) == n) return x.key; for (int i = 1; i < 256; i++) if (lower(key_from_vk(i)) == n) return i; return 0; }
// ---- the model
Settings::Settings(std::wstring f) : file(std::move(f)) { load(); }
bool Settings::load() { std::string t; bool ok = read_file(file, t); ini.parse(ok ? t : default_text()); return ok; }
bool Settings::save() { std::error_code e; if (auto up = std::filesystem::path(file).parent_path(); !up.empty()) std::filesystem::create_directories(up, e); return write_file(file, ini.text()); }
std::string Settings::value(const Option& o) const { if (auto w = waiting.find(o.key); w != waiting.end()) return w->second; std::string v; return ini.find(o.part, o.name, v) ? v : o.otherwise; }
std::vector<Settings::Row> Settings::rows() const {
    std::vector<Row> r; for (auto& o : options()) if (o.ready || show_unready) { Row x{ &o, o.values, 0 }; std::string v = value(o); if (o.is_key) x.values = { { v, v, "" } }; else { x.index = -1; for (size_t i = 0; i < x.values.size(); i++) if (same(x.values[i].value, v)) x.index = (int)i; if (x.index < 0) { x.index = (int)x.values.size(); x.values.push_back({ v + "  (from the settings file)", v, "Set by hand in settings.ini." }); } } r.push_back(std::move(x)); } return r;
}
void Settings::choose_value(std::string_view key, const std::string& v) {
    Option* o = find(key); if (!o || (!o->ready && !show_unready)) return; if (holding) { std::string now; if (!ini.find(o->part, o->name, now)) now = o->otherwise; if (same(now, v)) waiting.erase(o->key); else waiting[o->key] = v; return; } ini.set(o->part, o->name, v); if (applied) applied(*o, v);
}
void Settings::choose(std::string_view key, int i) { for (auto& r : rows()) if (r.option->key == key && i >= 0 && i < (int)r.values.size() && r.values[i].unavailable.empty()) { choose_value(key, r.values[i].value); return; } }
void Settings::restore_defaults() { for (auto& o : options()) if ((o.ready || show_unready) && o.key != "monitor") choose_value(o.key, o.otherwise); }
void Settings::hold(bool h) { holding = h; waiting.clear(); } bool Settings::pending() const { return !waiting.empty(); } void Settings::revert() { waiting.clear(); }
void Settings::apply() { auto w = waiting; waiting.clear(); bool h = holding; holding = false; for (auto& [k, v] : w) choose_value(k, v); holding = h; if (!w.empty()) save(); }
std::string Settings::default_text() {                                // the same file the game writes for itself, with an explanation behind every entry
    std::string o = "; " + game_file().title + ": the settings of this PC version, read when the game starts. Everything behind ; is explanation.\n; The game's menus change this file; it can also be changed by hand. Without it a new one is made.\n", part;
    for (auto& x : options()) if (x.ready) {
        if (part != x.part) { o += "\n[" + (part = x.part) + "]\n"; if (x.is_key) o += TMX_INPUT_LAYER ? "; Action = keys, separated by commas, at most four; none: no key\n" : "; Button of the controller = keys, separated by commas; nothing behind = : no key.\n; Keys: A to Z, 0 to 9, F1 to F24, Num0 to Num9, Mouse1 to Mouse5 and names like Space, Enter, LeftShift, PageUp, Comma, NumPlus\n"; }
        std::string l = x.name + " = " + x.otherwise, t; l.resize(std::max<size_t>(l.size() + 1, 28), ' '); if (x.is_key) t = x.label + ". " + x.help; else { t = x.label + ":"; if (x.key == "window_size") t += " width x height"; else for (size_t i = 0; i < x.values.size(); i++) t += (i ? ", " : " ") + x.values[i].value + " = " + x.values[i].label; } for (char& c : t) if (c == ';') c = ','; o += l + "; " + t + "\n";
    }
    return o;
}
}
namespace rex::ui { std::string VirtualKeyToString(VirtualKey k) { int v = (int)k; return v == VK_ESCAPE || v == VK_DELETE ? "" : tmx::ui::key_from_vk(v); } }
