// Names of keys and actions, and the options of the input layer as text.
#include "input_inner.h"

namespace tmx::input {
Config config; uint32_t config_version = 1;

// ---- keys
static const struct { int code; const char* name; } kKeys[] = {
    { VK_LBUTTON, "Left mouse button" }, { VK_RBUTTON, "Right mouse button" }, { VK_MBUTTON, "Middle mouse button" }, { VK_XBUTTON1, "Mouse button 4" }, { VK_XBUTTON2, "Mouse button 5" }, { WHEEL_UP, "Wheel up" }, { WHEEL_DOWN, "Wheel down" },
    { VK_BACK, "Backspace" }, { VK_TAB, "Tab" }, { VK_RETURN, "Enter" }, { NUMPAD_ENTER, "Numpad Enter" }, { VK_PAUSE, "Pause" }, { VK_CAPITAL, "Caps Lock" }, { VK_ESCAPE, "Esc" }, { VK_SPACE, "Space" }, { VK_PRIOR, "Page Up" }, { VK_NEXT, "Page Down" }, { VK_END, "End" }, { VK_HOME, "Home" },
    { VK_LEFT, "Left arrow" }, { VK_UP, "Up arrow" }, { VK_RIGHT, "Right arrow" }, { VK_DOWN, "Down arrow" }, { VK_SNAPSHOT, "Print Screen" }, { VK_INSERT, "Insert" }, { VK_DELETE, "Delete" }, { VK_LWIN, "Left Windows" }, { VK_RWIN, "Right Windows" }, { VK_APPS, "Menu key" },
    { VK_MULTIPLY, "Numpad *" }, { VK_ADD, "Numpad +" }, { VK_SUBTRACT, "Numpad -" }, { VK_DECIMAL, "Numpad ." }, { VK_DIVIDE, "Numpad /" }, { VK_NUMLOCK, "Num Lock" }, { VK_SCROLL, "Scroll Lock" },
    { VK_LSHIFT, "Left Shift" }, { VK_RSHIFT, "Right Shift" }, { VK_LCONTROL, "Left Ctrl" }, { VK_RCONTROL, "Right Ctrl" }, { VK_LMENU, "Left Alt" }, { VK_RMENU, "Right Alt" }, { VK_OEM_COMMA, "Comma" },
    { PAD_CODE + 0, "Pad bottom" }, { PAD_CODE + 1, "Pad right" }, { PAD_CODE + 2, "Pad left" }, { PAD_CODE + 3, "Pad top" }, { PAD_CODE + 4, "Pad select" }, { PAD_CODE + 5, "Pad home" }, { PAD_CODE + 6, "Pad start" }, { PAD_CODE + 7, "Pad left stick press" }, { PAD_CODE + 8, "Pad right stick press" }, { PAD_CODE + 9, "Pad L1" }, { PAD_CODE + 10, "Pad R1" },
    { PAD_CODE + 11, "Pad d-pad up" }, { PAD_CODE + 12, "Pad d-pad down" }, { PAD_CODE + 13, "Pad d-pad left" }, { PAD_CODE + 14, "Pad d-pad right" }, { PAD_CODE + 15, "Pad share" }, { PAD_CODE + 16, "Pad paddle right 1" }, { PAD_CODE + 17, "Pad paddle left 1" }, { PAD_CODE + 18, "Pad paddle right 2" }, { PAD_CODE + 19, "Pad paddle left 2" }, { PAD_CODE + 20, "Pad touchpad" },
    { PAD_CODE + 21, "Pad extra 2" }, { PAD_CODE + 22, "Pad extra 3" }, { PAD_CODE + 23, "Pad extra 4" }, { PAD_CODE + 24, "Pad extra 5" }, { PAD_CODE + 25, "Pad extra 6" }, { PAD_L2, "Pad L2" }, { PAD_R2, "Pad R2" },
};
std::string key_name(int c) {
    if (c <= 0) return ""; for (auto& k : kKeys) if (k.code == c) return k.name; char s[16]; if (c >= VK_F1 && c <= VK_F24) { snprintf(s, sizeof s, "F%d", c - VK_F1 + 1); return s; } if (c >= VK_NUMPAD0 && c <= VK_NUMPAD9) { snprintf(s, sizeof s, "Numpad %d", c - VK_NUMPAD0); return s; }
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) return std::string(1, (char)c);
    if (c < 256) { UINT u = MapVirtualKeyW((UINT)c, MAPVK_VK_TO_CHAR) & 0x7FFF; static const struct { UINT c; const char* word; } kWords[] = { { ',', "Comma" }, { ';', "Semicolon" }, { '=', "Equals" }, { '#', "Hash" }, { '[', "Left bracket" }, { ']', "Right bracket" } }; for (auto& x : kWords) if (x.c == u) return x.word; if (u > ' ') { wchar_t w[2] = { (wchar_t)u, 0 }; char out[8]{}; if (WideCharToMultiByte(CP_UTF8, 0, w, 1, out, 7, nullptr, nullptr) > 0) return out; } }
    if (c >= 256) return ""; snprintf(s, sizeof s, "Key %d", c); return s;
}
static std::string plain(const std::string& s) { std::string r; for (char c : s) if (c != ' ') r += c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; return r; }
static bool same(const std::string& a, const std::string& b) { return plain(a) == plain(b); }   // "LeftShift" is as good as "Left Shift"
int key_code(const std::string& n) {
    static const struct { const char* also; int code; } kAlso[] = { { "Mouse1", VK_LBUTTON }, { "Mouse2", VK_RBUTTON }, { "Mouse3", VK_MBUTTON }, { "Mouse4", VK_XBUTTON1 }, { "Mouse5", VK_XBUTTON2 }, { "Up", VK_UP }, { "Down", VK_DOWN }, { "Left", VK_LEFT }, { "Right", VK_RIGHT }, { "Escape", VK_ESCAPE }, { "Return", VK_RETURN } };
    if (n.empty()) return 0; if (n.size() == 4 && !_strnicmp(n.c_str(), "Num", 3) && n[3] >= '0' && n[3] <= '9') return VK_NUMPAD0 + n[3] - '0'; for (auto& k : kAlso) if (same(n, k.also)) return k.code; for (auto& k : kKeys) if (same(n, k.name)) return k.code; if (n.size() > 4 && !_strnicmp(n.c_str(), "Key ", 4)) { int c = atoi(n.c_str() + 4); return c > 0 && c < 256 ? c : 0; }
    for (int c = 1; c < 256; c++) if (same(n, key_name(c))) return c; return 0;
}
static std::string list_text(const std::vector<int>& v) { std::string s; for (int c : v) { if (!s.empty()) s += ", "; s += key_name(c); } return s.empty() ? "none" : s; }
static bool list_from(const std::string& t, std::vector<int>& v, bool pad) {
    std::vector<int> r; if (!same(t, "none") && !t.empty()) for (size_t a = 0, b; a <= t.size(); a = b + 1) { b = std::min(t.find(',', a), t.size()); size_t x = a, y = b; while (x < y && t[x] == ' ') x++; while (y > x && t[y - 1] == ' ') y--; int c = key_code(t.substr(x, y - x)); if (!c || (c >= PAD_CODE) != pad) return false; if (std::find(r.begin(), r.end(), c) == r.end()) r.push_back(c); }
    if (r.size() > 4) r.resize(4); v = r; return true;
}

