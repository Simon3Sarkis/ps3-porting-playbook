// The thread that owns the devices: controllers through SDL 3 (zlib licence), keyboard and mouse through Windows' raw input. Opening a controller can take more than a second and sending to one may wait for the radio, so nothing of it happens on the game's threads.
#include "input_inner.h"
#include <SDL3/SDL.h>
#include <atomic>
typedef unsigned __int64 QWORD;                                         // NEXTRAWINPUTBLOCK needs it and no Windows header has it

namespace tmx::input {
static HANDLE thread, wake, ready, silent; static std::atomic<bool> quit, silence; static bool sdl;
struct Open { SDL_Gamepad* pad; SDL_JoystickID id; double sent_at, battery_at, flick_at; int trigger_sent; uint32_t rgb_sent; int port_sent; bool moving; uint8_t was[PAD_CODES]; bool far_out[4]; float z_was; double z_at; };   // of this thread only, beside slots[]
static Open open_pads[SLOTS];

static Kind kind_of(SDL_Gamepad* p) {
    if (SDL_GetGamepadVendor(p) == 0x28DE) return SDL_GetGamepadProduct(p) == 0x11FF ? XBOX_360 : STEAM;   // 11FF: the Xbox controller that Steam pretends
    switch (SDL_GetRealGamepadType(p)) {
    case SDL_GAMEPAD_TYPE_XBOX360: return XBOX_360; case SDL_GAMEPAD_TYPE_XBOXONE: return XBOX_ONE; case SDL_GAMEPAD_TYPE_PS3: return DUALSHOCK_3; case SDL_GAMEPAD_TYPE_PS4: return DUALSHOCK_4; case SDL_GAMEPAD_TYPE_PS5: return DUALSENSE;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: return SWITCH_PRO; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return JOYCON_PAIR; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: return JOYCON_LEFT; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: return JOYCON_RIGHT; default: return OTHER_PAD;
    }
}
static void arrive(SDL_JoystickID id) {
    for (auto& o : open_pads) if (o.pad && o.id == id) return; int k = 0; while (k < SLOTS && open_pads[k].pad) k++; if (k == SLOTS) { say("controls: more than %d controllers, \"%s\" is left out", SLOTS, SDL_GetGamepadNameForID(id)); return; }
    SDL_Gamepad* p = SDL_OpenGamepad(id); if (!p) { say("controls: \"%s\" does not open: %s", SDL_GetGamepadNameForID(id), SDL_GetError()); return; }
    Slot s; s.there = true; Device& d = s.info; d.id = id; const char* n = SDL_GetGamepadName(p); d.name = n ? n : "Controller"; d.kind = kind_of(p); d.pictures = pictures_of(d.kind); d.port = -1; SDL_PropertiesID q = SDL_GetGamepadProperties(p);
    d.rumble = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false); d.trigger_rumble = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false); d.light = SDL_GetBooleanProperty(q, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false); d.adaptive_triggers = d.kind == DUALSENSE;
    d.motion = SDL_GamepadHasSensor(p, SDL_SENSOR_ACCEL); d.pressure = d.kind == DUALSHOCK_3 && SDL_GetNumJoystickAxes(SDL_GetGamepadJoystick(p)) >= 16; d.wireless = SDL_GetGamepadConnectionState(p) == SDL_JOYSTICK_CONNECTION_WIRELESS; d.battery = -1;
    if (d.motion) { SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_ACCEL, true); if (SDL_GamepadHasSensor(p, SDL_SENSOR_GYRO)) SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_GYRO, true); }
    char guid[40]; SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid); const char* serial = SDL_GetGamepadSerial(p); const char* path = SDL_GetGamepadPath(p); s.key = std::string(guid) + "/" + (serial && *serial ? serial : path && *path ? path : "");
    Open o{}; o.pad = p; o.id = id; o.port_sent = -2; o.trigger_sent = -1; o.rgb_sent = 0xFFFFFFFF; open_pads[k] = o; int port; { Lock l; slots[k] = s; give_ports(); port = slots[k].info.port; }
    say("controls: %s \"%s\" %04X:%04X, player %d%s%s%s%s", kind_name(d.kind), d.name.c_str(), SDL_GetGamepadVendor(p), SDL_GetGamepadProduct(p), port + 1, d.rumble ? ", vibration" : "", d.motion ? ", motion" : "", d.pressure ? ", pressure" : "", d.light ? ", light" : "");
}
static void leave(SDL_JoystickID id) { for (int k = 0; k < SLOTS; k++) if (open_pads[k].pad && open_pads[k].id == id) { std::string n; { Lock l; n = slots[k].info.name; leaves(k); slots[k] = Slot{}; give_ports(); } SDL_CloseGamepad(open_pads[k].pad); open_pads[k] = Open{}; say("controls: \"%s\" is gone", n.c_str()); } }
static void unknown(SDL_JoystickID id) {  // nothing knows this one. If it looks like a controller, take the order of buttons that most of the plain ones have
    if (SDL_IsGamepad(id)) return; SDL_JoystickType t = SDL_GetJoystickTypeForID(id); if (t != SDL_JOYSTICK_TYPE_GAMEPAD && t != SDL_JOYSTICK_TYPE_UNKNOWN) return; SDL_Joystick* j = SDL_OpenJoystick(id); if (!j) return; int axes = SDL_GetNumJoystickAxes(j), buttons = SDL_GetNumJoystickButtons(j), hats = SDL_GetNumJoystickHats(j); const char* n = SDL_GetJoystickName(j); std::string name = n ? n : "?";
    if (axes >= 4 && buttons >= 10 && hats) {
        std::string m = "x:b0,a:b1,b:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,leftstick:b10,rightstick:b11,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,rightx:a2,righty:" + std::string(axes >= 6 ? "a5" : "a3") + ",";
        char guid[40]; SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid); std::string plain = name; std::erase(plain, ','); m = std::string(guid) + "," + plain + "," + m; if (SDL_SetGamepadMapping(id, m.c_str())) say("controls: \"%s\" (%s) is not in the mapping list; its buttons are guessed", name.c_str(), guid);
    } else say("controls: \"%s\" is not a controller the game can use (%d axes, %d buttons)", name.c_str(), axes, buttons); SDL_CloseJoystick(j);
}

