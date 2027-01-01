// The thread that owns the devices: controllers through SDL 3 (zlib licence), keyboard and mouse through Windows' raw input. Opening a controller can take more than a second and sending to one may wait for the radio, so nothing of it happens on the game's threads.
#include "input_inner.h"
#include "input_haptics.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <cstdlib>
typedef unsigned __int64 QWORD;                                         // NEXTRAWINPUTBLOCK needs it and no Windows header has it

namespace tmx::input {
static HANDLE thread, wake, ready, silent; static std::atomic<bool> quit, silence, over, closing; static bool sdl, front; static DWORD own_thread;      // over: quiet() was called, nothing goes to a controller any more. front: a window of ours is in front
struct Open { SDL_Gamepad* pad; SDL_JoystickID id; double sent_at, battery_at, flick_at, feel_at, packet_at; Feels feel; uint8_t packet[2 * FEEL_BYTES]; bool touched; uint8_t press_at[2]{}, let_at[2]{}; bool pressed[2]{}; uint16_t low, high; uint32_t rgb_sent; int port_sent; bool moving, fresh; uint8_t was[PAD_CODES]; bool far_out[4]; int16_t lies[4]{}; double lies_since[4]{}; bool lies_told[4]{}, pushed = false; int far_[4]{}, far_told[4]{}; double came_at; bool centred[4]{}, muted = false, let_go[PAD_CODES]{}; float z_was; double z_at; int way; double haptic_at; bool tones, refused; Feeling feeling; float deep = 0, crisp = 0; };      /* deep, crisp: what the game's sounds give to its motors now */   // of this thread only, beside slots[]
static Open open_pads[SLOTS]; static Doubles doubles;                 // doubles: one controller that is seen twice (input_double.h)

static Kind kind_of(SDL_Gamepad* p) {
    if (SDL_GetGamepadVendor(p) == 0x28DE) return SDL_GetGamepadProduct(p) == 0x11FF ? XBOX_360 : STEAM;   // 11FF: the Xbox controller that Steam pretends
    switch (SDL_GetRealGamepadType(p)) {
    case SDL_GAMEPAD_TYPE_XBOX360: return XBOX_360; case SDL_GAMEPAD_TYPE_XBOXONE: return XBOX_ONE; case SDL_GAMEPAD_TYPE_PS3: return DUALSHOCK_3; case SDL_GAMEPAD_TYPE_PS4: return DUALSHOCK_4; case SDL_GAMEPAD_TYPE_PS5: return DUALSENSE;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: return SWITCH_PRO; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return JOYCON_PAIR; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: return JOYCON_LEFT; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: return JOYCON_RIGHT; default: return OTHER_PAD;
    }
}
static void arrive(SDL_JoystickID id) {
    if (over) return;                                                  // to open one sends it something
    for (auto& o : open_pads) if (o.pad && o.id == id) return; int k = 0; while (k < SLOTS && open_pads[k].pad) k++; if (k == SLOTS) { say("controls: more than %d controllers, \"%s\" is left out", SLOTS, SDL_GetGamepadNameForID(id)); return; }
    SDL_Gamepad* p = SDL_OpenGamepad(id); if (!p) { say("controls: \"%s\" does not open: %s", SDL_GetGamepadNameForID(id), SDL_GetError()); return; }
    Slot s; s.there = true; Device& d = s.info; d.id = id; const char* n = SDL_GetGamepadName(p); d.name = n ? n : "Controller"; d.kind = kind_of(p); d.pictures = pictures_of(d.kind); d.steam = SDL_GetGamepadSteamHandle(p) || (SDL_GetGamepadVendor(p) == 0x28DE && SDL_GetGamepadProduct(p) == 0x11FF); d.deck = SDL_GetGamepadVendor(p) == 0x28DE && SDL_GetGamepadProduct(p) == 0x1205; d.port = -1; SDL_PropertiesID q = SDL_GetGamepadProperties(p);
    d.rumble = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false); d.trigger_rumble = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false); d.light = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false); d.adaptive_triggers = d.kind == DUALSENSE;
    d.motion = SDL_GamepadHasSensor(p, SDL_SENSOR_ACCEL); d.pressure = d.kind == DUALSHOCK_3 && SDL_GetNumJoystickAxes(SDL_GetGamepadJoystick(p)) >= 16; d.wireless = SDL_GetGamepadConnectionState(p) == SDL_JOYSTICK_CONNECTION_WIRELESS; d.battery = -1;
    if (d.motion) { SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_ACCEL, true); if (SDL_GamepadHasSensor(p, SDL_SENSOR_GYRO)) SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_GYRO, true); }
    char guid[40]; SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid); const char* serial = SDL_GetGamepadSerial(p); const char* path = SDL_GetGamepadPath(p); s.key = std::string(guid) + "/" + (serial && *serial ? serial : path && *path ? path : "");
    Open o{}; o.pad = p; o.id = id; o.came_at = now(); o.port_sent = -2; o.rgb_sent = 0xFFFFFFFF; o.fresh = true; open_pads[k] = o; int port; { Lock l; slots[k] = s; give_ports(); port = slots[k].info.port; }
    say("controls: %s \"%s\" %04X:%04X, player %d%s%s%s%s", kind_name(d.kind), d.name.c_str(), SDL_GetGamepadVendor(p), SDL_GetGamepadProduct(p), port + 1, d.rumble ? ", vibration" : "", d.motion ? ", motion" : "", d.pressure ? ", pressure" : "", d.light ? ", light" : "");
}
static void leave(SDL_JoystickID id) { for (int k = 0; k < SLOTS; k++) if (open_pads[k].pad && open_pads[k].id == id) { std::string n; { Lock l; n = slots[k].info.name; leaves(k); slots[k] = Slot{}; give_ports(); } SDL_CloseGamepad(open_pads[k].pad); open_pads[k] = Open{}; doubles.plug(k, Doubles::NOBODY); say("controls: \"%s\" is gone", n.c_str()); } }
static void unknown(SDL_JoystickID id) {  // nothing knows this one. If it looks like a controller, take the order of buttons that most of the plain ones have
    if (SDL_IsGamepad(id)) return; SDL_JoystickType t = SDL_GetJoystickTypeForID(id); if (t != SDL_JOYSTICK_TYPE_GAMEPAD && t != SDL_JOYSTICK_TYPE_UNKNOWN) return; SDL_Joystick* j = SDL_OpenJoystick(id); if (!j) return; int axes = SDL_GetNumJoystickAxes(j), buttons = SDL_GetNumJoystickButtons(j), hats = SDL_GetNumJoystickHats(j); const char* n = SDL_GetJoystickName(j); std::string name = n ? n : "?";
    if (axes >= 4 && buttons >= 10 && hats) {
        std::string m = "x:b0,a:b1,b:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,leftstick:b10,rightstick:b11,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,rightx:a2,righty:" + std::string(axes >= 6 ? "a5" : "a3") + ",";
        char guid[40]; SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid); std::string plain = name; std::erase(plain, ','); m = std::string(guid) + "," + plain + "," + m; if (SDL_SetGamepadMapping(id, m.c_str())) say("controls: \"%s\" (%s) is not in the mapping list; its buttons are guessed", name.c_str(), guid);
    } else say("controls: \"%s\" is not a controller the game can use (%d axes, %d buttons)", name.c_str(), axes, buttons); SDL_CloseJoystick(j);
}