// ---- actions: name in the file, words for the player, keys, buttons. Letters are places on an American keyboard and become the letter that lies there
static const struct { const char* name; const char* title; int key[3]; int pad[2]; } kTargets[TARGETS] = {
    { "select", "Button Select", {}, { PAD_CODE + 4, PAD_CODE + 20 } }, { "l3", "Button L3", {}, { PAD_CODE + 7 } }, { "r3", "Button R3", {}, { PAD_CODE + 8 } }, { "start", "Button Start", {}, { PAD_CODE + 6 } }, { "up", "D-pad up", {}, { PAD_CODE + 11 } }, { "right", "D-pad right", {}, { PAD_CODE + 14 } }, { "down", "D-pad down", {}, { PAD_CODE + 12 } }, { "left", "D-pad left", {}, { PAD_CODE + 13 } },
    { "l2", "Button L2", {}, { PAD_L2 } }, { "r2", "Button R2", {}, { PAD_R2 } }, { "l1", "Button L1", {}, { PAD_CODE + 9 } }, { "r1", "Button R1", {}, { PAD_CODE + 10 } }, { "triangle", "Button Triangle", {}, { PAD_CODE + 3 } }, { "circle", "Button Circle", {}, { PAD_CODE + 1 } }, { "cross", "Button Cross", {}, { PAD_CODE + 0 } }, { "square", "Button Square", {}, { PAD_CODE + 2 } },
    { "lx-", "Left stick left", {}, {} }, { "lx+", "Left stick right", {}, {} }, { "ly-", "Left stick up", {}, {} }, { "ly+", "Left stick down", {}, {} }, { "rx-", "Right stick left", {}, {} }, { "rx+", "Right stick right", {}, {} }, { "ry-", "Right stick up", {}, {} }, { "ry+", "Right stick down", {}, {} },
    { "forward", "Gas / fly forward", { 'W' }, {} }, { "back", "Reverse / fly back", { 'S' }, {} }, { "steer_left", "Steer left", { 'A' }, {} }, { "steer_right", "Steer right", { 'D' }, {} }, { "tight_turn", "Tight turn", { VK_SPACE }, {} }, { "turbo", "Turbo", { VK_LSHIFT }, {} }, { "jump", "Jump", { VK_LCONTROL }, {} }, { "brake", "Brake", { 'C' }, {} }, { "dash", "Turbo dash", { 'G' }, {} },
    { "fire", "Fire weapon", { VK_LBUTTON }, {} }, { "sidearm", "Fire sidearm", { VK_RBUTTON }, {} }, { "previous", "Previous weapon", { 'Q', WHEEL_UP }, {} }, { "next", "Next weapon", { 'E', WHEEL_DOWN }, {} }, { "special", "Switch special weapon", { 'R' }, {} }, { "target", "Change target", { VK_TAB, VK_MBUTTON }, {} },
    { "freeze", "Freeze", { '1', VK_UP }, {} }, { "shield", "Shield", { '2', VK_RIGHT }, {} }, { "rear_fire", "Rear fire", { '3', VK_DOWN }, {} }, { "mine", "Mine", { '4', VK_LEFT }, {} },
    { "rise", "Fly higher", { VK_SPACE }, {} }, { "sink", "Fly lower", { 'C' }, {} }, { "look_left", "Look left", { VK_NUMPAD4 }, {} }, { "look_right", "Look right", { VK_NUMPAD6 }, {} }, { "look_up", "Look up", { VK_NUMPAD8 }, {} }, { "look_down", "Look down", { VK_NUMPAD2 }, {} },
    { "camera", "Change camera", { 'V' }, {} }, { "pause", "Pause", { VK_ESCAPE }, {} }, { "lights", "Headlights", { 'Z' }, {} }, { "doors", "Open doors", { 'X' }, {} },
    { "detonate", "Detonate remote bombs", { 'B' }, {} }, { "lean_back", "Wheelie / zoom out", { 'F' }, {} }, { "lean_forward", "Take off (Sweet Bot) / zoom in", { 'T' }, {} },
    { "photo", "Photo mode", { VK_F3 }, {} },
    { "menu_up", "Menu up", { VK_UP, 'W', WHEEL_UP }, {} }, { "menu_down", "Menu down", { VK_DOWN, 'S', WHEEL_DOWN }, {} }, { "menu_left", "Menu left", { VK_LEFT, 'A' }, {} }, { "menu_right", "Menu right", { VK_RIGHT, 'D' }, {} }, { "menu_ok", "Menu choose", { VK_RETURN, VK_LBUTTON }, {} }, { "menu_back", "Menu back", { VK_ESCAPE, VK_BACK, VK_RBUTTON }, {} },
    { "menu_x", "Menu Square", { 'F' }, {} }, { "menu_y", "Menu Triangle", { 'R' }, {} }, { "menu_l", "Menu previous page", { 'Q' }, {} }, { "menu_r", "Menu next page", { 'E' }, {} }, { "menu_start", "Menu Start", { VK_SPACE }, {} }, { "menu_select", "Menu Select", { VK_TAB }, {} },
    { "menu_l2", "Menu previous list", { 'Z' }, {} }, { "menu_r2", "Menu next list", { 'C' }, {} }, { "menu_scroll_up", "Menu scroll up", { VK_PRIOR }, {} }, { "menu_scroll_down", "Menu scroll down", { VK_NEXT }, {} },
};
static int at_place(int c) {  // the key that lies where an American keyboard has this letter
    static const char kRows[3][11] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" }; static const int kFirst[3] = { 0x10, 0x1E, 0x2C };
    for (int r = 0; r < 3; r++) if (const char* p = c < 128 ? strchr(kRows[r], c) : nullptr) if (*p) { UINT v = MapVirtualKeyW((UINT)(kFirst[r] + (p - kRows[r])), MAPVK_VSC_TO_VK); return v ? (int)v : c; } return c;
}
const OwnKey* own; static bool own_photo;
bool used_here(int t) { return !own || t < (int)INPUTS || t >= T_MENU_UP || (t == T_PHOTO && own_photo); }
static std::vector<int> standard_keys(int t) { std::vector<int> v; if (!used_here(t)) return v; for (int c : own && t < (int)INPUTS ? own[t].key : kTargets[t].key) if (c) v.push_back(at_place(c)); return v; }
static std::vector<int> standard_pad(int t) { std::vector<int> v; for (int c : kTargets[t].pad) if (c) v.push_back(c); return v; }
const char* target_name(Target t) { return t < TARGETS ? kTargets[t].name : ""; }
const char* target_title(Target t) { return t >= TARGETS ? "" : own && t < (int)INPUTS && own[t].title ? own[t].title : kTargets[t].title; }
std::vector<int> keys_of(Target t, bool pad) { config_init(); Lock l; return t < TARGETS ? pad ? config.pad[t] : config.key[t] : std::vector<int>{}; }
void own_keys(const OwnKey* keys, bool photo) { config_init(); Lock l; own = keys; own_photo = photo; for (int t = 0; t < TARGETS; t++) config.key[t] = standard_keys(t); config_version++; }
const std::vector<int>& pad_keys(int t, bool menu) { static const auto standard = [] { std::array<std::vector<int>, INPUTS> a; for (int i = 0; i < (int)INPUTS; i++) a[(size_t)i] = standard_pad(i); return a; }(); return menu && config.menu_fixed && t < (int)INPUTS ? standard[(size_t)t] : config.pad[t]; }
void config_init() { static bool done = [] { for (int t = 0; t < TARGETS; t++) { config.key[t] = standard_keys(t); config.pad[t] = standard_pad(t); } return true; }(); (void)done; }

