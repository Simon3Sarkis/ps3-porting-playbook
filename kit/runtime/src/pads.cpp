// sys_io: the console's controllers, filled by the input layer (input.h) with whatever is plugged in, and a console keyboard that is never connected.
#include "game.h"
#include "pads.h"
#include "tape.h"
#include "input.h"
#include "button_pictures.h"
#include "menu_texts.h"
#include "pause_self.h"
#include <algorithm>
#include <cstring>
#include <format>
#include <thread>

namespace tmx::rt {
void notice(const std::string& text, u32 colour); void notice_stays(const std::string& text);      // dialogs.cpp
static const u64 PAD_BAD = 0xFFFFFFFF80121102ull, PAD_ALREADY = 0xFFFFFFFF80121103ull, PAD_NOT_STARTED = 0xFFFFFFFF80121104ull, PAD_NO_DEVICE = 0xFFFFFFFF80121107ull;
enum : u32 { CONNECTED = 1, ASSIGN_CHANGES = 2, PRESS_ON = 2, SENSOR_ON = 4, INTERCEPTED = 1, CAPABILITY = 0x1F, MOST_PADS = 127, PORTS = 7, VALUES = 24 };   // capability: like a DualShock 3, with pressure, motion and motors
static bool own_window_in_front() { DWORD id = 0; HWND w = GetForegroundWindow(); return w && GetWindowThreadProcessId(w, &id) && id == GetCurrentProcessId(); }
PadHost pad_host{ GetAsyncKeyState, own_window_in_front };
static const char* const kNames[24] = { "select", "l3", "r3", "start", "up", "right", "down", "left", "l2", "r2", "l1", "r1", "triangle", "circle", "cross", "square", "lx-", "lx+", "ly-", "ly+", "rx-", "rx+", "ry-", "ry+" };
const char* pad_input_name(PadInput i) { return kNames[i]; }
int pad_input_named(const std::string& name) { for (int i = 0; i < 24; i++) if (name == kNames[i]) return i; return -1; }

static SRWLOCK lock = SRWLOCK_INIT; namespace {                       // names of this file only
struct Lock { Lock() { AcquireSRWLockExclusive(&lock); } ~Lock() { ReleaseSRWLockExclusive(&lock); } };
struct Port { bool there, news, resend; u32 setting; u64 sent_at; u16 last[VALUES]; };         // a controller as the game sees it
}
static Port ports[PORTS]; static u32 most; static bool was_in_front;

static_assert((int)PAD_SQUARE == input::SQUARE && (int)PAD_L2 == input::L2 && (int)PAD_RIGHT_Y_PLUS == input::RY_PLUS);
void pads_quiet(bool close) { input::quiet(close); }                                 // without the lock: whoever holds it may be the thread that stops the program
static void hush() { for (u32 p = 0; p < PORTS; p++) input::rumble(p, 0, 0); }
// Buttons without hands, for automatic runs: TMX_PRESS="12:start,14.5:cross/0.3,20:lx-/2" = { seconds since the start : name / seconds held (0.2) }. TMX_PRESS=@file: the file may grow while
// the game runs, and what is new in it counts from the moment it is read. "20:mouse=300=-50" moves the mouse that way at once, for a game that asks pads_mouse. They work with any window in front.
// "20:lx-=25/3": a stick that is pushed only so many percent (a stick that drifts, a game's own dead zone).
// "20:p2=cross" is a second player, who is there from the start when the text (not a file) has such a press. The file is looked at every 100 ms, with TMX_PRESS_MS=8 every 8: for a player outside the game that has to aim.
struct Press { double from, to; PadInput input; u32 port; int percent = 100; }; static std::vector<Press> presses; struct Move { double at; float right, down; }; static std::vector<Move> moves; static const char* press_text = getenv("TMX_PRESS");
// "20:key=W/0.5" is a key of the keyboard (a letter, a digit, or the number of a code of Windows, 0x10 and up: key=0x20 is Space, key=2 the right mouse button), and "20:hand=300=-50" the way of the mouse as Windows would tell it: both go through the whole input layer, settings and all
struct Fed { double from, to; int code, stage; float right, down; }; static std::vector<Fed> fed;
static void add_presses(const std::string& s, double since) {
    for (size_t a = 0, b; a < s.size(); a = b + 1) {
        b = std::min(s.find_first_of(", \r\n", a), s.size()); std::string x = s.substr(a, b - a), n = x; if (x.empty()) continue; double at = 0, held = 0.2; if (size_t k = n.find(':'); k != n.npos) { at = atof(n.c_str()); n = n.substr(k + 1); } if (size_t k = n.find('/'); k != n.npos) { held = atof(n.c_str() + k + 1); n.resize(k); }
        if (float r, d; sscanf(n.c_str(), "mouse=%f=%f", &r, &d) == 2) { moves.push_back({ since + at, r, d }); continue; }
        if (float r, d; sscanf(n.c_str(), "hand=%f=%f", &r, &d) == 2) { fed.push_back({ since + at, 0, 0, 0, r, d }); continue; }
        if (int k; sscanf(n.c_str(), "wheel=%d", &k) == 1) { fed.push_back({ since + at, 0, input::WHEEL_UP, 0, 0, (float)k }); continue; }      // "20:wheel=-1": one notch down
        if (n.starts_with("key=") && n.size() > 4) { fed.push_back({ since + at, since + at + held, n.size() == 5 && isalpha((u8)n[4]) ? toupper(n[4]) : (int)strtol(n.c_str() + 4, nullptr, 0), 0, 0, 0 }); continue; }
        u32 port = 0; if (n.starts_with("p2=")) { port = 1; n.erase(0, 3); }
        int percent = 100; if (size_t k = n.find('='); k != n.npos) { percent = std::clamp(atoi(n.c_str() + k + 1), 0, 100); n.resize(k); }
        if (int i = pad_input_named(n); i >= 0) presses.push_back({ since + at, since + at + held, (PadInput)i, port, percent }); else log("TMX_PRESS: %s is not known", x.c_str());
    }
}
static std::atomic<u32> send_mask; static u32 sending; static double send_until;       // pads_send: what is asked for, what is just pressed
void pads_send(PadInput i) { send_mask |= 1u << i; }
static std::atomic<u32> guard_mask, guard_seen; static std::atomic<double> guard_until; static u32 guard_held;       // guard_held: for two ports, 16 bits each
void pads_guard(u32 mask) { guard_mask = mask; guard_until = seconds() + 0.3; } u32 pads_guarded() { const u32 s = guard_seen.exchange(0); return seconds() < guard_until + 0.7 ? s : 0; }      // nobody asked for a second: another page stood there (EXIT GAME?), and what was pressed then is not for now
static void read_text();
static void read_presses() {
    read_text(); if (fed.empty()) return; input::test_keys(); const double t = seconds();
    for (auto& f : fed) { if (!f.code || f.code == input::WHEEL_UP) { if (t >= f.from) f.code ? input::feed_wheel((int)f.down) : input::feed_mouse((int)f.right, (int)f.down), f.from = 1e30; continue; } if (f.stage == 0 && t >= f.from) input::feed_key(f.code, true), f.stage = 1; else if (f.stage == 1 && t >= f.to) input::feed_key(f.code, false), f.stage = 2; }
    std::erase_if(fed, [](const Fed& f) { return f.stage == 2 || f.from > 1e29; });
}
static void read_text() {
    static bool first = true; static u64 next; static long seen; if (!press_text) return; if (*press_text != '@') { if (first) add_presses(press_text, 0); first = false; return; } u64 now = micros(); static const u64 every = [] { const char* t = getenv("TMX_PRESS_MS"); int k = t ? atoi(t) : 0; return (u64)(k > 0 ? k : 100) * 1000; }(); if (now < next) return; next = now + every;
    static FILE* f; if (!f) f = fopen(press_text + 1, "rb");      /* stays open: opening it 60 times a second cost 25 ms again and again while somebody wrote to it (a virus scanner looks at each opening), and 340 "hitches" of the game were this test's own */
    if (f) { std::string s; fseek(f, 0, SEEK_END); long n = ftell(f); if (n > seen) { s.resize(n - seen); fseek(f, seen, SEEK_SET); s.resize(fread(s.data(), 1, s.size(), f)); size_t end = s.rfind('\n'); s.resize(end == s.npos ? 0 : end + 1); seen += (long)s.size(); } add_presses(s, seconds()); }   // whole lines only
}
// A pretended DualSense that is plugged into this PC, for automatic runs: TMX_PLUG="26:start,40:r2/0.3" (as TMX_PRESS; "40:r2=35/2" pulls the trigger 35 % of its way; "@file": a file that may grow, its times count from when a line is found, as with TMX_PRESS). Its presses go the whole way of a real one: through SDL, the player's own buttons, and the page that asks for a new button.
// What the game sends back to its triggers stands in the log. The window counts as in front.
static const char* const plug_text = getenv("TMX_PLUG");
static void plug(u32 port) {
    static const int kCode[16] = { 4, 7, 8, 6, 11, 14, 12, 13, -1, -2, 9, 10, 3, 1, 0, 2 }; SetThreadDescription(GetCurrentThread(), L"pretended controller"); u32 id = input::pretend(input::DUALSENSE); if (!id) { log("TMX_PLUG: no pretended controller"); return; }
    std::vector<Press> own; const bool grows = *plug_text == '@'; FILE* f = nullptr; long seen = 0; double looked = -1; auto add = [&](const char* t, double since) { Lock l; std::swap(own, presses); add_presses(t, since); std::swap(own, presses); std::erase_if(own, [&](const Press& x) { return x.port != port; }); }; if (!grows) add(plug_text, 0); u32 was = 0; u8 gave[16]{}; u32 effects = 0; std::string told;
    float away = 0, back = 0; u32 whose = 0; if (const char* e = getenv("TMX_PLUG_AWAY")) sscanf(e, "%u:%f:%f", &whose, &away, &back);      // "2:60:66": the second player's falls asleep at 60 s and is there again at 66 s, as one without a cable does
    for (;; Sleep(4)) {
        if (whose == port + 1 && back > away && seconds() > away) { input::pretend_gone(id); while (seconds() < back) Sleep(4); id = input::pretend(input::DUALSENSE); away = back = 0; was = 0; std::fill(std::begin(gave), std::end(gave), (u8)0); if (!id) return; }
        if (grows && seconds() - looked > 0.05) {
            looked = seconds(); if (!f) f = fopen(plug_text + 1, "rb"); if (f) { fseek(f, 0, SEEK_END); const long n = ftell(f); if (n > seen) { std::string s((size_t)(n - seen), 0); fseek(f, seen, SEEK_SET); s.resize(fread(s.data(), 1, s.size(), f)); const size_t end = s.rfind('\n'); s.resize(end == s.npos ? 0 : end + 1); seen += (long)s.size(); if (!s.empty()) add(s.c_str(), looked); } }
        }
        const double now = seconds(); u32 is = 0; u8 give[16]{}; for (auto& x : own) if (now >= x.from && now < x.to) { is |= 1u << x.input; if (x.input < 16) give[x.input] = (u8)(x.percent * 255 / 100); }
        for (u32 i = 0; i < 16; i++) if (give[i] != gave[i]) input::pretend_button(id, kCode[i] < 0 ? input::PAD_L2 + (kCode[i] == -2) : input::PAD_CODE + kCode[i], gave[i] = give[i]);
        for (u32 a = 0; a < 4; a++) if ((is ^ was) >> (16 + 2 * a) & 3) { int far_ = 100; for (auto& x : own) if (now >= x.from && now < x.to && x.input >= 16 + 2 * a && x.input <= 17 + 2 * a) far_ = x.percent; input::pretend_stick(id, (int)a, (is >> (16 + 2 * a) & 1 ? -32768 : is >> (17 + 2 * a) & 1 ? 32767 : 0) * std::min(far_, 100) / 100); } was = is;      // "rx+=90/2": a stick that does not reach its end
        if (static const bool feels = getenv("TMX_PLUG_FEELS") != nullptr; feels) { static uint16_t low = 0, high = 0; if (const input::Feedback f = input::pretend_feedback(id); f.low != low || f.high != high) log("TMX_PLUG: motors %.2f %.2f", f.low / 65535., f.high / 65535.), low = f.low, high = f.high; }      // tests: what its motors get
        if (const input::Feedback f = input::pretend_feedback(id); f.effects != effects && f.effect.size() >= 32) { effects = f.effects; std::string t; for (int k = 0; k < 2; k++) { t += k ? " | R2" : "L2"; for (int i = 0; i < 11; i++) t += std::format(" {:02X}", f.effect[(k ? 10u : 21u) + i]); } if (t != told) log("TMX_PLUG: %sthe triggers feel %s", port ? "player 2: " : "", (told = t).c_str()); }
    }
}
static struct { u32 port; PadInput input; u64 from; } tap{ ~0u, PAD_START, 0 }; static int tapped(u32 port) { if (tap.port != port) return 0; u64 t = micros() - tap.from; if (t > 300000) tap.port = ~0u; return t < 120000 ? 2 : t <= 300000 ? 1 : 0; }      // 2: down, 1: let go, which the game has to be told too
void pads_tap(PadInput i, u32 port) { Lock l; tap = { port, i, micros() }; if (port < PORTS) ports[port].resend = true; }
static void look() {                                                  // what is connected now
    static const u32 there_too = [] { const char* e = getenv("TMX_PRESS_PADS"); const int n = std::max(e ? atoi(e) : 1, press_text && strstr(press_text, "p2=") ? 2 : 1); return (1u << (n > 0 && n < 8 ? n : 1)) - 1; }();      /* so many controllers are there for a machine that presses; the first one is pressed, and the second one where the text says p2= */ u32 now = input::connected() | (press_text ? there_too : 0) | (tap.port < PORTS && tapped(tap.port) ? 1u << tap.port : 0); for (u32 p = 0; p < std::min<u32>(most, PORTS); p++) { bool there = now >> p & 1; if (there != ports[p].there) { ports[p].there = there; ports[p].news = ports[p].resend = true; } }
}
// Until a window of ours has been in front for the first time there is nothing to compare with, and controllers count. Later another program in front is like the console's own menu: the game gets nothing.
static bool taken, letting_go; static u64 let_go_since;               // the press that answered a question must not reach the game
void pads_take(bool on) { Lock l; if (taken && !on) { letting_go = true; let_go_since = micros(); } taken = on; }
void pads_let_go() { Lock l; if (!taken) letting_go = true, let_go_since = micros(); }
bool pads_busy() { Lock l; return taken || letting_go; }
static bool anything_held();
static bool intercepted() {
    if (letting_go && (!anything_held() || micros() - let_go_since > 2000000)) { letting_go = false; input::forget(); }
    if (!taken && !letting_go) { if (press_text || plug_text || input::works_behind()) return false; bool front = pad_host.in_front(); if (front) was_in_front = true; if (front || !was_in_front) return false; }
    hush(); input::forget(); for (auto& p : ports) p.resend = true; return true;
}
static u32 held_now(bool keys) {                                      // lock held
    input::Pad p; input::look(p, keys); u32 r = 0; for (u32 i = 0; i < 16; i++) if (p.press[i] > (i == PAD_L2 || i == PAD_R2 ? 128 : 0)) r |= 1u << i; static const u8 kFirst[4] = { PAD_RIGHT_X_MINUS, PAD_RIGHT_Y_MINUS, PAD_LEFT_X_MINUS, PAD_LEFT_Y_MINUS }; for (u32 i = 0; i < 4; i++) r |= (u32)(p.stick[i] < 66) << kFirst[i] | (u32)(p.stick[i] > 190) << (kFirst[i] + 1);
    if (press_text) { read_presses(); double now = seconds(); for (auto& x : presses) if (!x.port && now >= x.from && now < x.to) r |= 1u << x.input; } return r;
}
bool pads_mouse(u32 port, float& right, float& down) {
    input::take_mouse(port, right, down); if (press_text && !port) { Lock l; read_presses(); double now = seconds(); std::erase_if(moves, [&](const Move& x) { if (now < x.at) return false; right += x.right; down += x.down; return true; }); } tape_mouse(port, right, down); return right || down;
}
void (*pads_photo)() = nullptr;
void pads_hands(input::Hands& o) {                                     // input::hands and what TMX_PRESS holds
    Lock l; input::hands(o); if (!press_text) return; u32 r = held_now(false); static double last; const double now = seconds(); for (auto& x : presses) if (!x.port && x.from <= now && x.to > last) r |= 1u << x.input; last = now;      /* also one that has come and gone since the last look */ for (u32 i = 0; i < 16; i++) if (r >> i & 1) o.pad.press[i] = 255; for (u32 a = 0; a < 4; a++) for (u32 k = 0; k < 2; k++) if (r >> (PAD_LEFT_X_MINUS + 2 * a + k) & 1) o.stick[a] = k ? 1.f : -1.f;
}
u32 pads_held(bool keys) { Lock l; return held_now(keys); }
static bool anything_held() { return held_now(true) || input::anything_down(); }
// The game knows what its players do. Without its answers: what the input layer takes by itself (input::Host)
static input::Where where_is(u32 port) { return game.where ? (input::Where)game.where(port) : input::IN_CAR; } static input::Scheme scheme_of(u32 port) { return game.scheme ? (input::Scheme)game.scheme(port) : input::CLASSIC; } static int first_port() { return game.first_port ? game.first_port() : -1; }
static uint32_t players_of() { return game.players ? game.players() : 0; } static void triggers_of(uint32_t port, input::Feels& out) { if (game.triggers) game.triggers(port, out); } static void happens_of(uint32_t port, input::Happens& out) { if (game.happens) game.happens(port, out); }
static void read_port(u32 port, u32 setting, u16* b) {  // the console's order: two button words, right and left stick, pressure, motion
    static const PadInput kPressure[12] = { PAD_RIGHT, PAD_LEFT, PAD_UP, PAD_DOWN, PAD_TRIANGLE, PAD_CIRCLE, PAD_CROSS, PAD_SQUARE, PAD_L1, PAD_R1, PAD_L2, PAD_R2 };
    input::Pad x; input::read(port, x); if (input::asked_photo() && pads_photo) pads_photo(); u32 press[16], axis[4]; for (u32 i = 0; i < 16; i++) press[i] = x.press[i]; for (u32 i = 0; i < 4; i++) axis[i] = x.stick[i];   // axis: right x, right y, left x, left y
    if (press_text && port < 2) {                                    // both ways at once is the middle
        int push[4]{}, far_[4]{}; read_presses(); double now = seconds(); for (auto& p : presses) if (p.port == port && now >= p.from && now < p.to) { if (p.input < 16) press[p.input] = 255; else { static const u8 kAxis[4] = { 2, 3, 0, 1 }; int i = p.input - 16; push[kAxis[i >> 1]] |= i & 1 ? 2 : 1; far_[kAxis[i >> 1]] = std::max(far_[kAxis[i >> 1]], p.percent); } }
        std::erase_if(presses, [&](const Press& p) { return p.port == port && now >= p.to; }); for (int a = 0; a < 4; a++) if (push[a]) axis[a] = push[a] == 1 ? (u32)(128 - 128 * far_[a] / 100) : push[a] == 2 ? (u32)(128 + 127 * far_[a] / 100) : 128;
    }
    if (const u32 mask = seconds() < guard_until ? guard_mask.load() : 0; mask || guard_held) for (u32 i = 0, bit = 1; i < 16; i++, bit <<= 1) {      // pads_guard. A press that was kept away stays away until it is let go
        if (mask & bit && press[i] && !(guard_held & bit << 16 * (port & 1))) guard_seen |= bit; if (press[i] && (mask & bit || guard_held & bit << 16 * (port & 1))) { guard_held |= bit << 16 * (port & 1); press[i] = 0; } else guard_held &= ~(bit << 16 * (port & 1)); }
    if (port == (u32)std::max(first_port(), 0)) { double now = seconds(); if (sending && now >= send_until) sending = 0; else if (!sending) if ((sending = send_mask.exchange(0))) send_until = now + 0.07; for (u32 i = 0; i < 16; i++) if (sending >> i & 1) press[i] = 255; }
    if (tapped(port) == 2 && tap.input < 16) press[tap.input] = 255;
    if (game.hands) game.hands(port, press, axis);
    memset(b, 0, VALUES * 2); for (u32 i = 0; i < 16; i++) if (press[i]) b[2 + (i >> 3)] |= (u16)(1 << (i & 7)); for (u32 i = 0; i < 4; i++) b[4 + i] = (u16)axis[i];
    if (setting & PRESS_ON) for (u32 i = 0; i < 12; i++) b[8 + i] = (u16)press[kPressure[i]];
    if (setting & SENSOR_ON) for (u32 i = 0; i < 4; i++) b[20 + i] = x.motion[i];
    tape_port(port, b);
}

static_assert((int)ButtonSet::XBOX == input::XBOX && (int)ButtonSet::SWITCH == input::NINTENDO && (int)ButtonSet::KEYBOARD == input::KEYBOARD);
static void show_pictures() {                                         // the pictures of the buttons follow the device that was used last, and the keys that are set. A look 20 times a second
    static u64 next; static u32 seen; static bool first = true; u64 now = micros(); if (now < next) return; next = now + 50000; u32 n = input::pictures_changed(); if (n == seen && !first) return; seen = n; first = false;
    int p = first_port(); u32 port = p < 0 ? 0 : p; buttons_show((ButtonSet)input::pictures(), button_keys(where_is(port), scheme_of(port)));
}

static void controller_lost(uint32_t, bool gone) {                    // the thread of the devices
    if (gone) { log("the player's controller is gone: the game waits"); const u32 who = players_of(); const std::string t = menus::tr("The controller is gone. Any controller or key goes on."); if (who && !(who & (who - 1))) notice_stays(t); else notice(t, 0); }      // with one player the game waits, and the message with it; else it plays on
    else { notice_stays(""); if (pause_holds() || pause_host.paused()) pads_let_go(); }      // the press that goes on is an answer to us: in the pause menu it would choose something
    pause_self(PAUSE_CONTROLLER, gone);
}
LIB(cellPadInit) {
    Lock l; if (most) return PAD_ALREADY; if (!A(0) || A(0) > MOST_PADS) return PAD_BAD;
    input::host = { [] { return plug_text || pad_host.in_front(); }, where_is, scheme_of, first_port, [](const char* s) { log("%s", s); }, input::host.menu, controller_lost, [] { static const std::string f = paths.user + "/controllers.txt"; return f.c_str(); }, input::host.leads, players_of, triggers_of, happens_of }; if (!input::start()) log("controllers and keys do not work: no thread"); if (plug_text) { std::thread(plug, 0).detach(); if (strstr(plug_text, "p2=")) std::thread([] { Sleep(1500); plug(1); }).detach(); }
    most = A(0); for (auto& p : ports) p = Port{}; return OK;
}
LIB(cellPadEnd) { Lock l; if (!most) return PAD_NOT_STARTED; most = 0; hush(); return OK; }
LIB(cellPadGetInfo2) {  // { most, connected, system info, status[7], setting[7], capability[7], type[7] }
    Lock l; if (!most) return PAD_NOT_STARTED; show_pictures(); u32 i = A(0), n = 0, count = std::min<u32>(most, PORTS); if (!i) return PAD_BAD; look(); memset(m + i, 0, 12 + 16 * PORTS); st32(m + i, count); st32(m + i + 8, tap.port >= PORTS && intercepted() ? INTERCEPTED : 0);
    for (u32 p = 0; p < count; p++) {                                 // a change is told once
        Port& x = ports[p]; st32(m + i + 12 + p * 4, (x.there ? CONNECTED : 0) | (x.news ? ASSIGN_CHANGES : 0)); x.news = false; st32(m + i + 40 + p * 4, x.setting); if (x.there) { n++; st32(m + i + 68 + p * 4, CAPABILITY); }
    }
    st32(m + i + 4, n); return OK;
}
static u64 check(u32 port) { return !most ? PAD_NOT_STARTED : port >= MOST_PADS ? PAD_BAD : port >= std::min<u32>(most, PORTS) || !ports[port].there ? PAD_NO_DEVICE : OK; }
LIB(cellPadGetData) {  // (port, { length, value[64] }): length 0 = nothing new. A controller with motion sensors never rests, so with them on there is something new every 10 ms, which the game's own filter counts on
    Lock l; if (!most) return PAD_NOT_STARTED; look(); if (u64 r = check(A(0))) return r; if (!A(1)) return PAD_BAD; Port& p = ports[A(0)]; if (!tapped(A(0)) && intercepted()) { st32(m + A(1), 0); return OK; }
    u16 b[VALUES]; read_port(A(0), p.setting, b); u64 now = micros(); bool sensors = p.setting & SENSOR_ON; u32 length = sensors ? 24 : p.setting & PRESS_ON ? 20 : 8; b[1] = (u16)(0x70 | length / 2);
    if (!p.resend && !memcmp(b, p.last, sizeof b) && !(sensors && now - p.sent_at >= 10000)) { st32(m + A(1), 0); return OK; }
    p.resend = false; p.sent_at = now; memcpy(p.last, b, sizeof b); st32(m + A(1), length); for (u32 i = 0; i < 64; i++) st16(m + A(1) + 4 + i * 2, i < VALUES ? b[i] : 0); return OK;
}
LIB(cellPadClearBuf) { Lock l; if (!most) return PAD_NOT_STARTED; look(); if (u64 r = check(A(0))) return r; ports[A(0)].resend = true; return OK; }   // what is held is told again
LIB(cellPadSetPortSetting) { Lock l; if (!most) return PAD_NOT_STARTED; if (A(0) >= MOST_PADS) return PAD_BAD; if (A(0) < PORTS) ports[A(0)].setting = A(1) & (PRESS_ON | SENSOR_ON); return OK; }
// The older forms. The old list: { most, connected, system info, maker[127], product[127], status[127] }, half words and bytes; status is only "there"
LIB(cellPadGetInfo) {
    Lock l; if (!most) return PAD_NOT_STARTED; show_pictures(); u32 i = A(0), n = 0, count = std::min<u32>(most, PORTS); if (!i) return PAD_BAD; look(); memset(m + i, 0, 12 + 5 * MOST_PADS); st32(m + i, count); st32(m + i + 8, intercepted() ? INTERCEPTED : 0);
    for (u32 p = 0; p < count; p++) if (ports[p].there) { n++; st16(m + i + 12 + p * 2, 0x054C); st16(m + i + 12 + 2 * MOST_PADS + p * 2, 0x0268); m[i + 12 + 4 * MOST_PADS + p] = CONNECTED; }      // Sony's own controller
    st32(m + i + 4, n); return OK;
}
static u64 can(u32 port) { Lock l; look(); u64 r = check(port); return r ? r : 1; }                                        // 1: yes, every controller here is like Sony's
static u64 turn(u32 port, u32 bit, u32 on) { Lock l; look(); if (u64 r = check(port)) return r; if (on > 1) return PAD_BAD; u32& s = ports[port].setting; s = on ? s | bit : s & ~bit; return OK; }
LIB(cellPadInfoPressMode) { return can(A(0)); }
LIB(cellPadInfoSensorMode) { return can(A(0)); }
LIB(cellPadSetPressMode) { return turn(A(0), PRESS_ON, A(1)); }
LIB(cellPadSetSensorMode) { return turn(A(0), SENSOR_ON, A(1)); }
LIB(cellPadSetActDirect) {  // (port, { small motor on, large motor 0..255, 6 zeros }); stays until it is changed
    Lock l; if (!most) return PAD_NOT_STARTED; if (A(0) >= MOST_PADS || !A(1)) return PAD_BAD; const u8* p = m + A(1); for (int i = 2; i < 8; i++) if (p[i]) return PAD_BAD;
    if (u64 r = check(A(0))) return r; if (!intercepted()) input::rumble(A(0), p[0], p[1]); return OK;
}

// ---- keyboard of the console: started, but nothing is plugged in. The game would only read it to press buttons of a pad with keys of its own choice, which the input layer does better
static const u64 KB_BAD = 0xFFFFFFFF80121002ull, KB_ALREADY = 0xFFFFFFFF80121003ull, KB_NOT_STARTED = 0xFFFFFFFF80121004ull, KB_NO_DEVICE = 0xFFFFFFFF80121007ull; static std::atomic<u32> keyboards;
LIB(cellKbInit) { if (keyboards) return KB_ALREADY; if (!A(0) || A(0) > MOST_PADS) return KB_BAD; keyboards = std::min<u32>(A(0), PORTS); return OK; }
LIB(cellKbEnd) { return keyboards.exchange(0) ? OK : KB_NOT_STARTED; }
LIB(cellKbSetReadMode) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || A(1) > 1 ? KB_BAD : OK; }
LIB(cellKbSetCodeType) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || A(1) > 1 ? KB_BAD : OK; }
LIB(cellKbGetInfo) { if (!keyboards) return KB_NOT_STARTED; if (!A(0)) return KB_BAD; memset(m + A(0), 0, 12 + MOST_PADS); st32(m + A(0), keyboards); return OK; }   // { most, connected, system info, status[127] }
// The console's mouse and USB devices of other makers: started, and nothing is plugged in
static std::atomic<bool> mice, usb;
LIB(cellMouseInit) { if (!A(0) || A(0) > MOST_PADS) return 0xFFFFFFFF80121202ull; return mice.exchange(true) ? 0xFFFFFFFF80121203ull : OK; }      // the numbers are those of the keyboard's errors, one row further: from memory
LIB(cellMouseEnd) { return mice.exchange(false) ? OK : 0xFFFFFFFF80121204ull; }
LIB(cellUsbdInit) { return usb.exchange(true) ? 0xFFFFFFFF80110002ull : OK; }
LIB(cellUsbdEnd) { return usb.exchange(false) ? OK : 0xFFFFFFFF80110001ull; }
LIB(cellUsbPspcmCalcPoolSize) { return 0xFFFFFFFF80110404ull; }      // a PSP on a cable, which a PC has none of: no memory for it. The game says that it cannot connect
LIB(cellUsbPspcmEnd) { return OK; }
LIB(cellKbSetLEDStatus) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS ? KB_BAD : KB_NO_DEVICE; }
LIB(cellKbClearBuf) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS ? KB_BAD : KB_NO_DEVICE; }
LIB(cellKbGetConfiguration) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || !A(1) ? KB_BAD : KB_NO_DEVICE; }
LIB(cellKbRead) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || !A(1) ? KB_BAD : KB_NO_DEVICE; }
}