static void take(int k, double t) {  // what the controller does now
    Open& o = open_pads[k]; uint8_t v[PAD_CODES]{}; int16_t a[4]; float acc[3]{}, gyr[3]{}; bool motion = false; int zone, port; bool labels; Device info; { Lock l; info = slots[k].info; zone = config.trigger_zone; labels = config.nintendo_labels; port = info.port; } (void)port;
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT && i < 32; i++) v[i] = SDL_GetGamepadButton(o.pad, (SDL_GamepadButton)i) ? 255 : 0;
    for (int i = 0; i < 2; i++) { int x = SDL_GetGamepadAxis(o.pad, i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER) * 255 / 32767; v[32 + i] = (uint8_t)(x * 100 > zone * 255 ? std::min(x, 255) : 0); }
    if (info.pressure) { static const uint8_t kOrder[10] = { 0, 1, 2, 3, 9, 10, 11, 12, 13, 14 }; SDL_Joystick* j = SDL_GetGamepadJoystick(o.pad); for (int i = 0; i < 10; i++) if (v[kOrder[i]]) v[kOrder[i]] = (uint8_t)std::max(1, (SDL_GetJoystickAxis(j, 6 + i) + 32768) >> 8); }   // SDL adds the pressures of a DualShock 3 behind the six axes
    if (labels && info.pictures == NINTENDO) { std::swap(v[0], v[1]); std::swap(v[2], v[3]); }
    for (int i = 0; i < 4; i++) a[i] = SDL_GetGamepadAxis(o.pad, (SDL_GamepadAxis)i);
    if (info.motion) { motion = SDL_GetGamepadSensorData(o.pad, SDL_SENSOR_ACCEL, acc, 3) && (acc[0] || acc[1] || acc[2]); SDL_GetGamepadSensorData(o.pad, SDL_SENSOR_GYRO, gyr, 3); }
    bool act = false; int down = 0; for (int i = 0; i < PAD_CODES; i++) { bool is = i >= 32 ? v[i] > 100 : v[i] > 0; if (is && !o.was[i]) { act = true; if (!down) down = PAD_CODE + i; } o.was[i] = is; }
    for (int i = 0; i < 4; i++) { int m = std::abs((int)a[i]); if (!o.far_out[i] && m > 20000) { act = true; o.far_out[i] = true; } else if (m < 11000) o.far_out[i] = false; }
    // a flick forward: the front goes down fast (a turn around x, minus is down), or for a DualShock 3, which only measures pushes, a sudden push along z either way
    bool flick = false; if (motion && t - o.flick_at > 0.5) { if (gyr[0] || gyr[1] || gyr[2]) flick = gyr[0] < -5; else if (t - o.z_at > 0.015) { flick = o.z_at > 0 && std::fabs(acc[2] - o.z_was) > 6; o.z_was = acc[2]; o.z_at = t; } if (flick) o.flick_at = t; }
    Lock l; Slot& s = slots[k]; memcpy(s.value, v, sizeof v); if (capturing) { if (down && !captured_code) captured_code = down; } else for (int i = 0; i < PAD_CODES; i++) s.peak[i] = std::max(s.peak[i], v[i]); memcpy(s.axis, a, sizeof a); if (motion) { memcpy(s.accel, acc, sizeof acc); memcpy(s.gyro, gyr, sizeof gyr); s.motion_seen = true; } if (flick) s.flick = true; if (act) used(k, t);
}
static void give(int k, double t, bool off) {  // motors, triggers, light
    Open& o = open_pads[k]; uint8_t small, large; uint32_t rgb; int port, strength, mode, colour; Device info; { Lock l; Slot& s = slots[k]; bool renew = o.moving && t - o.sent_at > 0.5; if (!s.fresh && !renew && !off) return; s.fresh = false; info = s.info; small = s.small; large = s.large; rgb = s.rgb; port = info.port; strength = config.rumble; mode = config.trigger_mode; colour = config.light; }
    if (off || port < 0) small = large = 0; auto low = (Uint16)(large * 257 * strength / 100), high = (Uint16)(small ? 65535 * strength / 100 : 0);   // left motor heavy and slow, right one light and fast, as on the console
    bool moving = low || high; if (moving || o.moving) { SDL_RumbleGamepad(o.pad, low, high, moving ? 1000 : 0); if (info.trigger_rumble) SDL_RumbleGamepadTriggers(o.pad, mode == 2 ? low : 0, mode == 2 ? low : 0, moving && mode == 2 ? 1000 : 0); o.sent_at = t; } o.moving = moving;   // one second at most without us
    if (info.adaptive_triggers) { int level = std::max(low, high) >> 8, want = off ? 0 : mode == 1 ? 1 : mode == 2 && level ? 2 + level : 0; if (want != o.trigger_sent && !(o.trigger_sent < 0 && !want)) {
        Uint8 e[47]{}; e[0] = 0x04 | 0x08; Uint8 f[11] = { 0x05 }; if (want == 1) { f[0] = 0x01; f[1] = 0x20; f[2] = 0x50; } else if (want) { f[0] = 0x06; f[1] = 40; f[2] = (Uint8)(1 + level * 62 / 255); } memcpy(e + 10, f, 11); memcpy(e + 21, f, 11); if (SDL_SendGamepadEffect(o.pad, e, sizeof e)) o.trigger_sent = want; } }
    if (port != o.port_sent) { SDL_SetGamepadPlayerIndex(o.pad, port); o.port_sent = port; }
    if (info.light) { static const uint32_t kPlayer[4] = { 0x000040, 0x400000, 0x004000, 0x200020 }, kColour[8] = { 0, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFC000, 0xFF4000, 0x8000FF, 0xFFFFFF }; uint32_t c = rgb != 0xFFFFFFFF ? rgb : colour >= 0 ? kColour[colour & 7] : kPlayer[std::max(port, 0) & 3]; if (c != o.rgb_sent) { SDL_SetGamepadLED(o.pad, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c); o.rgb_sent = c; } }
    if (t - o.battery_at > 10) { o.battery_at = t; int b = -1; SDL_GetGamepadPowerInfo(o.pad, &b); Lock l; slots[k].info.battery = b; }
}

