// sys_io: the console's controllers, filled by the input layer (input.h) with whatever is plugged in, and a console keyboard that is never connected.
#include "game.h"
#include "pads.h"
#include "input.h"
#include "button_pictures.h"
#include <algorithm>
#include <cstring>

namespace tmx::rt {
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
void pads_quiet() { input::quiet(); }                                 // without the lock: whoever holds it may be the thread that stops the program
static void hush() { for (u32 p = 0; p < PORTS; p++) input::rumble(p, 0, 0); }
// Buttons without hands, for automatic runs: TMX_PRESS="12:start,14.5:cross/0.3,20:lx-/2" = { seconds since the start : name / seconds held (0.2) }. TMX_PRESS=@file: the file may grow while
// the game runs, and what is new in it counts from the moment it is read. "20:mouse=300=-50" moves the mouse that way at once, for a game that asks pads_mouse. They work with any window in front.
// The file is looked at every 100 ms, with TMX_PRESS_MS=8 every 8: for a player outside the game that has to aim.
struct Press { double from, to; PadInput input; }; static std::vector<Press> presses; struct Move { double at; float right, down; }; static std::vector<Move> moves; static const char* press_text = getenv("TMX_PRESS");
static void add_presses(const std::string& s, double since) {
    for (size_t a = 0, b; a < s.size(); a = b + 1) {
        b = std::min(s.find_first_of(", \r\n", a), s.size()); std::string x = s.substr(a, b - a), n = x; if (x.empty()) continue; double at = 0, held = 0.2; if (size_t k = n.find(':'); k != n.npos) { at = atof(n.c_str()); n = n.substr(k + 1); } if (size_t k = n.find('/'); k != n.npos) { held = atof(n.c_str() + k + 1); n.resize(k); }
        if (float r, d; sscanf(n.c_str(), "mouse=%f=%f", &r, &d) == 2) { moves.push_back({ since + at, r, d }); continue; }
        if (int i = pad_input_named(n); i >= 0) presses.push_back({ since + at, since + at + held, (PadInput)i }); else log("TMX_PRESS: %s is not known", x.c_str());
    }
}
static void read_presses() {
    static bool first = true; static u64 next; static long seen; if (!press_text) return; if (*press_text != '@') { if (first) add_presses(press_text, 0); first = false; return; } u64 now = micros(); static const u64 every = [] { const char* t = getenv("TMX_PRESS_MS"); int k = t ? atoi(t) : 0; return (u64)(k > 0 ? k : 100) * 1000; }(); if (now < next) return; next = now + every;
    if (FILE* f = fopen(press_text + 1, "rb")) { std::string s; fseek(f, 0, SEEK_END); long n = ftell(f); if (n > seen) { s.resize(n - seen); fseek(f, seen, SEEK_SET); s.resize(fread(s.data(), 1, s.size(), f)); size_t end = s.rfind('\n'); s.resize(end == s.npos ? 0 : end + 1); seen += (long)s.size(); } fclose(f); add_presses(s, seconds()); }   // whole lines only
}
static void look() {                                                  // what is connected now
    u32 now = input::connected() | (press_text ? 1 : 0); for (u32 p = 0; p < std::min<u32>(most, PORTS); p++) { bool there = now >> p & 1; if (there != ports[p].there) { ports[p].there = there; ports[p].news = ports[p].resend = true; } }
}
// Until a window of ours has been in front for the first time there is nothing to compare with, and controllers count. Later another program in front is like the console's own menu: the game gets nothing.
static bool taken, letting_go; static u64 let_go_since;               // the press that answered a question must not reach the game
void pads_take(bool on) { Lock l; if (taken && !on) { letting_go = true; let_go_since = micros(); } taken = on; }
static bool anything_held();
static bool intercepted() {
    if (letting_go && (!anything_held() || micros() - let_go_since > 2000000)) { letting_go = false; input::forget(); }
    if (!taken && !letting_go) { if (press_text || input::works_behind()) return false; bool front = pad_host.in_front(); if (front) was_in_front = true; if (front || !was_in_front) return false; }
    hush(); input::forget(); for (auto& p : ports) p.resend = true; return true;
}
static u32 held_now(bool keys) {                                      // lock held
    input::Pad p; input::look(p, keys); u32 r = 0; for (u32 i = 0; i < 16; i++) if (p.press[i] > (i == PAD_L2 || i == PAD_R2 ? 128 : 0)) r |= 1u << i; static const u8 kFirst[4] = { PAD_RIGHT_X_MINUS, PAD_RIGHT_Y_MINUS, PAD_LEFT_X_MINUS, PAD_LEFT_Y_MINUS }; for (u32 i = 0; i < 4; i++) r |= (u32)(p.stick[i] < 66) << kFirst[i] | (u32)(p.stick[i] > 190) << (kFirst[i] + 1);
    if (press_text) { read_presses(); double now = seconds(); for (auto& x : presses) if (now >= x.from && now < x.to) r |= 1u << x.input; } return r;
}
bool pads_mouse(u32 port, float& right, float& down) {
    input::take_mouse(port, right, down); if (press_text && !port) { Lock l; read_presses(); double now = seconds(); std::erase_if(moves, [&](const Move& x) { if (now < x.at) return false; right += x.right; down += x.down; return true; }); } return right || down;
}
u32 pads_held() { Lock l; return held_now(false); }
static bool anything_held() { return held_now(true) || input::anything_down(); }
static void read_port(u32 port, u32 setting, u16* b) {  // the console's order: two button words, right and left stick, pressure, motion
    static const PadInput kPressure[12] = { PAD_RIGHT, PAD_LEFT, PAD_UP, PAD_DOWN, PAD_TRIANGLE, PAD_CIRCLE, PAD_CROSS, PAD_SQUARE, PAD_L1, PAD_R1, PAD_L2, PAD_R2 };
    input::Pad x; input::read(port, x); u32 press[16], axis[4]; for (u32 i = 0; i < 16; i++) press[i] = x.press[i]; for (u32 i = 0; i < 4; i++) axis[i] = x.stick[i];   // axis: right x, right y, left x, left y
    if (press_text && port == 0) {                                    // both ways at once is the middle
        int push[4]{}; read_presses(); double now = seconds(); for (auto& p : presses) if (now >= p.from && now < p.to) { if (p.input < 16) press[p.input] = 255; else { static const u8 kAxis[4] = { 2, 3, 0, 1 }; int i = p.input - 16; push[kAxis[i >> 1]] |= i & 1 ? 2 : 1; } }
        std::erase_if(presses, [&](const Press& p) { return now >= p.to; }); for (int a = 0; a < 4; a++) if (push[a]) axis[a] = push[a] == 1 ? 0 : push[a] == 2 ? 255 : 128;
    }
    memset(b, 0, VALUES * 2); for (u32 i = 0; i < 16; i++) if (press[i]) b[2 + (i >> 3)] |= (u16)(1 << (i & 7)); for (u32 i = 0; i < 4; i++) b[4 + i] = (u16)axis[i];
    if (setting & PRESS_ON) for (u32 i = 0; i < 12; i++) b[8 + i] = (u16)press[kPressure[i]];
    if (setting & SENSOR_ON) for (u32 i = 0; i < 4; i++) b[20 + i] = x.motion[i];
}

static_assert((int)ButtonSet::XBOX == input::XBOX && (int)ButtonSet::SWITCH == input::NINTENDO && (int)ButtonSet::KEYBOARD == input::KEYBOARD);
// The game knows what its players do. Without its answers: what the input layer takes by itself (input::Host)
static input::Where where_is(u32 port) { return game.where ? (input::Where)game.where(port) : input::IN_CAR; } static input::Scheme scheme_of(u32 port) { return game.scheme ? (input::Scheme)game.scheme(port) : input::CLASSIC; } static int first_port() { return game.first_port ? game.first_port() : -1; }
static void show_pictures() {                                         // the pictures of the buttons follow the device that was used last, and the keys that are set. A look 20 times a second
    static u64 next; static u32 seen; static bool first = true; u64 now = micros(); if (now < next) return; next = now + 50000; u32 n = input::pictures_changed(); if (n == seen && !first) return; seen = n; first = false;
    int p = first_port(); u32 port = p < 0 ? 0 : p; buttons_show((ButtonSet)input::pictures(), button_keys(where_is(port), scheme_of(port)));
}

LIB(cellPadInit) {
    Lock l; if (most) return PAD_ALREADY; if (!A(0) || A(0) > MOST_PADS) return PAD_BAD;
    input::host = { [] { return pad_host.in_front(); }, where_is, scheme_of, first_port, [](const char* s) { log("%s", s); }, input::host.menu }; if (!input::start()) log("controllers and keys do not work: no thread");
    most = A(0); for (auto& p : ports) p = Port{}; return OK;
}
LIB(cellPadEnd) { Lock l; if (!most) return PAD_NOT_STARTED; most = 0; hush(); return OK; }
LIB(cellPadGetInfo2) {  // { most, connected, system info, status[7], setting[7], capability[7], type[7] }
    Lock l; if (!most) return PAD_NOT_STARTED; show_pictures(); u32 i = A(0), n = 0, count = std::min<u32>(most, PORTS); if (!i) return PAD_BAD; look(); memset(m + i, 0, 12 + 16 * PORTS); st32(m + i, count); st32(m + i + 8, intercepted() ? INTERCEPTED : 0);
    for (u32 p = 0; p < count; p++) {                                 // a change is told once
        Port& x = ports[p]; st32(m + i + 12 + p * 4, (x.there ? CONNECTED : 0) | (x.news ? ASSIGN_CHANGES : 0)); x.news = false; st32(m + i + 40 + p * 4, x.setting); if (x.there) { n++; st32(m + i + 68 + p * 4, CAPABILITY); }
    }
    st32(m + i + 4, n); return OK;
}
static u64 check(u32 port) { return !most ? PAD_NOT_STARTED : port >= MOST_PADS ? PAD_BAD : port >= std::min<u32>(most, PORTS) || !ports[port].there ? PAD_NO_DEVICE : OK; }
LIB(cellPadGetData) {  // (port, { length, value[64] }): length 0 = nothing new. A controller with motion sensors never rests, so with them on there is something new every 10 ms, which the game's own filter counts on
    Lock l; if (!most) return PAD_NOT_STARTED; look(); if (u64 r = check(A(0))) return r; if (!A(1)) return PAD_BAD; Port& p = ports[A(0)]; if (intercepted()) { st32(m + A(1), 0); return OK; }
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
LIB(cellKbSetCodeType) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || A(1) > 1 ? KB_BAD : OK; }
LIB(cellKbGetInfo) { if (!keyboards) return KB_NOT_STARTED; if (!A(0)) return KB_BAD; memset(m + A(0), 0, 12 + MOST_PADS); st32(m + A(0), keyboards); return OK; }   // { most, connected, system info, status[127] }
LIB(cellKbRead) { return !keyboards ? KB_NOT_STARTED : A(0) >= MOST_PADS || !A(1) ? KB_BAD : KB_NO_DEVICE; }
}