// ---- teaching (input_teach.h): all controllers are looked at without any mapping, until one of them has a button pressed; that one is asked
static struct { bool begun = false; struct One { SDL_JoystickID id; SDL_Joystick* j; Lesson::State rest; }; std::vector<One> all; int at = -1; Lesson work; } school;
static Lesson::State raw_state(SDL_Joystick* j) { Lesson::State s; for (int i = 0; i < SDL_GetNumJoystickButtons(j); i++) s.buttons.push_back(SDL_GetJoystickButton(j, i)); for (int i = 0; i < SDL_GetNumJoystickAxes(j); i++) s.axes.push_back(SDL_GetJoystickAxis(j, i)); for (int i = 0; i < SDL_GetNumJoystickHats(j); i++) s.hats.push_back(SDL_GetJoystickHat(j, i)); return s; }
static std::string own_file() { const char* f = host.own_mappings ? host.own_mappings() : nullptr; return f ? f : ""; }
static void keep_mapping(const std::string& line) {  // one line for each kind of controller: the newest
    const std::string file = own_file(); if (file.empty()) return; std::string old, text; if (SDL_IOStream* s = SDL_IOFromFile(file.c_str(), "rb")) { size_t n = 0; if (void* p = SDL_LoadFile_IO(s, &n, true)) { old.assign((char*)p, n); SDL_free(p); } }
    if (old.empty()) text = "# Controllers that were set up in the game's menu, in the form of gamecontrollerdb.txt. This file wins over that one.\n"; for (size_t a = 0; a < old.size();) { size_t b = std::min(old.find('\n', a), old.size()); std::string l = old.substr(a, b - a); if (!l.empty() && l.back() == '\r') l.pop_back(); a = b + 1; if (!l.empty() && l.compare(0, 32, line, 0, 32)) text += l + "\n"; } text += line + "\n";
    if (!SDL_SaveFile(file.c_str(), text.data(), text.size())) say("controls: %s cannot be written: %s", file.c_str(), SDL_GetError());
}
static void teach_step(double t) {
    if (over && !school.begun) return;
    bool on, skip; { Lock l; on = lesson.on; skip = lesson_skips; lesson_skips = false; } if (!on) { if (school.begun) { for (auto& o : school.all) SDL_CloseJoystick(o.j); school = {}; } return; }
    if (!school.begun) { school.begun = true; school.at = -1; }
    int n = 0; if (SDL_JoystickID* ids = SDL_GetJoysticks(&n)) { for (int i = 0; i < n; i++) if (std::none_of(school.all.begin(), school.all.end(), [&](auto& o) { return o.id == ids[i]; })) if (SDL_Joystick* j = SDL_OpenJoystick(ids[i])) school.all.push_back({ ids[i], j, raw_state(j) }); SDL_free(ids); }
    if (school.at < 0) { for (size_t i = 0; i < school.all.size(); i++) if (Lesson::any(school.all[i].rest, raw_state(school.all[i].j))) { school.at = (int)i; const char* c = SDL_GetJoystickName(school.all[i].j); school.work = {}; school.work.begin(school.all[i].rest, t); Lock l; lesson.found = true; lesson.name = c ? c : "?"; lesson.asks = Lesson::ASKS; break; } return; }
    auto& o = school.all[(size_t)school.at]; if (!SDL_JoystickConnected(o.j)) { Lock l; lesson.on = false; lesson.done = true; lesson.answers = 0; return; } if (skip) school.work.skip(t); else school.work.look(raw_state(o.j), t); if (!school.work.over()) { Lock l; lesson.ask = school.work.asks(); return; }
    int answers = school.work.answers(); if (answers >= 4) { char guid[40]; SDL_GUIDToString(SDL_GetJoystickGUIDForID(o.id), guid, sizeof guid); const char* c = SDL_GetJoystickName(o.j); std::string line = school.work.line(guid, c ? c : ""); if (SDL_SetGamepadMapping(o.id, line.c_str())) { say("controls: \"%s\" was taught, %d answers: %s", c ? c : "?", answers, line.c_str()); keep_mapping(line); } else { say("controls: this cannot be a mapping (%s): %s", SDL_GetError(), line.c_str()); answers = 0; } } else answers = 0;
    Lock l; lesson.on = false; lesson.done = true; lesson.answers = answers;
}