// ---- keyboard and mouse. Only while a window of ours is in front; otherwise they are not even registered
static LRESULT CALLBACK window(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcW(w, m, a, b); }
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
static void raw_on(HWND w, bool on) { RAWINPUTDEVICE d[2] = { { 1, 6, (DWORD)(on ? RIDEV_INPUTSINK : RIDEV_REMOVE), on ? w : nullptr }, { 1, 2, (DWORD)(on ? RIDEV_INPUTSINK : RIDEV_REMOVE), on ? w : nullptr } }; if (!RegisterRawInputDevices(d, 2, sizeof d[0]) && on) say("controls: no raw keyboard and mouse, error %lu", GetLastError()); }
static void clip(bool on) {  // the pointer stays in the window while the mouse steers
    static bool is; static double next; double t = now(); if (!on) { if (is) ClipCursor(nullptr); is = false; return; } if (is && t < next) return; next = t + 0.25; HWND w = GetForegroundWindow(); RECT r; POINT p{}; if (w && GetClientRect(w, &r) && ClientToScreen(w, &p)) { OffsetRect(&r, p.x, p.y); if (r.right > r.left && ClipCursor(&r)) is = true; }
}

static DWORD WINAPI run(void*) {
    SetThreadDescription(GetCurrentThread(), L"controllers"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);   // short work that must not wait behind the game's threads
    WNDCLASSW c{}; c.lpfnWndProc = window; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"tmx_input"; RegisterClassW(&c); HWND w = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
    bool sony; { Lock l; sony = config.sony_driver; } double begin = now();
    SDL_SetHintWithPriority(SDL_HINT_TIMER_RESOLUTION, "0", SDL_HINT_OVERRIDE); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); SDL_SetHint(sony ? SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER : SDL_HINT_JOYSTICK_HIDAPI_PS3, "1");
    sdl = SDL_InitSubSystem(SDL_INIT_GAMEPAD); if (!sdl) say("controls: SDL does not start (%s), only keyboard and mouse", SDL_GetError());
    else { wchar_t p[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH); while (n && p[n - 1] != '\\') n--; std::wstring f(p, n); f += L"gamecontrollerdb.txt"; if (const wchar_t* x = _wgetenv(L"TMX_CONTROLLERS")) f = x; char u[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, f.c_str(), -1, u, sizeof u, nullptr, nullptr); int m = GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES ? -1 : SDL_AddGamepadMappingsFromFile(u);
        say("controls: SDL %d.%d.%d ready after %.0f ms, %s%d more mappings", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION, (now() - begin) * 1000, m < 0 ? "no gamecontrollerdb.txt, " : "", std::max(m, 0)); }
    SetEvent(ready); HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); bool listening = false; double front_at = -1; bool front = false;
    while (!quit) {
        double t = now(); int poll; bool wanted; { Lock l; poll = config.poll; wanted = config.keyboard_port >= 0 || host.menu; }
        if (t - front_at > 0.03) { front_at = t; front = in_front(); DWORD who = 0; GetWindowThreadProcessId(GetForegroundWindow(), &who); if (bool want = front && wanted && who == GetCurrentProcessId(); want != listening) { listening = !listening; raw_on(w, listening); if (!listening) release_keys(); } clip(front && listening && uses_mouse()); }
        if (listening) { raw_read(); MSG m; while (PeekMessageW(&m, w, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }
        if (sdl) {
            SDL_Event e; while (SDL_PollEvent(&e)) { if (e.type == SDL_EVENT_GAMEPAD_ADDED) arrive(e.gdevice.which); else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) leave(e.gdevice.which); else if (e.type == SDL_EVENT_JOYSTICK_ADDED) unknown(e.jdevice.which); }
            bool off = silence.exchange(false); t = now(); for (int k = 0; k < SLOTS; k++) if (open_pads[k].pad) { take(k, t); give(k, t, off); } if (off) SetEvent(silent);
        } else if (silence.exchange(false)) SetEvent(silent);
        bool any = false; for (auto& o : open_pads) any |= o.pad != nullptr; int wait = any || listening ? poll : 100; HANDLE h[2] = { wake, timer }; LARGE_INTEGER due; due.QuadPart = -10000ll * wait; if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForMultipleObjects(2, h, FALSE, 200); else WaitForSingleObject(wake, (DWORD)wait);
    }
    clip(false); if (listening) raw_on(w, false); for (int k = 0; k < SLOTS; k++) if (open_pads[k].pad) { give(k, now(), true); SDL_CloseGamepad(open_pads[k].pad); open_pads[k] = Open{}; } if (sdl) SDL_QuitSubSystem(SDL_INIT_GAMEPAD); sdl = false; if (timer) CloseHandle(timer); DestroyWindow(w); return 0;
}
bool devices_start() { if (thread) return true; if (!wake) { wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); silent = CreateEventW(nullptr, FALSE, FALSE, nullptr); ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); } ResetEvent(ready); quit = false; thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr); return thread != nullptr; }
void devices_stop() { if (!thread) return; quit = true; SetEvent(wake); WaitForSingleObject(thread, 5000); CloseHandle(thread); thread = nullptr; }
void devices_wake() { if (wake) SetEvent(wake); }
void quiet() { if (!thread) return; ResetEvent(silent); silence = true; SetEvent(wake); WaitForSingleObject(silent, 100); }
static bool wait_ready() { return thread && WaitForSingleObject(ready, 20000) == WAIT_OBJECT_0 && sdl; }
bool add_mappings(const std::string& text) { if (!wait_ready()) return false; SDL_IOStream* s = SDL_IOFromConstMem(text.data(), text.size()); return s && SDL_AddGamepadMappingsFromIO(s, true) >= 0; }