// ---- options that are a choice or a number
struct Row { const char* name; const char* group; const char* title; const char* help; const char* standard; std::vector<const char*> choices; int from, to; int (*read)(); void (*write)(int); int parts = 1; };   // read, write: number of the choice, or the number (times parts, where tenths count as well)
#define CHOICE(FIELD, FIRST) [] { return (int)(config.FIELD) - (FIRST); }, [](int v) { config.FIELD = (decltype(config.FIELD))(v + (FIRST)); }
#define SWITCH(FIELD) { "off", "on" }, 0, 0, CHOICE(FIELD, 0)
static std::vector<Row>& rows() {
    static std::vector<Row> r{
        { "pictures", "Controllers", "Button pictures", "Auto follows the device used last. PlayStation controllers show the game's own pictures.", "auto", { "auto", "playstation", "xbox", "nintendo", "keyboard" }, 0, 0, CHOICE(pictures, -1) },
        { "keyboard_player", "Controllers", "Keyboard plays as", "Which player the keyboard and mouse belong to.", "player 1", { "off", "player 1", "player 2", "player 3", "player 4" }, 0, 0, CHOICE(keyboard_port, -1) },
        { "keyboard_shares", "Controllers", "Keyboard shares its player with a controller", "Off: the keyboard is a player of its own in split screen, and controllers take the other places.", "on", SWITCH(keyboard_shares) },
        { "background", "Controllers", "Controllers work in the background", "On: the game also listens to controllers while another window is in front.", "off", SWITCH(background) },
        { "nintendo_labels", "Controllers", "Nintendo buttons by letter", "Off: a button does what lies in the same place on a PlayStation controller. On: A confirms and B goes back.", "off", SWITCH(nintendo_labels) },
        { "menu_buttons", "Controllers", "Menus keep the standard buttons", "On: a button that you have changed for the game still does in menus what it always did.", "on", SWITCH(menu_fixed) },
        { "swap_sticks", "Controllers", "Swap sticks", "The left stick does what the right one does, and the other way round.", "off", SWITCH(swap_sticks) },
        { "stick_response", "Controllers", "Stick response", "The game ignores the first 29 % of each stick, for old controllers. Direct takes that away and steers finer.", "original", { "original", "direct" }, 0, 0, CHOICE(direct_sticks, 0) },
        { "stick_edge", "Controllers", "Stick edge", "Percent at the end of the way that count as a full push. Raise it if a stick does not reach its end, or if turning is slow when the stick is not pushed exactly sideways.", "0", {}, 0, 30, CHOICE(stick_edge, 0) },
        { "dead_zone", "Controllers", "Stick dead zone", "Percent of the way that counts as the middle, on top of the game's own. Raise it if a stick drifts.", "0", {}, 0, 50, CHOICE(dead_zone, 0) },
        { "trigger_zone", "Controllers", "Trigger dead zone", "Percent of the way before L2 and R2 count.", "12", {}, 0, 90, CHOICE(trigger_zone, 0) },
        { "pressure", "Controllers", "Pressure of buttons", "On: how far a trigger, or a button of a DualShock 3, is pressed counts for gas and brake. Off: always full.", "on", SWITCH(pressure) },
        { "motion", "Controllers", "Turbo dash by motion", "On: a quick flick forward with a controller that has motion sensors is the turbo dash, as on the console. The game has its own switch too.", "on", SWITCH(motion) },
        { "vibration", "Vibration and light", "Vibration", "Strength in percent, 0 = off.", "100", {}, 0, 100, CHOICE(rumble, 0) },
        { "adaptive_triggers", "Vibration and light", "Adaptive triggers", "DualSense: the triggers push back, shake and click with what the player does. Works together with the vibration.", "off", { "off", "light", "medium", "strong" }, 0, 0, CHOICE(adaptive, 0) },
        { "haptics", "Vibration and light", "Haptics", "Switch Pro (on Windows also a DualSense on its cable): fine pulses instead of simple motors. vibration: the game's own vibration, finer. full: what happens in the game too. Others keep their motors.", "off", { "off", "vibration", "full" }, 0, 0, CHOICE(haptics, 0) },
        { "haptics_strength", "Vibration and light", "Haptics strength", "Percent, for the haptics alone. Vibration above is for the motors.", "100", {}, 25, 150, CHOICE(haptics_strength, 0) },
        { "trigger_motors", "Vibration and light", "Trigger vibration", "Xbox One and newer: the motors in the triggers shake along with the others.", "off", SWITCH(trigger_motors) },
        { "light", "Vibration and light", "Light bar", "Colour of the light on DualShock 4 and DualSense: by player, off, or one colour.", "player", { "player", "off", "red", "green", "blue", "yellow", "orange", "purple", "white" }, 0, 0, CHOICE(light, -1) },
        { "mouse_speed", "Mouse", "Mouse speed", "Percent, for aiming, flying and looking around.", "100", {}, 1, 1000, [] { return (int)std::lround(config.mouse_speed * 10); }, [](int v) { config.mouse_speed = (float)v / 10; }, 10 },
        { "zoom_speed", "Mouse", "Zoom sensitivity", "Percent, while the view is zoomed. 100: the picture goes as far under the hand as without a zoom. For games that say how far they see (mouse_zoomed).", "100", {}, 1, 1000, [] { return (int)std::lround(config.mouse_zoom * 10); }, [](int v) { config.mouse_zoom = (float)v / 10; }, 10 },
        { "mouse_car", "Mouse", "Mouse in a car", "Look: moves the camera and springs back. Steer: turns the wheels.", "look", { "off", "look", "steer" }, 0, 0, CHOICE(mouse_car, 0) },
        { "mouse_menu", "Mouse", "Mouse moves in menus", "On: a swipe of the mouse is one step, a click chooses, the right button goes back.", "on", SWITCH(mouse_menu) },
        { "invert_y", "Mouse", "Mouse up and down reversed", "For flying and aiming with the mouse.", "off", SWITCH(invert_y) },
        { "key_steering", "Mouse", "Steering time of keys", "Thousandths of a second until a steering key turns the wheels fully. 0 = at once.", "100", {}, 0, 500, CHOICE(steer_ramp, 0) },
        { "ps3_driver", "Controllers", "DualShock 3 driver", "Auto: the one that is installed. Sony: Sony's own Windows driver. Other: drivers like DsHidMini. Counts from the next start.", "auto", { "other", "sony", "auto" }, 0, 0, CHOICE(ps3_driver, 0) },
        { "poll", "Controllers", "Time between looks at controllers", "Thousandths of a second. Smaller answers sooner and costs more.", "4", {}, 1, 16, CHOICE(poll, 0) },
    }; return r;
}
static std::string value_of(const Row& r) { int v = r.read(); if (r.parts > 1) { char b[32]; snprintf(b, sizeof b, "%g", (double)v / r.parts); return b; } return r.choices.empty() ? std::to_string(v) : v >= 0 && v < (int)r.choices.size() ? r.choices[(size_t)v] : r.standard; }
std::vector<Option> options() {
    config_init(); Lock l; std::vector<Option> v; auto car = [](const char* n) { for (const char* x : { "mouse_car", "key_steering", "motion", "stick_response" }) if (!strcmp(n, x)) return true; return false; };   // what only the list of actions above knows
    for (auto& r : rows()) if (!own || !car(r.name)) v.push_back({ r.name, r.group, r.title, r.help, value_of(r), r.standard, { r.choices.begin(), r.choices.end() }, r.from, r.to });
    for (int pad = 0; pad < 2; pad++) for (int t = 0; t < TARGETS; t++) if (used_here(t)) v.push_back({ (pad ? "pad." : "key.") + std::string(kTargets[t].name), pad ? "Controller buttons" : t >= T_MENU_UP ? "Keys in menus" : t >= INPUTS || own ? "Keys" : "Keys for single buttons", target_title((Target)t), "", list_text(pad ? config.pad[t] : config.key[t]), list_text(pad ? standard_pad(t) : standard_keys(t)), {}, 0, 0 });
    return v;
}
bool standard(const char* n, const char* value) { for (auto& r : rows()) if (same(n, r.name)) { if (!set(n, value)) return false; Lock l; r.standard = value; return true; } return false; }
static int target_of(const std::string& n) { if (n.size() < 5) return -1; for (int t = 0; t < TARGETS; t++) if (same(n.substr(4), kTargets[t].name)) return t; return -1; }
std::string get(const std::string& n) { config_init(); Lock l; for (auto& r : rows()) if (same(n, r.name)) return value_of(r); bool pad = !n.compare(0, 4, "pad."); if (pad || !n.compare(0, 4, "key.")) if (int t = target_of(n); t >= 0) return list_text(pad ? config.pad[t] : config.key[t]); return ""; }
bool set(const std::string& n, const std::string& value) {
    config_init(); bool ports = false; { Lock l; bool done = false;
      // Until 25 December 2026 one option had both, "triggers": off, resistance (DualSense), vibration (DualSense and Xbox). An older file still says it; it counts as long as neither of the two new names was heard
      static bool newer = false; if (same(n, "adaptive_triggers") || same(n, "trigger_motors")) newer = true;
      if (same(n, "triggers")) { const bool v = same(value, "vibration"), r = same(value, "resistance"); if (!v && !r && !same(value, "off")) return false; if (!newer) { config.adaptive = v || r ? 2 : 0; config.trigger_motors = v; } done = true; }
      for (auto& r : rows()) if (same(n, r.name)) {
          if (r.choices.empty()) { char* end = nullptr; const double v = strtod(value.c_str(), &end); if (value.empty() || *end || !(v >= r.from && v <= r.to) || (r.parts == 1 && v != std::floor(v))) return false; r.write((int)std::lround(v * r.parts)); done = true; } else for (size_t i = 0; i < r.choices.size() && !done; i++) if (same(value, r.choices[i])) { r.write((int)i); done = true; } if (!done) return false; ports = !strncmp(r.name, "keyboard_", 9); }
      if (!done) { bool pad = !n.compare(0, 4, "pad."); int t = pad || !n.compare(0, 4, "key.") ? target_of(n) : -1; if (t < 0 || !used_here(t) || !list_from(value, pad ? config.pad[t] : config.key[t], pad)) return false; }
      config_version++; for (auto& s : slots) s.fresh = true; if (ports) give_ports(); }
    devices_wake(); return true;
}
std::string save() { std::string s; for (auto& o : options()) if (o.value != o.standard) s += o.name + " = " + o.value + "\n"; return s; }
void load(const std::string& t) {
    for (size_t a = 0, b; a < t.size(); a = b + 1) { b = std::min(t.find('\n', a), t.size()); std::string l = t.substr(a, b - a); size_t e = l.find(" = "); if (e == l.npos) e = l.find('='); if (e == l.npos) continue; std::string n = l.substr(0, e), v = l.substr(l[e] == ' ' ? e + 3 : e + 1); auto trim = [](std::string& x) { while (!x.empty() && strchr(" \t\r", x.back())) x.pop_back(); size_t i = x.find_first_not_of(" \t"); x.erase(0, i == x.npos ? x.size() : i); }; trim(n); trim(v); if (!n.empty() && n[0] != '#' && !set(n, v)) say("controls: \"%s = %s\" is not known", n.c_str(), v.c_str()); }
}
const char* kind_name(Kind k) { static const char* const n[KINDS] = { "Controller", "Xbox 360", "Xbox", "DualShock 3", "DualShock 4", "DualSense", "Switch Pro", "Joy-Con pair", "Joy-Con left", "Joy-Con right", "Steam", "Keyboard and mouse" }; return k < KINDS ? n[k] : ""; }
const char* pictures_name(Pictures p) { static const char* const n[PICTURE_SETS] = { "playstation", "xbox", "nintendo", "keyboard" }; return p < PICTURE_SETS ? n[p] : ""; }
}