static Doubles::Is may_be(Kind k) { return k == XBOX_360 ? Doubles::MAYBE_COPY : k == XBOX_ONE || k == STEAM ? Doubles::NOBODY : Doubles::REAL; }      // no program shows a real Xbox controller a second time: beside one there is a friend
static void look_for_doubles(double t) {
    for (auto& n : doubles.look(t)) { Lock l; if (!slots[n.copy].there || !slots[n.real].there) continue; if (n.one) { if (!twins(n.copy, n.real)) doubles.not_now(n.copy, n.real); } else { say("controls: \"%s\" and \"%s\" are two controllers", slots[n.copy].info.name.c_str(), slots[n.real].info.name.c_str()); apart(n.copy); give_ports(); } }
}
// For the log: who gives a direction. The first real push of each controller, and a stick that nobody touches and that still does not lie in the middle: the usual reason when a menu or a player moves alone
static void watch(Open& o, const Device& info, const int16_t* a, double t) {
    static const char *const kStick[2] = { "left", "right" }, *const kWay[4] = { "to the left", "to the right", "up", "down" };
    for (int i = 0; i < 4; i++) {
        const int far_now = std::abs((int)a[i]) * 100 / 32767; if (far_now > o.far_[i]) o.far_[i] = far_now; else if (far_now < 20 && o.far_[i] > 60 && o.far_[i] > o.far_told[i] + 2) { o.far_told[i] = o.far_[i]; say("controls: \"%s\": the %s stick came as far as %d %% %s", info.name.c_str(), kStick[i >> 1], o.far_[i], i & 1 ? "up or down" : "sideways"); }      // a stick that never comes near 100 turns slowly in games that go fast only at the end of the way
        const int m = std::abs((int)a[i]), way = (i & 1) * 2 + (a[i] > 0); if (m > 20000 && !o.pushed) { o.pushed = true; say("controls: the first direction from \"%s\", %s stick %s", info.name.c_str(), kStick[i >> 1], kWay[way]); }
        if (m < 1300 || m > 20000 || std::abs(a[i] - o.lies[i]) > 650) { o.lies[i] = a[i]; o.lies_since[i] = t; if (m < 800) o.lies_told[i] = false; continue; }
        if (!o.lies_told[i] && t - o.lies_since[i] > 3) { o.lies_told[i] = true; int zone; { Lock l; zone = config.dead_zone; } say("controls: \"%s\": the %s stick lies %d %% %s without moving, %s", info.name.c_str(), kStick[i >> 1], m * 100 / 32767, kWay[way], m * 100 > zone * 32767 ? "more than the dead zone: the game may take it for a push" : "inside the dead zone"); }
    }
}
static void take(int k, double t) {  // what the controller does now
    Open& o = open_pads[k]; uint8_t v[PAD_CODES]{}; int16_t a[4]; float acc[3]{}, gyr[3]{}; bool motion = false; int zone, port; bool labels; Device info; { Lock l; info = slots[k].info; zone = config.trigger_zone; labels = config.nintendo_labels; port = info.port; } (void)port;
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT && i < 32; i++) v[i] = SDL_GetGamepadButton(o.pad, (SDL_GamepadButton)i) ? 255 : 0;
    for (int i = 0; i < 2; i++) { int x = SDL_GetGamepadAxis(o.pad, i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER) * 255 / 32767; const int at = std::max<int>(zone, o.pressed[i] ? o.let_at[i] : o.press_at[i]); o.pressed[i] = x * 100 > at * 255; v[32 + i] = (uint8_t)(o.pressed[i] ? std::min(x, 255) : 0); }
    if (info.pressure) { static const uint8_t kOrder[10] = { 0, 1, 2, 3, 9, 10, 11, 12, 13, 14 }; SDL_Joystick* j = SDL_GetGamepadJoystick(o.pad); for (int i = 0; i < 10; i++) if (v[kOrder[i]]) v[kOrder[i]] = (uint8_t)std::max(1, (SDL_GetJoystickAxis(j, 6 + i) + 32768) >> 8); }   // SDL adds the pressures of a DualShock 3 behind the six axes
    if (labels && info.pictures == NINTENDO) { std::swap(v[0], v[1]); std::swap(v[2], v[3]); }
    for (int i = 0; i < 4; i++) a[i] = SDL_GetGamepadAxis(o.pad, (SDL_GamepadAxis)i);
    // A stick counts from the moment when it was in its middle once. What rests at its stop from the beginning is no thumb: a wheel, a pedal, a throttle, a made-up controller of another program whose axis nobody serves (a tester's player walked to the left by itself, 26 December 2026)
    for (int i = 0; i < 4; i++) if (!o.centred[i]) { if (std::abs((int)a[i]) < 11000) { if (a[i] || t - o.came_at > 0.1) o.centred[i] = true; } else { if (!o.muted) { o.muted = true; say("controls: \"%s\" rests with its %s stick at %d %% (%s): this does not count until it was in the middle once", info.name.c_str(), i < 2 ? "left" : "right", a[i] * 100 / 32767, i & 1 ? "up and down" : "sideways"); } a[i] = 0; } }
    // The same for its buttons: one that is down from the beginning counts when it was up once. A trigger is up below 160 of 255: a worn one may rest far from 0. And a plain 0 in the first tenth of a second says nothing: the device has not reported yet
    for (int i = 0; i < PAD_CODES; i++) if (!o.let_go[i]) { if (v[i] < (i >= 32 ? 160 : 1)) { if (v[i] || t - o.came_at > 0.1) o.let_go[i] = true; } else { if (o.fresh) say("controls: \"%s\" comes with %s held down: this does not count until it was let go", info.name.c_str(), key_name(PAD_CODE + i).c_str()); v[i] = 0; } }
    watch(o, info, a, t);
    if (info.motion) { motion = SDL_GetGamepadSensorData(o.pad, SDL_SENSOR_ACCEL, acc, 3) && (acc[0] || acc[1] || acc[2]); SDL_GetGamepadSensorData(o.pad, SDL_SENSOR_GYRO, gyr, 3); }
    bool act = false; int down = 0; if (o.fresh) { doubles.plug(k, may_be(info.kind)); o.fresh = false; } doubles.sticks(k, a); for (int i = 0; i < PAD_CODES; i++) { bool is = i >= 32 ? v[i] > 100 : v[i] > 0; if (is && !o.was[i]) { act = true; if (!down) down = PAD_CODE + i; } if (is != (bool)o.was[i] && i < 15 && i != SDL_GAMEPAD_BUTTON_GUIDE) doubles.edge(k, labels && info.pictures == NINTENDO && i < 4 ? i ^ 1 : i, is, t); o.was[i] = is; }
    for (int i = 0; i < 4; i++) { int m = std::abs((int)a[i]); if (!o.far_out[i] && m > 20000) { act = true; o.far_out[i] = true; } else if (m < 11000) o.far_out[i] = false; }
    // a flick forward: the front goes down fast (a turn around x, minus is down), or for a DualShock 3, which only measures pushes, a sudden push along z either way
    bool flick = false; if (motion && t - o.flick_at > 0.5) { if (gyr[0] || gyr[1] || gyr[2]) flick = gyr[0] < -5; else if (t - o.z_at > 0.015) { flick = o.z_at > 0 && std::fabs(acc[2] - o.z_was) > 6; o.z_was = acc[2]; o.z_at = t; } if (flick) o.flick_at = t; }
    Lock l; Slot& s = slots[k]; if (lesson.on) return; if (s.info.twin) act = false; if (capturing) { if (down && !captured_code) captured_code = down; } else for (int i = 0; i < PAD_CODES; i++) if (v[i] > s.value[i]) { s.peak[i] = std::max(s.peak[i], v[i]); s.seen[i] = std::max(s.seen[i], v[i]); } memcpy(s.value, v, sizeof v); memcpy(s.axis, a, sizeof a); if (motion) { memcpy(s.accel, acc, sizeof acc); memcpy(s.gyro, gyr, sizeof gyr); s.motion_seen = true; } if (flick) s.flick = true; if (act) used(k, t);
}
// Real haptics (haptics.h). Which way there is for this controller: 0 none, 1 the coils of a DualSense on its cable, 2 the tones of a Switch controller
static std::atomic<bool> pretends{ false };                           // a test has made up a controller: the coils of a real one on this PC are none of its business
static bool one_wired;                                                 // exactly one DualSense hangs on a cable, looked at before each round: with a second one nobody knows whose sound output it is, so both keep their motors
// A test never shakes, clicks or pushes in anybody's hands, whatever its script has forgotten (the person the port is for, 27 December 2026: the Steam Deck lies beside them while it is tested). Players never have these variables. TMX_FEEL=1: a test that is about just that
static const bool hands_off = [] { auto there = [](const char* n) { const char* e = getenv(n); return e && *e; }; const char* f = getenv("TMX_FEEL"); return (there("TMX_SECONDS") || there("TMX_PRESS") || there("TMX_TAPE")) && !(f && *f == '1'); }();
static int way_of(const Device& i, int how) { if (!how || i.port < 0 || i.twin) return 0; if (i.kind == DUALSENSE) return !i.wireless && one_wired && line_there() ? 1 : 0; return i.kind == SWITCH_PRO || i.kind == JOYCON_PAIR || i.kind == JOYCON_LEFT || i.kind == JOYCON_RIGHT ? 2 : 0; }
static void haptic(int k, double t) {
    if (hands_off) return;
    int port; { Lock l; port = slots[k].info.port; } const bool keys = port >= 0 && keys_play((uint32_t)port);      // who plays with the keyboard and the mouse does not get everything on a controller that lies on the desk
    Open& o = open_pads[k]; Device info; int how, strength; uint8_t small, large; bool still; { Lock l; const Slot& s = slots[k]; info = s.info; how = config.haptics; strength = config.haptics_strength; small = s.small; large = s.large; still = over || !front || paused_by_us || lesson.on || !s.there || keys; }
    const int way = o.refused && info.kind != DUALSENSE ? 0 : way_of(info, how); if (way != o.way) { if (o.way == 2 && !way) { Uint8 p[HD_PACKET]; Feeling::Tones none[2]{}; hd_packet(none, p); SDL_SendGamepadEffect(o.pad, p, sizeof p); } o.way = way; o.feeling.quiet(); if (way == 1) { std::lock_guard g(line.lock); line.feeling.quiet(); } Lock l; slots[k].fresh = true; }      // the motors begin or end now
    if (!way) {                                                         // only motors: the deep part of the game's sounds for the heavy one, the crisp part for the light one
        if (t - o.haptic_at < (info.wireless ? 0.025 : 0.012)) return; const float dt = (float)std::min(t - o.haptic_at, .1); o.haptic_at = t; Feeling::Tones f[2]{}; if (still || how != (int)Haptics::FULL || info.port < 0 || info.twin) o.feeling.quiet(); else { Happens h; if (host.happens) host.happens((uint32_t)info.port, h); o.feeling.happens(h); o.feeling.felt.of((uint32_t)info.port); o.feeling.tones(f, dt, Haptics::FULL, 1); }      // the game's own motors go their usual way (give)
        auto up = [&](float x) { x = std::min(x * strength / 100.f, 1.f); return x < .04f ? 0.f : .16f + .84f * x; }; const float d = up(std::max(f[0].low, f[1].low)), c = up(std::max(f[0].high, f[1].high)); if (std::fabs(d - o.deep) > .03f || std::fabs(c - o.crisp) > .03f || (!d && o.deep) || (!c && o.crisp)) { o.deep = d; o.crisp = c; Lock l; slots[k].fresh = true; } return;      // a motor does not turn below about a sixth
    }
    if (o.deep || o.crisp) o.deep = o.crisp = 0; if (t - o.haptic_at < (way == 2 ? 0.03 : 0.008)) return; const float dt = (float)std::min(t - o.haptic_at, .1); o.haptic_at = t; Happens h; if (!still && how == (int)Haptics::FULL && host.happens) host.happens((uint32_t)info.port, h);
    static uint32_t fired[SLOTS]; static double next[SLOTS]; if (h.left_fires > 0) { bool held = false; { Lock l; for (int c : config.pad[L2]) held |= c >= PAD_CODE && c < PAD_CODE + PAD_CODES && slots[k].value[c - PAD_CODE] > 76; } if (held && t >= next[k]) fired[k]++, next[k] = t + 1 / h.left_fires; } h.shots += fired[k];      // the counter goes on in a menu too: a counter that jumps would be a shot
    auto tell = [&](Feeling& f) { f.felt.of((uint32_t)info.port); if (still) f.quiet(); else f.motors(small, large), f.happens(h); };
    if (way == 1) { std::lock_guard l(line.lock); line.how = (Haptics)how; line.strength = strength / 100.f; tell(line.feeling); return; }
    tell(o.feeling); Feeling::Tones two[2]{}; if (!still) o.feeling.tones(two, dt, (Haptics)how, strength / 100.f); Uint8 p[HD_PACKET]; hd_packet(two, p); const bool moves = !hd_rests(p); if ((moves || o.tones) && !over && !SDL_SendGamepadEffect(o.pad, p, sizeof p)) { o.refused = true; say("haptics: \"%s\" does not take them (%s), its motors are used", info.name.c_str(), SDL_GetError()); } o.tones = moves;
}
// One DualSense on a cable that plays: its sound output is asked for. Two of them: input_haptics.cpp says so and leaves them alone
static void haptic_line() { int wired = 0, mine = 0; bool wanted; { Lock l; wanted = config.haptics && !over && !hands_off; for (auto& s : slots) if (s.there && s.info.kind == DUALSENSE && !s.info.wireless && !s.info.twin) wired++, mine += s.info.port >= 0; } one_wired = wired == 1; line_want(wanted && one_wired && mine && !pretends); }
static void give(int k, double t) {  // motors, light
    Open& o = open_pads[k]; uint8_t small, large; uint32_t rgb; int port, strength, motors, colour; Device info; { Lock l; Slot& s = slots[k]; bool renew = o.moving && t - o.sent_at > 0.5; if (over || (!s.fresh && !renew)) return; s.fresh = false; info = s.info; small = s.small; large = s.large; rgb = s.rgb; port = info.port; strength = config.rumble; motors = config.trigger_motors; colour = config.light; }
    if (port < 0 || o.way || hands_off) small = large = 0; auto low = (Uint16)(large * 257 * strength / 100), high = (Uint16)(small ? 65535 * strength / 100 : 0); if (port >= 0 && !o.way && !hands_off) low = std::max(low, (Uint16)(o.deep * 65535)), high = std::max(high, (Uint16)(o.crisp * 65535));   // left motor heavy and slow, right one light and fast, as on the console
    bool moving = low || high; if (moving || o.moving) { SDL_RumbleGamepad(o.pad, low, high, moving ? 1000 : 0); if (info.trigger_rumble) SDL_RumbleGamepadTriggers(o.pad, motors ? low : 0, motors ? low : 0, moving && motors ? 1000 : 0); o.sent_at = t; } o.moving = moving; o.low = low; o.high = high;   // one second at most without us
    if (port != o.port_sent) { SDL_SetGamepadPlayerIndex(o.pad, port); o.port_sent = port; }
    if (info.light) { static const uint32_t kPlayer[4] = { 0x000040, 0x400000, 0x004000, 0x200020 }, kColour[8] = { 0, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFC000, 0xFF4000, 0x8000FF, 0xFFFFFF }; uint32_t c = rgb != 0xFFFFFFFF ? rgb : colour >= 0 ? kColour[colour & 7] : kPlayer[std::max(port, 0) & 3]; if (c != o.rgb_sent) { SDL_SetGamepadLED(o.pad, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c); o.rgb_sent = c; } }
    if (t - o.battery_at > 10) { o.battery_at = t; int b = -1; SDL_GetGamepadPowerInfo(o.pad, &b); Lock l; slots[k].info.battery = b; }
}