// ---- pretended controllers: SDL's virtual joysticks, so everything from SDL on is the same as with a real one
struct Virtual { SDL_JoystickID id; SDL_Joystick* j; bool plain; SRWLOCK lock = SRWLOCK_INIT; Feedback back{}; };
static std::vector<Virtual*> virtuals; static SRWLOCK virtuals_lock = SRWLOCK_INIT;
static Virtual* find(uint32_t id) { AcquireSRWLockShared(&virtuals_lock); Virtual* r = nullptr; for (auto* v : virtuals) if (v->id == id) r = v; ReleaseSRWLockShared(&virtuals_lock); return r; }
template <class F> static bool SDLCALL note(void* u, F f) { auto* v = (Virtual*)u; AcquireSRWLockExclusive(&v->lock); f(v->back); ReleaseSRWLockExclusive(&v->lock); return true; }
uint32_t pretend(Kind k, const char* name, uint16_t vendor, uint16_t product) {
    static const uint16_t kIds[KINDS][2] = { { 0x0079, 0x0006 }, { 0x045E, 0x028E }, { 0x045E, 0x0B12 }, { 0x054C, 0x0268 }, { 0x054C, 0x09CC }, { 0x054C, 0x0CE6 }, { 0x057E, 0x2009 }, { 0x057E, 0x2008 }, { 0x057E, 0x2006 }, { 0x057E, 0x2007 }, { 0x28DE, 0x1205 }, {} };
    if (k >= KEYS || !wait_ready()) return 0; auto* v = new Virtual{}; v->plain = k == OTHER_PAD; v->back.player = -1; bool sony = k == DUALSHOCK_3 || k == DUALSHOCK_4 || k == DUALSENSE, nintendo = k == SWITCH_PRO || k == JOYCON_PAIR;
    SDL_VirtualJoystickSensorDesc sensors[2] = { { SDL_SENSOR_ACCEL, 100 }, { SDL_SENSOR_GYRO, 100 } }; SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = (Uint16)(v->plain ? SDL_JOYSTICK_TYPE_UNKNOWN : SDL_JOYSTICK_TYPE_GAMEPAD); d.vendor_id = vendor ? vendor : kIds[k][0]; d.product_id = product ? product : kIds[k][1]; d.name = name ? name : kind_name(k); d.userdata = v;
    d.naxes = (Uint16)(v->plain ? 4 : k == DUALSHOCK_3 ? 16 : 6); d.nbuttons = (Uint16)(v->plain ? 13 : SDL_GAMEPAD_BUTTON_COUNT); d.nhats = v->plain ? 1 : 0; if (!v->plain) { d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1; d.axis_mask = 0x3F; } if (sony || nintendo) { d.sensors = sensors; d.nsensors = k == DUALSHOCK_3 ? 1 : 2; }
    if (!v->plain) d.Rumble = [](void* u, Uint16 a, Uint16 b) { return note(u, [&](Feedback& f) { f.low = a; f.high = b; f.count++; }); };
    if (k == XBOX_ONE) d.RumbleTriggers = [](void* u, Uint16 a, Uint16 b) { return note(u, [&](Feedback& f) { f.left_trigger = a; f.right_trigger = b; }); };
    if (k == DUALSHOCK_4 || k == DUALSENSE) d.SetLED = [](void* u, Uint8 r, Uint8 g, Uint8 b) { return note(u, [&](Feedback& f) { f.rgb = (uint32_t)(r << 16 | g << 8 | b); }); };
    if (k == DUALSENSE) d.SendEffect = [](void* u, const void* p, int n) { return note(u, [&](Feedback& f) { f.effect.assign((const uint8_t*)p, (const uint8_t*)p + n); f.effects++; }); };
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