static void feel(int k, double t) {                                   // the triggers of a DualSense (input_triggers.h). Sent when something changes, and not too often: by radio every packet takes its time
    Open& o = open_pads[k]; Device info; int strength; uint32_t job[2] = {}; { Lock l; const Slot& s = slots[k]; if (hands_off || !s.there || !s.info.adaptive_triggers) return; info = s.info; strength = !front || s.info.port < 0 || s.info.twin || paused_by_us || lesson.on ? 0 : config.adaptive;
        for (int side = 0; side < 2; side++) for (int i = 0; i < 16; i++) for (int c : config.pad[i]) if (c == PAD_L2 + side) job[side] |= 1u << i; }      // the player may have given the triggers other jobs: then those are felt there, and nothing of L2 or R2
    if (!strength && !o.touched) { memset(o.press_at, 0, 2); memset(o.let_at, 0, 2); return; } if (!strength || !host.triggers) o.feel = {}; else if (t - o.feel_at >= 0.01) { o.feel_at = t; o.feel = {}; host.triggers((uint32_t)info.port, o.feel); }
    uint8_t b[2 * FEEL_BYTES]; for (int side = 0; side < 2; side++) { Feel f; for (int i = 0; i < 16 && f.kind == Feel::LOOSE; i++) if (job[side] >> i & 1) f = i == L2 ? o.feel.left : i == R2 ? o.feel.right : o.feel.other[i]; feel_bytes(f, strength, b + side * FEEL_BYTES); const bool waits = f.counts && strength && f.kind != Feel::LOOSE; o.press_at[side] = (uint8_t)(waits ? (f.kind == Feel::SHOT ? std::min<int>(f.to, 8) : std::min<int>(f.from, 8)) * 10 : 0); o.let_at[side] = (uint8_t)(waits ? std::max(0, std::min<int>(f.from, 8) * 10 - 5) : 0); }
    if (o.touched ? !memcmp(b, o.packet, sizeof b) : b[0] == 0x05 && b[FEEL_BYTES] == 0x05) return; if (t - o.packet_at < (info.wireless ? 0.04 : 0.025)) return;      // a trigger that was never touched stays untouched
    Uint8 e[PACKET]; trigger_packet(b, b + FEEL_BYTES, o.low, o.high, SDL_GetGamepadFirmwareVersion(o.pad), e); if (over) return; o.packet_at = t; if (SDL_SendGamepadEffect(o.pad, e, sizeof e)) { memcpy(o.packet, b, sizeof b); o.touched = true; }
}
// The last thing that the controllers hear: motors off, triggers loose. Takes no lock of ours, because a thread that fails may hold it, so that any thread may call it. SDL sends from a queue of its own, one packet after the other with 10 ms
// between them, and what is still in it when the program is killed is lost: so the queue gets its time, and with `close` SDL_CloseGamepad waits for the rest of it too
static void last_word(bool close) {
    int sent = 0; line_want(false); for (int k = 0; k < SLOTS; k++) if (open_pads[k].way == 2 && open_pads[k].pad) { Uint8 p[HD_PACKET]; Feeling::Tones none[2]{}; hd_packet(none, p); SDL_SendGamepadEffect(open_pads[k].pad, p, sizeof p); sent++; }
    for (auto& o : open_pads) if (o.pad) {
        if (o.moving || o.low || o.high) { SDL_RumbleGamepad(o.pad, 0, 0, 0); SDL_RumbleGamepadTriggers(o.pad, 0, 0, 0); o.moving = false; o.low = o.high = 0; sent += 2; }
        if (o.touched) { uint8_t b[2 * FEEL_BYTES]; for (int side = 0; side < 2; side++) feel_bytes({}, 0, b + side * FEEL_BYTES); if (memcmp(b, o.packet, sizeof b)) { Uint8 e[PACKET]; trigger_packet(b, b + FEEL_BYTES, 0, 0, SDL_GetGamepadFirmwareVersion(o.pad), e); for (int i = 0; i < 3; i++) { sent++; if (SDL_SendGamepadEffect(o.pad, e, sizeof e)) { memcpy(o.packet, b, sizeof b); break; } SDL_Delay(5); } } }
    }
    if (sent) SDL_Delay((Uint32)std::min(10 + 12 * sent, 150)); if (close) for (auto& o : open_pads) if (SDL_Gamepad* p = o.pad) { o = Open{}; SDL_CloseGamepad(p); }
}

// ---- keyboard and mouse. Only while a window of ours is in front; otherwise they are not even registered
static void raw(const RAWINPUT& r);
// What arrives between raw_read() and the loop that takes the window's messages comes here. Until 26 December 2026 it was thrown away: 1 of 200 presses and releases, and a key whose release was lost stayed down
static LRESULT CALLBACK window(HWND w, UINT m, WPARAM a, LPARAM b) {
#ifdef _WIN32
    if (m == WM_INPUT) { alignas(8) BYTE x[1024]; UINT n = sizeof x; if (GetRawInputData((HRAWINPUT)b, RID_INPUT, x, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1) raw(*(const RAWINPUT*)x); }
#endif
    return DefWindowProcW(w, m, a, b);
}
static void raw(const RAWINPUT& r) {
    if (r.header.dwType == RIM_TYPEKEYBOARD) {
        const RAWKEYBOARD& k = r.data.keyboard; int v = k.VKey; bool e0 = k.Flags & RI_KEY_E0, up = k.Flags & RI_KEY_BREAK; if (v == 0 || v >= 255) return;   // 255: half of a longer code
        if (v == VK_SHIFT) v = k.MakeCode == 0x36 ? VK_RSHIFT : VK_LSHIFT; else if (v == VK_CONTROL) v = e0 ? VK_RCONTROL : VK_LCONTROL; else if (v == VK_MENU) v = e0 ? VK_RMENU : VK_LMENU; else if (v == VK_RETURN && e0) v = NUMPAD_ENTER;
        else if (!e0) { static const uint8_t kPad[][2] = { { VK_INSERT, 0 }, { VK_END, 1 }, { VK_DOWN, 2 }, { VK_NEXT, 3 }, { VK_LEFT, 4 }, { VK_CLEAR, 5 }, { VK_RIGHT, 6 }, { VK_HOME, 7 }, { VK_UP, 8 }, { VK_PRIOR, 9 } }; for (auto& x : kPad) if (v == x[0]) { v = VK_NUMPAD0 + x[1]; break; } if (v == VK_DELETE) v = VK_DECIMAL; }   // the number block, with or without Num Lock
        feed_key(v, !up); return;
    }
    if (r.header.dwType != RIM_TYPEMOUSE) return; const RAWMOUSE& m = r.data.mouse; USHORT f = m.usButtonFlags;
    static const struct { USHORT down, up; int code; } kButtons[] = { { RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, VK_LBUTTON }, { RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, VK_RBUTTON }, { RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, VK_MBUTTON }, { RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, VK_XBUTTON1 }, { RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, VK_XBUTTON2 } };
    for (auto& b : kButtons) { if (f & b.down) feed_key(b.code, true); if (f & b.up) feed_key(b.code, false); }
    if (f & RI_MOUSE_WHEEL) { static int rest; rest += (SHORT)m.usButtonData; if (int n = rest / WHEEL_DELTA) { rest -= n * WHEEL_DELTA; feed_wheel(n); } }
    int dx = m.lLastX, dy = m.lLastY; if (m.usFlags & MOUSE_MOVE_ABSOLUTE) { static int ax, ay; static bool has; int x = dx * GetSystemMetrics(SM_CXVIRTUALSCREEN) / 65535, y = dy * GetSystemMetrics(SM_CYVIRTUALSCREEN) / 65535; dx = has ? x - ax : 0; dy = has ? y - ay : 0; ax = x; ay = y; has = true; } if (dx || dy) feed_mouse(dx, dy);   // absolute: remote desktops
}
static void raw_read() {  // all that has come since the last time in one go, so a fast mouse costs little
    alignas(8) static BYTE b[16384]; for (;;) { UINT size = sizeof b, n = GetRawInputBuffer((RAWINPUT*)b, &size, sizeof(RAWINPUTHEADER)); if (!n || n == (UINT)-1) break; auto* r = (RAWINPUT*)b; for (UINT i = 0; i < n; i++, r = NEXTRAWINPUTBLOCK(r)) raw(*r); }
}
// A key whose release never came: the lock screen, a program with more rights in front, a keyboard that was pulled out. Windows knows better: when it had said "down" for this key and says "up" for a tenth of a second now, it is let go.
// A key of which Windows never said "down" (another program swallows it and sends its own) is left alone
#ifdef _WIN32
bool (*windows_says)(int) = [](int c) { return (GetAsyncKeyState(c == NUMPAD_ENTER ? VK_RETURN : c) & 0x8000) != 0; };
#endif
void lost_releases(double t) {
#ifdef _WIN32
    static double next, up_since[CODES_KEYS]; static bool agreed[CODES_KEYS]; if (t < next) return; next = t + 0.03; Lock l;
    for (int c = 1; c < CODES_KEYS && c < 255; c++) { if (!keys.down[c]) { agreed[c] = false; up_since[c] = 0; continue; } if (windows_says(c)) { agreed[c] = true; up_since[c] = 0; continue; } if (!agreed[c]) continue; if (!up_since[c]) up_since[c] = t; else if (t - up_since[c] > 0.1) { keys.down[c] = false; agreed[c] = false; static int told; if (told++ < 10) say("controls: the release of key %d never came; it is let go", c); } }
#else
    (void)t;
#endif
}
static void raw_on(HWND w, bool on) { RAWINPUTDEVICE d[2] = { { 1, 6, (DWORD)(on ? RIDEV_INPUTSINK : RIDEV_REMOVE), on ? w : nullptr }, { 1, 2, (DWORD)(on ? RIDEV_INPUTSINK : RIDEV_REMOVE), on ? w : nullptr } }; if (!RegisterRawInputDevices(d, 2, sizeof d[0]) && on) say("controls: no raw keyboard and mouse, error %lu", GetLastError()); }
static void clip(bool on) {  // the pointer stays in the window while the mouse steers
    static bool is; static double next; double t = now(); if (!on) { if (is) ClipCursor(nullptr); is = false; return; } if (is && t < next) return; next = t + 0.25; HWND w = GetForegroundWindow(); RECT r; POINT p{}; if (w && GetClientRect(w, &r) && ClientToScreen(w, &p)) { OffsetRect(&r, p.x, p.y); if (r.right > r.left && ClipCursor(&r)) is = true; }
}

static DWORD WINAPI run(void*) {
    own_thread = GetCurrentThreadId();
    SetThreadDescription(GetCurrentThread(), L"controllers"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);   // short work that must not wait behind the game's threads
    WNDCLASSW c{}; c.lpfnWndProc = window; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"tmx_input"; RegisterClassW(&c); HWND w = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
    // The DualShock 3 needs a driver on Windows. SDL can talk to Sony's own (sixaxis.sys, and DsHidMini when it plays that one) or to one that passes everything on; which of them is installed says the registry
    int ps3; { Lock l; ps3 = config.ps3_driver; } auto installed = [](const wchar_t* n) {
#ifdef _WIN32
        for (std::wstring p : { L"SYSTEM\\CurrentControlSet\\Services\\", L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\WUDF\\Services\\" }) if (HKEY k; !RegOpenKeyExW(HKEY_LOCAL_MACHINE, (p + n).c_str(), 0, KEY_READ, &k)) { RegCloseKey(k); return true; }
#endif
        (void)n; return false; }; const bool sony = ps3 == 1 || (ps3 == 2 && (installed(L"sixaxis") || !installed(L"dshidmini"))); double begin = now();
    SDL_SetHintWithPriority(SDL_HINT_TIMER_RESOLUTION, "0", SDL_HINT_OVERRIDE); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); SDL_SetHint(sony ? SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER : SDL_HINT_JOYSTICK_HIDAPI_PS3, "1");
    sdl = SDL_InitSubSystem(SDL_INIT_GAMEPAD); if (!sdl) say("controls: SDL does not start (%s), only keyboard and mouse", SDL_GetError());
    else { wchar_t p[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH); while (n && p[n - 1] != '\\') n--; std::wstring f(p, n); f += L"gamecontrollerdb.txt"; if (const wchar_t* x = _wgetenv(L"TMX_CONTROLLERS")) f = x; char u[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, f.c_str(), -1, u, sizeof u, nullptr, nullptr); int m = GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES ? -1 : SDL_AddGamepadMappingsFromFile(u); if (std::string own = own_file(); !own.empty()) if (int k = SDL_AddGamepadMappingsFromFile(own.c_str()); k > 0) say("controls: %d of this player's own", k);
        say("controls: SDL %d.%d.%d ready after %.0f ms, %s%d more mappings", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION, (now() - begin) * 1000, m < 0 ? "no gamecontrollerdb.txt, " : "", std::max(m, 0)); }
    SetEvent(ready); HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); bool listening = false; double front_at = -1; front = false; line_record();
    while (!quit) {
        double t = now(); int poll; bool wanted; { Lock l; poll = config.poll; wanted = config.keyboard_port >= 0 || host.menu; }
        if (t - front_at > 0.03) { front_at = t; front = in_front(); DWORD who = 0; GetWindowThreadProcessId(GetForegroundWindow(), &who); if (bool want = front && wanted && who == GetCurrentProcessId(); want != listening) { listening = !listening; raw_on(w, listening); if (!listening) release_keys(); } clip(front && listening && holds_pointer()); }
        if (listening) { raw_read(); MSG m; while (PeekMessageW(&m, w, 0, 0, PM_REMOVE)) DispatchMessageW(&m); lost_releases(t); }
        { static uint32_t told; uint32_t is; { Lock l; is = lost_now; } if (uint32_t news = is ^ told) { told = is; if (host.lost) for (uint32_t p = 0; p < PORTS; p++) if (news >> p & 1) host.lost(p, is >> p & 1); } }
        if (sdl) {
            players_are(host.players ? host.players() : 0); SDL_Event e; while (SDL_PollEvent(&e)) { if (e.type == SDL_EVENT_GAMEPAD_ADDED) arrive(e.gdevice.which); else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) leave(e.gdevice.which); else if (e.type == SDL_EVENT_JOYSTICK_ADDED) unknown(e.jdevice.which); }
            teach_step(now()); if (silence.exchange(false)) { last_word(closing); SetEvent(silent); } t = now(); haptic_line(); for (int k = 0; k < SLOTS; k++) if (open_pads[k].pad) { take(k, t); haptic(k, t); give(k, t); feel(k, t); } look_for_doubles(t);
        } else if (silence.exchange(false)) SetEvent(silent);
        bool any = false; for (auto& o : open_pads) any |= o.pad != nullptr; { Lock l; any |= lesson.on; } int wait = any || listening ? poll : 100; HANDLE h[2] = { wake, timer }; LARGE_INTEGER due; due.QuadPart = -10000ll * wait; if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForMultipleObjects(2, h, FALSE, 200); else WaitForSingleObject(wake, (DWORD)wait);
    }
    clip(false); if (listening) raw_on(w, false); { Lock l; lesson.on = false; } if (sdl) teach_step(now()); if (sdl) last_word(true); line_stop(); if (sdl) SDL_QuitSubSystem(SDL_INIT_GAMEPAD); sdl = false; if (timer) CloseHandle(timer); DestroyWindow(w); return 0;
}
bool devices_start() { if (thread) return true; if (!wake) { wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); silent = CreateEventW(nullptr, FALSE, FALSE, nullptr); ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); } ResetEvent(ready); quit = false; thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr); return thread != nullptr; }
void devices_stop() { if (!thread) return; quit = true; SetEvent(wake); WaitForSingleObject(thread, 5000); CloseHandle(thread); thread = nullptr; }
void devices_wake() { if (wake) SetEvent(wake); }
// For good. When the devices' thread does not answer (it waits for a lock that the failing thread holds, or it is the failing one itself), a thread that takes no lock of ours does it. Never longer than 0.8 s
void quiet(bool close) {
    if (!thread) return; over = true; if (close) closing = true; if (GetCurrentThreadId() != own_thread) { ResetEvent(silent); silence = true; SetEvent(wake); if (WaitForSingleObject(silent, 400) == WAIT_OBJECT_0) return; silence = false; }
    if (HANDLE h = sdl ? CreateThread(nullptr, 0, [](void* c) -> DWORD { last_word(c != nullptr); return 0; }, close ? (void*)1 : nullptr, 0, nullptr) : nullptr) { WaitForSingleObject(h, 400); CloseHandle(h); }
}
void pretend_quiet_never() { over = closing = false; }
static bool wait_ready() { return thread && WaitForSingleObject(ready, 20000) == WAIT_OBJECT_0 && sdl; }
bool add_mappings(const std::string& text) { if (!wait_ready()) return false; SDL_IOStream* s = SDL_IOFromConstMem(text.data(), text.size()); return s && SDL_AddGamepadMappingsFromIO(s, true) >= 0; }

// ---- pretended controllers: SDL's virtual joysticks, so everything from SDL on is the same as with a real one
struct Virtual { SDL_JoystickID id; SDL_Joystick* j; bool plain; SRWLOCK lock = SRWLOCK_INIT; Feedback back{}; };
static std::vector<Virtual*> virtuals; static SRWLOCK virtuals_lock = SRWLOCK_INIT;
static Virtual* find(uint32_t id) { AcquireSRWLockShared(&virtuals_lock); Virtual* r = nullptr; for (auto* v : virtuals) if (v->id == id) r = v; ReleaseSRWLockShared(&virtuals_lock); return r; }
template <class F> static bool SDLCALL note(void* u, F f) { auto* v = (Virtual*)u; AcquireSRWLockExclusive(&v->lock); f(v->back); ReleaseSRWLockExclusive(&v->lock); return true; }
uint32_t pretend(Kind k, const char* name, uint16_t vendor, uint16_t product) {
    pretends = true;
    static const uint16_t kIds[KINDS][2] = { { 0x0079, 0x0006 }, { 0x045E, 0x028E }, { 0x045E, 0x0B12 }, { 0x054C, 0x0268 }, { 0x054C, 0x09CC }, { 0x054C, 0x0CE6 }, { 0x057E, 0x2009 }, { 0x057E, 0x2008 }, { 0x057E, 0x2006 }, { 0x057E, 0x2007 }, { 0x28DE, 0x1205 }, {} };
    if (k >= KEYS || !wait_ready()) return 0; auto* v = new Virtual{}; v->plain = k == OTHER_PAD; v->back.player = -1; bool sony = k == DUALSHOCK_3 || k == DUALSHOCK_4 || k == DUALSENSE, nintendo = k == SWITCH_PRO || k == JOYCON_PAIR;
    SDL_VirtualJoystickSensorDesc sensors[2] = { { SDL_SENSOR_ACCEL, 100 }, { SDL_SENSOR_GYRO, 100 } }; SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = (Uint16)(v->plain ? SDL_JOYSTICK_TYPE_UNKNOWN : SDL_JOYSTICK_TYPE_GAMEPAD); d.vendor_id = vendor ? vendor : kIds[k][0]; d.product_id = product ? product : kIds[k][1]; d.name = name ? name : kind_name(k); d.userdata = v;
    d.naxes = (Uint16)(v->plain ? 4 : k == DUALSHOCK_3 ? 16 : 6); d.nbuttons = (Uint16)(v->plain ? 13 : SDL_GAMEPAD_BUTTON_COUNT); d.nhats = v->plain ? 1 : 0; if (!v->plain) { d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1; d.axis_mask = 0x3F; } if (sony || nintendo) { d.sensors = sensors; d.nsensors = k == DUALSHOCK_3 ? 1 : 2; }
    if (!v->plain) d.Rumble = [](void* u, Uint16 a, Uint16 b) { return note(u, [&](Feedback& f) { f.low = a; f.high = b; f.count++; }); };
    if (k == XBOX_ONE) d.RumbleTriggers = [](void* u, Uint16 a, Uint16 b) { return note(u, [&](Feedback& f) { f.left_trigger = a; f.right_trigger = b; }); };
    if (k == DUALSHOCK_4 || k == DUALSENSE) d.SetLED = [](void* u, Uint8 r, Uint8 g, Uint8 b) { return note(u, [&](Feedback& f) { f.rgb = (uint32_t)(r << 16 | g << 8 | b); }); };
    if (k == DUALSENSE || k == SWITCH_PRO) d.SendEffect = [](void* u, const void* p, int n) { return note(u, [&](Feedback& f) { f.effect.assign((const uint8_t*)p, (const uint8_t*)p + n); f.effects++; }); };
    d.SetPlayerIndex = [](void* u, int n) { note(u, [&](Feedback& f) { f.player = n; }); }; if (d.sensors) d.SetSensorsEnabled = [](void*, bool) { return true; };
    SDL_LockJoysticks(); v->id = SDL_AttachVirtualJoystick(&d); if (v->id) { v->j = SDL_OpenJoystick(v->id); if (!v->plain) for (int i = 4; i < d.naxes; i++) SDL_SetJoystickVirtualAxis(v->j, i, -32768); } SDL_UnlockJoysticks(); if (!v->id) { say("controls: no pretended controller: %s", SDL_GetError()); delete v; return 0; }
    AcquireSRWLockExclusive(&virtuals_lock); virtuals.push_back(v); ReleaseSRWLockExclusive(&virtuals_lock); devices_wake(); return v->id;
}
void pretend_button(uint32_t id, int code, uint8_t value) {
    Virtual* v = find(id); if (!v) return; if (code >= PAD_L2) { SDL_SetJoystickVirtualAxis(v->j, code - PAD_L2 + 4, (Sint16)(value * 257 - 32768)); return; } int b = code - PAD_CODE;
    static const int8_t kPressure[15] = { 0, 1, 2, 3, -1, -1, -1, -1, -1, 4, 5, 6, 7, 8, 9 }; if (b < 15 && kPressure[b] >= 0 && SDL_GetNumJoystickAxes(v->j) == 16) SDL_SetJoystickVirtualAxis(v->j, 6 + kPressure[b], (Sint16)(value * 257 - 32768)); SDL_SetJoystickVirtualButton(v->j, b, value > 0);
}
void pretend_stick(uint32_t id, int axis, int value) { if (Virtual* v = find(id)) SDL_SetJoystickVirtualAxis(v->j, axis, (Sint16)std::clamp(value, -32768, 32767)); }
void pretend_motion(uint32_t id, float ax, float ay, float az, float gx, float gy, float gz) { if (Virtual* v = find(id)) { float a[3] = { ax, ay, az }, b[3] = { gx, gy, gz }; SDL_SendJoystickVirtualSensorData(v->j, SDL_SENSOR_ACCEL, SDL_GetTicksNS(), a, 3); SDL_SendJoystickVirtualSensorData(v->j, SDL_SENSOR_GYRO, SDL_GetTicksNS(), b, 3); } }
void pretend_gone(uint32_t id) { Virtual* v = find(id); if (!v) return; AcquireSRWLockExclusive(&virtuals_lock); std::erase(virtuals, v); ReleaseSRWLockExclusive(&virtuals_lock); SDL_DetachVirtualJoystick(id); SDL_CloseJoystick(v->j); devices_wake(); }   // v stays: SDL may still tell it something
Feedback pretend_feedback(uint32_t id) { Virtual* v = find(id); if (!v) return {}; AcquireSRWLockShared(&v->lock); Feedback f = v->back; ReleaseSRWLockShared(&v->lock); return f; }
std::string pretend_guid(uint32_t id) { char s[40]{}; SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), s, sizeof s); return s; }
}
