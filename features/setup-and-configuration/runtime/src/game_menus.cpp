// See game_menus.h. The game's menus are C++ objects in its memory with tables of virtual functions. Some entries of these tables are set to functions of this file; they call the game's own function
// and add what is new. Everything here runs on the game's thread that runs the menus, except what the window says (message). All addresses belong to version 1.06 and are compared before anything is changed.
#include "game_menus.h"
#include "button_pictures.h"
#include "input.h"
#include "menu_inner.h"
#include "upscale_menu.h"
#include "trophies.h"
#include "trophies_page.h"
#include "dialogs.h"
#if __has_include("photo.h")
#include "photo.h"
#endif
#include "menu_calibration.h"
#include "menu_movie.h"
#include "menu_spots.h"
#include "menu_texts.h"
#include "menu_extras.h"
#include "pads.h"
#include "photo.h"
#include "window.h"
#include "../../launcher/src/options.h"
#include "../../launcher/src/pc_settings.h"
#include <algorithm>
#include <set>
#include <thread>
#include <windowsx.h>
namespace tmx::rt { std::string sound_device_row(); }                    // launcher/overlay/connect.cpp
namespace tmx::rt::menus {
using std::string; using std::wstring; using namespace inner;
namespace inner { Book* book; Pointer pointer; u32 pool, pool_at, values; Hook* hooks; u64 original(Ppu& c, u8* m, int i) { g_code[(hooks[i].code - g_code_begin) / 4](c, m); return c.r[3]; } }
namespace {
struct Arg { int kind; double number; u32 text; }; Arg num(double x) { return { 3, x, 0 }; } Arg yes(bool x) { return { 2, x ? 1.0 : 0.0, 0 }; } Arg str(const string& s) { return { 4, 0, plain(s) }; } Arg wstr(const string& s) { return { 5, 0, wide_text(s) }; }
void invoke(Ppu& c, u32 page, const string& name, std::initializer_list<Arg> a) {       // a function of the movie
    u32 view = rd(page + 88); if (!view) return; memset(g + values, 0, 16 * 8); u32 at = values + 16; for (auto& x : a) { st32(g + at + 4, x.kind); if (x.kind == 3) st64(g + at + 8, d2u(x.number)); else if (x.kind == 2) st8(g + at + 8, x.number != 0); else st32(g + at + 8, x.text); at += 16; }
    u32 f = rd(rd(rd(view) + 88)), n = plain(name); run(c, f, { view, n, values, values + 16, (u64)a.size() }); if (rd(values + 4) & 0x40) { run(c, AT(0x8280B8), { rd(values), values, rd(values + 8) }); st32(g + values, 0); }
}
// ---- shared
std::atomic<bool> on; u32 menus() { return rd(AT(0xF52408)); }
void leave_game(int how) { if (how == 0) pc::quit(); else if (how == 1) pc::restart(); else pc::setup_again(); }
std::atomic<bool> waits; std::atomic<double> waited = -9.0;            // for a key: what F2 and F11 do in the window must not happen as well
bool for_pad = false;                                                 // the row that waits is one of the controller's buttons
string key_name(int k) { return k == input::WHEEL_UP ? "Wheel up" : k == input::WHEEL_DOWN ? "Wheel down" : k < 256 ? pc::key_name(k) : for_pad && k >= input::PAD_CODE ? input::key_name(k) : ""; }
gpu::WindowHooks theirs;
bool message(HWND h, UINT m, WPARAM a, LPARAM b, LRESULT& r) {
    if (calibration_message(m, b)) { r = 0; return true; }
    if (m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) { RECT q; if (GetClientRect(h, &q) && q.right > 0 && q.bottom > 0) { float s = std::min(q.right / 1280.f, q.bottom / 720.f), x = (GET_X_LPARAM(b) - (q.right - 1280 * s) / 2) / s, y = (GET_Y_LPARAM(b) - (q.bottom - 720 * s) / 2) / s; std::lock_guard l(pointer.lock); if (fabsf(x - pointer.x) + fabsf(y - pointer.y) > 0.5f || m != WM_MOUSEMOVE) pointer.moved = true; pointer.x = x; pointer.y = y; if (m != WM_MOUSEMOVE) pointer.pressed = seconds(); } }
    if ((m == WM_KEYDOWN || m == WM_KEYUP) && (a == VK_F2 || a == VK_F11) && (waits || seconds() - waited < 0.4)) { r = 0; return true; }
    return theirs.message && theirs.message(h, m, a, b, r);
}
// The setup remembers for which graphics card the shaders were made (launcher/src/app.cpp). Without that the next start makes them, in its own window
wstring setup_file() { return ui::widen(paths.user + "/setup.ini"); } bool installed() { string t, v; ui::Ini i; return ui::read_file(setup_file(), t) && (i.parse(t), i.find("setup", "installed", v)) && !v.empty(); }
void shaders_again() { string t; ui::Ini i; if (!ui::read_file(setup_file(), t)) return; i.parse(t); i.set("setup", "graphics", ""); i.set("setup", "driver", ""); i.set("setup", "shaders", "anew");       // app.cpp takes the old ones away first
    if (ui::write_file(setup_file(), i.text())) { log("menus: shaders again"); leave_game(1); } }
// What the player is asked while a controller is taught (input_teach.h)
string teach_words(bool& over) {
    const auto t = input::teaching(); over = !t.on; if (!t.on) return !t.done || !t.answers ? tr("The controller was not changed.") : filled(tr("%1 is set up. It works from now on and is remembered."), t.name);
    if (!t.found) return tr("Press any button on the controller you want to set up.  Esc: stop."); static const input::Input kAsks[16] = { input::CROSS, input::CIRCLE, input::SQUARE, input::TRIANGLE, input::L1, input::R1, input::L2, input::R2, input::SELECT, input::START, input::L3, input::R3, input::UP, input::DOWN, input::LEFT, input::RIGHT };
    static const char* const kWhere[20] = { "the lower of the four buttons on the right", "the right one of the four buttons", "the left one of the four buttons", "the upper one of the four buttons", "the upper left shoulder button", "the upper right shoulder button", "the lower left shoulder button or trigger", "the lower right shoulder button or trigger", "Select, Back or Share", "Start, Menu or Options", "the left stick itself, pressed in", "the right stick itself, pressed in", "the direction pad up", "the direction pad down", "the direction pad to the left", "the direction pad to the right", "the left stick to the right", "the left stick down", "the right stick to the right", "the right stick down" };
    const int k = std::clamp(t.ask, 0, 19); string what = tr(kWhere[k]); if (k < 12) what += string(" (") + tr(input::label(input::PLAYSTATION, kAsks[k])) + ")"; return t.name + ", " + std::to_string(k + 1) + " / 20:  " + filled(tr(k < 16 ? "Press %1." : "Push %1."), what) + "  " + tr("Right arrow, or wait: there is no such button.  Esc: stop.");
}
// For tests without hands: TMX_MENU_HANDS="30:key Down;31:wheel -1;32:move 640,360;33:click 640,360": seconds since the start; x and y as in the movie. Keys go into the input layer and messages to this window alone, never to Windows.
// Also: hold Down,900 (a key held for so many milliseconds, with its repeats), pad cross (a pretended Xbox controller, plugged in at its first button), pad gone, set KEY VALUE (a row of the settings, by the same way as the pages take: set vsync 0). TMX_MENU_HANDS=@FILE: the file may grow while the game runs, a step in each line
void play_hands(const string& p) {
    static u32 pad; for (size_t a = 0; a < p.size();) {
        size_t e = std::min(p.find(';', a), p.size()); string x = p.substr(a, e - a); a = e + 1; double t = 0; char what[16] = {}, arg[40] = {}; if (sscanf(x.c_str(), "%lf:%15s %39[^;]", &t, what, arg) != 3) { log("menus: TMX_MENU_HANDS: %s is not known", x.c_str()); continue; } while (seconds() < t) Sleep(5); input::host.in_front = [] { return true; };       // pads.cpp sets it when the game asks for controllers
        string w = what; HWND h = gpu::window(); auto tap = [&](int k, int ms = 100) { bool window_too = h && k >= VK_F1 && k <= VK_F24; if (window_too) PostMessageW(h, WM_KEYDOWN, (WPARAM)k, 1); for (int i = 0; i <= ms; i += 33) { input::feed_key(k, true); Sleep(i + 33 <= ms ? 33 : ms - i); } input::feed_key(k, false); if (window_too) PostMessageW(h, WM_KEYUP, (WPARAM)k, (LPARAM)(3u << 30 | 1)); };
        if (w == "key" || w == "hold") { int ms = 100; string name = arg; if (size_t c = name.rfind(','); w == "hold" && c != string::npos) { ms = atoi(name.c_str() + c + 1); name.resize(c); } int k = input::key_code(name); if (!k) log("menus: no key is called %s", name.c_str()); else tap(k, ms); } else if (w == "wheel") input::feed_wheel(atoi(arg));
        else if (w == "pad") { if (!strcmp(arg, "gone")) { if (pad) input::pretend_gone(pad); pad = 0; continue; } if (!pad) { pad = input::pretend(input::XBOX_360); Sleep(700); } int i = pad_input_named(arg); auto codes = i < 0 ? std::vector<int>{} : input::keys_of((input::Target)i, true); if (!pad || codes.empty()) { log("menus: no button of a controller is called %s", arg); continue; } input::pretend_button(pad, codes[0], 255); Sleep(110); input::pretend_button(pad, codes[0], 0); }
        else if (w == "grey") { static std::set<string> dark; const string k = arg; if (!dark.erase(k)) dark.insert(k); pc::grey(k, [k] { return dark.count(k) ? string("Needs \"Effects on the graphics card\".") : string(); }); }      // a row that another setting has taken over; once more: it is back
        else if (w == "trophy") log("menus: trophy %s: %s", arg, trophies::give((u32)atoi(arg)) ? "given" : "not given");
        else if (w == "set") { string k = arg, v; if (size_t c = k.find(' '); c != string::npos) { v = k.substr(c + 1); k.resize(c); } const bool ok = pc::set_value(k, v); log("menus: set %s to %s%s", k.c_str(), v.c_str(), ok ? "" : ": REFUSED"); }
        else { float px = 0, py = 0; RECT r{}; if (!h || sscanf(arg, "%f,%f", &px, &py) != 2 || !GetClientRect(h, &r)) continue; float s = std::min(r.right / 1280.f, r.bottom / 720.f); LPARAM at = MAKELPARAM((int)(px * s + (r.right - 1280 * s) / 2), (int)(py * s + (r.bottom - 720 * s) / 2)); input::feed_mouse(120, 0); PostMessageW(h, WM_MOUSEMOVE, 0, at); if (w == "click") { Sleep(60); PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, at); tap(VK_LBUTTON); PostMessageW(h, WM_LBUTTONUP, 0, at); } } }
}
void hands(const char* plan) {
    if (*plan != '@') { std::thread([p = string(plan)] { play_hands(p); }).detach(); return; }
    std::thread([f = string(plan + 1)] { size_t seen = 0; for (;; Sleep(15)) { string s; ui::read_file(ui::widen(f), s); size_t e = s.rfind('\n'); if (e == string::npos || e + 1 <= seen) continue; s = s.substr(seen, e + 1 - seen); seen = e + 1; string p; for (char c : s) if (c == '\n') p += ';'; else if (c != '\r') p += c; play_hands(p); } }).detach();       // whole lines only
}
// Which players the menus listen to now, a bit for each port, 0 = no menu is open. Asked by the input layer, which sends the keys to one of them (input.cpp). A page says it in its byte +84 (0: all the menus have, the word at +180 of their manager, a part of the menus; a page knows its manager at +12); there are four levels of pages, in a match one for each player.
// Another thread asks, so nothing here may trip over a page that is just being taken away
u32 look_word(u32 a) { u32 v = 0; SIZE_T n; return a > 0x10000 && ReadProcessMemory(GetCurrentProcess(), g + a, &v, 4, &n) && n == 4 ? _byteswap_ulong(v) : 0; }
u32 listening() {
    static const struct { u32 menus, manager; } kMenus[] = { { AT(0xF5283C), 4 }, { AT(0xF52D94), 4 }, { AT(0xF52C18), 4 }, { AT(0xF52408), 300 } };       // in a match: challenges and story, several players at this PC, online; and those outside
    if (!on) return 0; u32 mask = 0; for (auto& x : kMenus) {
        u32 m = look_word(x.menus); if (!m) continue; m += x.manager; const u32 all = look_word(m + 180); for (u32 i = 0; i < 4; i++) { u32 d = look_word(m + i * 4 + 10768); if (d > 9) continue; u32 p = look_word(m + i * 40 + d * 4 + 16); if (!p || look_word(p + 12) != m) continue; watch_page(p); u32 own = look_word(p + 84) >> 24; mask |= own ? own : all; } mask &= (1u << input::PORTS) - 1; if (mask) break; }
    static std::atomic<u32> told{ ~0u }; if (told.exchange(mask) != mask) log("menus: listen to the controllers %02X", mask); return mask;
}
// ---- a list of buttons of the game gets one more: its tables are as long as they must be, so longer ones take their place
void more_room(u32 list, int extra) {
    int n = ld8(g + list + 32), cap = ld8(g + list + 33); if (cap >= n + extra) return; int now = n + extra; auto copy = [&](u32 field, int size) { u32 from = rd(list + field); if (!from) return; u32 to = library_memory.take((u32)(now * size + 16), 16); memcpy(g + to, g + from, (size_t)(n * size)); st32(g + list + field, to); };
    copy(28, 4); for (u32 f : { 60u, 64u, 68u, 72u }) copy(f, 1); st8(g + list + 33, now);
}
u32 store, factory;                                                   // a factory for the game's own parts, with memory of ours
bool add_button(Ppu& c, u32 page, u32 list, const char* name, const string& label) {      // as the game adds the others (f_49110C)
    if (!list || !rd(page + 88)) return false; more_room(list, 1); if (!store) store = stack_of(0x10000, "menus"); if (!factory) factory = make_factory(library_memory.take(32, 16), store, rd(page + 12), 0); st32(g + factory + 4, rd(page + 12) + 10800);
    u32 text = library_memory.take((u32)label.size() * 2 + 32, 16); auto v = big(label); memcpy(g + text, v.data(), v.size() - 16); u32 n = plain(name), b = (u32)run(c, AT(0x5F7FBC), { factory, 0, 0, text, n, rd(page + 88) }); if (!b) return false; run(c, AT(0x5F1A0C), { list, b, plain(name), rd(page + 88) }); int i = ld8(g + list + 32) - 1; run(c, AT(0x5CE164), { run(c, AT(0x5D8C24), { list + 4, (u64)i }), 8, 1 }); return true;
}
// ---- the page in the movie
u32 page, page_table, back_to; Shown in_view; std::vector<Line> drawn; string drawn_hint, drawn_title; bool drawn_apply = false; bool entering; double entered; std::atomic<bool> showing;
bool alone(const Line& l) { return !l.chooses && !l.fixed && l.value.empty(); }
string P(const char* f) { return string(kPage) + "." + f; } string N(const char* f, int i) { return f + std::to_string(i); }
void vis(Ppu& c, const string& part, bool x) { invoke(c, page, "EspManager.SetMovieClipVis", { str(kPage), str(part), yes(x) }); } void vis2(Ppu& c, const string& a, const string& b, bool x) { invoke(c, page, "EspManager.SetMovieClipVis_2", { str(kPage), str(a), str(b), yes(x) }); }
// SÉLECTIONNER and SELECCIONAR are longer than their place and ran into the next picture: the game's own shorter word, behind what stands before the first letter (the sign for the picture of the button)
u32 accept(Ppu&, u32 text) { std::vector<u8> v; for (int i = 0; i < 4 && ld16(g + text + i * 2) != 'S'; i++) { v.push_back(ld8(g + text + i * 2)); v.push_back(ld8(g + text + i * 2 + 1)); } auto w = big(tr("ACCEPT")); v.insert(v.end(), w.begin(), w.end()); return give(v.data(), (u32)v.size() - 16); }
void set_text(Ppu& c, const string& part, const string& s) { invoke(c, page, P("SetNonBtnText"), { str(part), wstr(s) }); }
int focus_name() { int i = in_view.place(book->view().focus); auto& l = book->view().lines[(size_t)book->view().focus]; return alone(l) ? kRows + i : i; }
// Moving a line by hand takes it out of the movie's own animation, with the brightness it has at that moment. A line that was moved for the first time while the page before it had just faded out stayed dark for ever
void move(Ppu& c, int i, bool list) { invoke(c, page, P("SetMcX"), { str(N("act", i)), num((list ? 236 : kValueLeft + 22) + kActBefore - 271.15) }); invoke(c, page, P("tmxShow"), { str(N("act", i)) }); }
int lit = -1;                                                         // the line the movie shows as chosen: it stays so while the page is away
void draw(Ppu& c, bool all) {                                         // what differs from what the page shows. all: before it comes in, the texts are typed by the movie itself
    const View& v = book->view(); in_view.fit(v, kRows); std::vector<Line> now; for (int i = 0; i < (v.away ? 0 : in_view.places); i++) now.push_back(v.lines[(size_t)in_view.line(i)]); bool list = true; for (auto& l : v.lines) list &= alone(l);
    for (int i = 0; i < kRows; i++) {
        const Line* l = i < (int)now.size() ? &now[(size_t)i] : nullptr; const Line* o = !all && i < (int)drawn.size() ? &drawn[(size_t)i] : nullptr; if (!all && (l ? o && o->label == l->label && o->value == l->value && o->percent == l->percent && o->fixed == l->fixed && o->quiet == l->quiet && alone(*o) == alone(*l) : !o)) continue; bool act = l && alone(*l), bar = l && l->percent >= 0;
        if (all || !o != !l || (o && l && (alone(*o) != act || (o->percent >= 0) != bar))) { vis(c, N("row", i), l && !act); vis(c, N("act", i), act); vis(c, N("bar", i), bar); }
        string label = l ? l->label : "", value = l && !bar ? brief(l->value) : ""; if (all) { invoke(c, page, P("SetChildText"), { str(N("row", i)), wstr(act ? "" : label), num(0) }); invoke(c, page, P("SetChildText"), { str(N("row", i)), wstr(value), num(1) }); invoke(c, page, P("SetChildText"), { str(N("act", i)), wstr(act ? label : ""), num(0) }); if (act) move(c, i, list); }
        else { invoke(c, page, P("SetChildText"), { str(N("row", i)), wstr(act ? "" : label), num(0) }); invoke(c, page, P("SetChildText"), { str(N("row", i)), wstr(value), num(1) }); if (act) set_text(c, N("act", i) + ".Text", label); else { set_text(c, N("row", i) + ".Button0.Text", label); set_text(c, N("row", i) + ".Button1.Text", value); } if (act) move(c, i, list); }
        if (l && !act) invoke(c, page, P("tmxDim"), { str(N("row", i)), num(l->fixed ? 35 : l->quiet ? 62 : 100) });      // dark: it cannot be used now, the hint says why
        if (bar) { invoke(c, page, P("SetMCframeNum_1child"), { str(N("bar", i)), num(l->percent + 1) }); set_text(c, N("bar", i) + ".pct", brief(l->value, 5)); }
    }
    drawn = now; vis(c, "arrowUp", in_view.above()); vis(c, "arrowDown", in_view.below()); if (all) { vis(c, "shade", v.asks); vis(c, "Title", !v.away); vis(c, "legend", !v.away); }
    if (all || v.hint != drawn_hint) set_text(c, "Hint", drawn_hint = v.hint); if (all || v.title != drawn_title) run(c, AT(0x5DE4F8), { page, wide_text(drawn_title = v.title) }); if (all) log("menus: page %s, %zu lines", v.title.c_str(), v.lines.size());
    if (all) { bool turn = false; for (auto& l : v.lines) turn |= l.chooses; struct { const char* part; u32 id; bool on; } legend[] = { { "legend.lgd1", 3252, true }, { "legend.lgd2", 3258, turn }, { "legend.lgd3", 3200, true }, { "legend.lgd4", 3241, v.defaults }, { "legend.lgd5", 3220, true } }; drawn_apply = !v.apply; for (auto& l : legend) run(c, AT(0x5DE72C), { page, plain(l.part), !l.on ? wide_text("") : l.id == 3200 && (language() != ENGLISH || game_language() != ENGLISH) ? accept(c, words(c, l.id)) : words(c, l.id) });
        vis2(c, "legend", "btn_lr", turn); vis2(c, "legend", "btn_tri", v.defaults); }
    if (v.apply != drawn_apply) { drawn_apply = v.apply; set_text(c, "legend.lgd6", v.apply ? tr("APPLY") : ""); vis2(c, "legend", "triBtn", v.apply); }      // its own button: the third of the four beside each other, which means nothing on these pages and in the pause menu
}
void camera(Ppu& c, int n) { run(c, AT(0x3CFF90), { (u64)n, rd(AT(0xCC8930)), 0 }); run(c, AT(0x3D9478), { menus(), 9008, 1, 0 }); }
void to_page(Ppu& c, u32 from, u32 target, bool chosen) { run(c, chosen ? AT(0x5DC85C) : AT(0x5DCD54), { from }); sound(c, chosen ? SELECT : BACK); sound(c, WHOOSH); run(c, AT(0x5CC630), { rd(from + 12), target, 0 }); }
bool ready_page(Ppu& c, u32 from) {                                   // the page object, as the game makes its own (f_491510)
    if (!page) { page = library_memory.take(256, 16); } memset(g + page, 0, 256); run(c, AT(0x5DC6E4), { page, rd(from + 12), 0, 0 }); st32(g + page, page_table); strcpy(text(g, page + 93), kPage); st32(g + page + 56, 10); st32(g + page + 48, 9); run(c, AT(0x5DE4BC), { page }); run(c, AT(0x5DE40C), { page }); if (rd(page + 88)) return true; log("menus: the movie has no page %s", kPage); return false;
}
bool open(Ppu& c, u32 from, bool exit_game) {
    if (!ready_page(c, from)) return false; in_view.first = 0; back_to = from; if (exit_game) book->open_exit(false); else book->open(false); if (!exit_game) camera(c, 8); to_page(c, from, page, true); return true;
}
void after(Ppu& c, Did d) {                                           // what a press did, for eyes and ears
    switch (d) { case Did::MOVED: sound(c, MOVE); draw(c, false); break; case Did::CHANGED: sound(c, MOVE); draw(c, false); break; case Did::OPENED: in_view.first = 0; to_page(c, page, page, true); break; case Did::WENT_BACK: in_view.first = 0; to_page(c, page, page, false); break; case Did::LEFT: showing = false; if (back_to == rd(menus() + MENUS(15140))) camera(c, 4); else camera(c, 0); to_page(c, page, back_to, false); break; default: break; }
}
bool leaving(u32 p) { return ld8(g + p + 127) != 0; }
NATIVE(page_enter) {
    (void)m; Frame f(c); showing = true; entering = true; entered = seconds(); st8(g + page + 127, 0); for (int i = 0; i < kRows; i++) { invoke(c, page, P("SetChildNameAtIndex"), { str(N("row", i)), num(i) }); invoke(c, page, P("SetChildNameAtIndex"), { str(N("act", i)), num(kRows + i) }); }
    draw(c, true); if (lit >= 0 && lit != focus_name()) invoke(c, page, P("triggerRollout"), { str(lit < kRows ? N("row", lit) : N("act", lit - kRows)) }); lit = focus_name(); run(c, AT(0x5E5868), { page }); run(c, AT(0x5E2474), { page, plain("legend"), 2 }); invoke(c, page, P("onEnter_idx"), { num(focus_name()) }); return 0;
}
NATIVE(page_frame) {
    (void)m; Frame f(c); calibration_frame(book->view().away); run(c, AT(0x5DDBDC), { page }); if (!on_top(c, page) || leaving(page)) return 0; input::pointing();
    if (entering) { run(c, AT(0x5DDC8C), { page }); run(c, AT(0x5DDC8C), { page }); if (seconds() - entered > 1.0) { entering = false; const auto was = drawn; drawn.clear(); draw(c, false); } }       // the movie types one text a picture, and this page has more of them than the game's
    u32 pads = rd(page + 12) + 180, mask = (u32)method(c, page, 72); static const struct { u32 code; Press p; } keys[] = { { 13, Press::UP }, { 14, Press::DOWN }, { 11, Press::LEFT }, { 12, Press::RIGHT } };
    if (book->tick(seconds())) { if (!book->depth()) { after(c, Did::LEFT); return 0; } draw(c, false); }
    static Steps steps; for (auto& k : keys) if (steps(c, pads, k.code, mask)) { Did d = book->press(k.p); after(c, d); if (d == Did::OPENED || d == Did::WENT_BACK || d == Did::LEFT) return 0; }
    Look p = look(); if (p.moved) if (int i = line_at(p, kRowTop, kRowPitch, in_view.places, kRowLeft, kRowRight); i >= 0) after(c, book->point(in_view.line(i)));
    run(c, AT(0x5DDF18), { page, (u64)(lit = focus_name()) }); return 0;
}
NATIVE(page_ok) {
    (void)m; Frame f(c); if (leaving(page) || book->capturing()) return 0; Look p = look(); Press k = Press::OK; if (p.clicked) {
        if (Does s = sign_at(c, page, p); s != Does::NOTHING && s != Does::CHOOSE) { after(c, book->press(s == Does::BACK ? Press::BACK : s == Does::SQUARE ? Press::DEFAULTS : Press::APPLY)); return 0; } int i = line_at(p, kRowTop, kRowPitch, in_view.places, kRowLeft, kRowRight); if (i < 0) return 0; book->point(in_view.line(i)); if (book->view().lines[(size_t)book->view().focus].chooses) { if (p.x < kValueLeft - 60) { after(c, Did::MOVED); return 0; } k = p.x < kValueMiddle ? Press::LEFT : Press::RIGHT; } }
    after(c, book->press(k)); return 0;
}
NATIVE(page_back) { (void)m; Frame f(c); if (!leaving(page) && !book->capturing()) after(c, book->press(Press::BACK)); return 0; }
NATIVE(page_apply) { (void)m; Frame f(c); if (!leaving(page)) after(c, book->press(Press::APPLY)); return 0; }
NATIVE(page_defaults) { (void)m; Frame f(c); if (!leaving(page)) after(c, book->press(Press::DEFAULTS)); return 0; }
// ---- the game's OPTIONS and main menu
bool main_checked;
bool hover(Ppu& c, u32 p, u32 list, float top, float pitch, float left, float right, Look& at) { at = look(); if (on_top(c, p)) input::pointing(); int i = line_at(at, top, pitch, ld8(g + list + 32), left, right); if (at.moved && i >= 0 && on_top(c, p) && !leaving(p) && i != (s8)ld8(g + list + 48)) { run(c, AT(0x5F1DB8), { list, (u64)i }); sound(c, MOVE); } return i >= 0; }
NATIVE(options_enter) { { Frame f(c); u32 p = (u32)c.r[3], l = rd(p + 140); if (l && ld8(g + l + 32) == 5 && add_button(c, p, l, "OptionsMenu.PcBtn", upper(tr("PC SETTINGS")))) log("menus: PC SETTINGS is in OPTIONS"); } return original(c, m, 0); }
NATIVE(options_ok) { u32 p = (u32)c.r[3], l = rd(p + 140); { Frame f(c); Look at = look(); if (at.clicked) { int i = line_at(at, kOptionsTop, 40, ld8(g + l + 32), 880, 1280); if (i < 0) { Does s = sign_at(c, p, at); if (s == Does::BACK) pads_send(PAD_CIRCLE); if (s != Does::CHOOSE) return 0; } else if (i != (s8)ld8(g + l + 48)) run(c, AT(0x5F1DB8), { l, (u64)i }); } if ((s8)ld8(g + l + 48) == 5) { open(c, p, false); return 0; } } return original(c, m, 1); }
NATIVE(options_frame) { { Frame f(c); Look at; u32 p = (u32)c.r[3]; hover(c, p, rd(p + 140), kOptionsTop, 40, 880, 1280, at); } return original(c, m, 2); }
NATIVE(main_enter) { { Frame f(c); u32 p = (u32)c.r[3], l = rd(p + 136); if (l) know_list(l); if (l && ld8(g + l + 32) == 4 && add_button(c, p, l, "MainMenu.btn4", upper(tr("EXIT GAME")))) log("menus: EXIT GAME is in the main menu"); } return original(c, m, 3); }
NATIVE(main_ok) { u32 p = (u32)c.r[3], l = rd(p + 136); { Frame f(c); Look at = look(); if (at.clicked) { int i = line_at(at, kMainTop, 37.85f, ld8(g + l + 32), 60, 500); if (i < 0) { Does s = sign_at(c, p, at); if (s == Does::BACK) pads_send(PAD_CIRCLE); if (s != Does::CHOOSE) return 0; } else if (i != (s8)ld8(g + l + 48)) run(c, AT(0x5F1DB8), { l, (u64)i }); } if ((s8)ld8(g + l + 48) == 4) { open(c, p, true); return 0; } } return original(c, m, 4); }
NATIVE(main_frame) {
    { Frame f(c); Look at; u32 p = (u32)c.r[3]; hover(c, p, rd(p + 136), kMainTop, 37.85f, 60, 500, at); static double since; if (!main_checked && on_top(c, p)) { if (!since) since = seconds(); if (seconds() - since > 2.5) { main_checked = true; if (book->open_check() && ready_page(c, p)) { in_view.first = 0; back_to = p; to_page(c, p, page, true); return 0; } } } } return original(c, m, 5);
}
Hook all_hooks[] = { { 0xD07218, 12, 0x4915A0, options_enter }, { 0xD07218, 28, 0x4916F0, options_ok }, { 0xD07218, 0, 0x4916B0, options_frame }, { 0xD07118, 12, 0x48E9F0, main_enter }, { 0xD07118, 28, 0x48FAA4, main_ok }, { 0xD07118, 0, 0x48F6D8, main_frame },
    PAUSE_HOOKS, {} };
}
bool file(const string& guest, wstring& out) {
    if (!on) return false; size_t cut = guest.rfind('/'); if (cut == string::npos || guest.find("/ui/gfx/") == string::npos || guest.compare(cut + 1, 2, "ui") || guest.size() < 5 || guest.compare(guest.size() - 4, 4, ".gfx")) return false;
    static std::mutex lock; static std::map<wstring, wstring> made; std::lock_guard l(lock); if (auto i = made.find(out); i != made.end()) { if (i->second.empty()) return false; out = i->second; return true; } { wstring n = out; for (auto& x : n) if (x == L'\\') x = L'/'; if (n.find(L"/cache/menus/") != wstring::npos) return true; } wstring& to = made[out];
    double t = seconds(); HANDLE h = CreateFileW(out.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) { made.erase(out); return false; } LARGE_INTEGER n{}; GetFileSizeEx(h, &n); std::vector<u8> d((size_t)n.QuadPart); DWORD got = 0; bool ok = ReadFile(h, d.data(), (DWORD)d.size(), &got, nullptr) && got == d.size(); CloseHandle(h);
    string why = "it cannot be read"; std::vector<u8> x; if (ok) x = movie(d, &why); if (x.empty()) { if (why != "it has the page already") log("menus: %s stays as it is: %s", guest.c_str(), why.c_str()); return false; }       // has it already: the button pictures read this copy and made their own of it
    int k = MultiByteToWideChar(CP_UTF8, 0, paths.user.c_str(), -1, nullptr, 0); wstring dir((size_t)k, 0); MultiByteToWideChar(CP_UTF8, 0, paths.user.c_str(), -1, dir.data(), k); dir.pop_back(); CreateDirectoryW(dir.c_str(), nullptr); for (auto p : { L"/cache", L"/menus" }) CreateDirectoryW((dir += p).c_str(), nullptr);       // the player's own folder: made from the player's own copy, new at every start
    wstring name = dir + L"/" + wstring(guest.begin() + (ptrdiff_t)cut + 1, guest.end()); h = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) { log("menus: the changed movie cannot be written"); return false; } ok = WriteFile(h, x.data(), (DWORD)x.size(), &got, nullptr) && got == x.size(); CloseHandle(h); if (!ok) { DeleteFileW(name.c_str()); return false; }
    log("menus: %s with the new page, %zu bytes, %.0f ms", guest.c_str(), x.size(), (seconds() - t) * 1000); out = to = name; return true;
}
void start(bool window) {
    hooks = all_hooks; for (static bool once; auto& h : all_hooks) { if (once) break; if (!h.table) { once = true; break; } h.table = place_of(h.table); h.code = place_of(h.code); } const char* e = getenv("TMX_MENUS"); if (e && !strcmp(e, "0")) return; for (auto& h : all_hooks) if (h.table && rd(rd(h.table + h.entry)) != h.code) { log("menus: this is neither version 1.06 nor 1.00: the game keeps its own menus"); return; }
    pool = library_memory.take(POOL, 16); values = library_memory.take(256, 16); page_table = library_memory.take(256, 16); if (!pool || !values || !page_table) return; memcpy(g + page_table, g + AT(0xD07218), 116); static const struct { u32 entry; Native* f; } own[] = { { 0, page_frame }, { 12, page_enter }, { 28, page_ok }, { 32, page_back }, { 36, page_apply }, { 44, page_defaults } }; for (auto& o : own) st32(g + page_table + o.entry, native_descriptor(o.f));
    for (auto& h : all_hooks) if (h.table) st32(g + h.table + h.entry, native_descriptor(h.f)); start_mouse();
    Outside o; o.quit = [] { log("menus: EXIT GAME"); leave_game(0); }; o.restart = [] { log("menus: restart"); leave_game(1); }; if (pc::can_set_up()) o.setup_again = [] { log("menus: setup again"); leave_game(2); };
    if (pc::can_set_up() && installed()) { o.version = game_version().name; o.add_update = [] { log("menus: the update of the game"); pc::add_update(); }; }
    if (installed()) o.shaders_again = shaders_again; o.key_name = key_name; o.key_label = [](const string& name) { int k = input::key_code(name); string s = k ? input::key_name(k) : ""; return s.empty() ? name : s; };
    o.capture_pad = [](bool x) { for_pad = waits = x; if (!x) waited = seconds(); input::capture(x); }; static const auto pad_set = [] { auto p = input::pictures(); if (p == input::KEYBOARD) { p = input::PLAYSTATION; for (auto& d : input::devices()) if (d.kind != input::KEYS) { p = d.pictures; break; } } return p; };
    o.pad_label = [](const string& n, bool row) { int i = row ? pad_input_named(n) : -1; if (!row) { static const char* const own[16] = { "Pad select", "Pad left stick press", "Pad right stick press", "Pad start", "Pad d-pad up", "Pad d-pad right", "Pad d-pad down", "Pad d-pad left", "Pad L2", "Pad R2", "Pad L1", "Pad R1", "Pad top", "Pad right", "Pad bottom", "Pad left" }; for (int k = 0; k < 16; k++) if (n == own[k]) i = k; } return i >= 0 ? string(input::label(pad_set(), (input::Input)i)) : n; };
    o.teach = input::teach; o.teaching = teach_words;
    static u32 held; o.capture = [](bool x) { for_pad = false; held = ~0u; waits = x; if (!x) waited = seconds(); input::capture(x); };
    o.captured = [] {                                                 // circle and Start of any controller take the question back: somebody without a keyboard would sit in front of it for ever. The other buttons of a controller are no answer
        const auto cancels = [](int k) { for (auto t : { input::CIRCLE, input::START }) for (int c : input::keys_of((input::Target)t, true)) if (c == k) return true; return false; }; int k = input::captured(); if (for_pad) { if (k && k < input::PAD_CODE && k != VK_ESCAPE) { input::capture(true); return 0; } return k; } if (k >= input::PAD_CODE && !cancels(k)) { input::capture(true); return 0; }
        u32 now = pads_held() & (1u << PAD_CIRCLE | 1u << PAD_START), fresh = held == ~0u ? 0 : now & ~held; held = now; if (k < input::PAD_CODE && (k || !fresh)) return k; pads_let_go(); return CANCELLED; };      // and the press that did it does nothing else (pads_held: TMX_PRESS, which the layer does not see)
    o.pad_cancels = [] { for (auto& d : input::devices()) if (d.kind != input::KEYS) { auto p = input::pictures(); if (p == input::KEYBOARD) p = d.pictures; return filled(tr("%1 or %2"), tr(input::label(p, input::CIRCLE)), input::label(p, input::START)); } return string(); };
    o.now = [](const string& key) { if (key != "resolution" && key != "supersampling") return string(); u32 w, h, p; gpu::size_now(w, h, p); if (key == "resolution") gpu::size_whole(w, h); if (!w) return string(); const string size = std::to_string(w) + " x " + std::to_string(h); return p < (u32)lround(atof(pc::value("supersampling").c_str()) * 100) && p ? filled(tr("This graphics card can do %1 at most: %2."), std::to_string(p) + "%", size) : p > (u32)lround(atof(pc::value("supersampling").c_str()) * 100) && p <= 100 && key != "resolution" ? filled(tr("Not below %1 x %2 while the processor makes the effects."), std::to_string(w), std::to_string(h)) : filled(tr(p < 100 && key != "resolution" ? "The 3D scene is now drawn at %1 x %2." : "Now drawn at %1 x %2."), std::to_string(w), std::to_string(h)); };
    o.check_file = paths.user + "/cache/picture_before.txt"; CreateDirectoryA(paths.user.c_str(), nullptr); CreateDirectoryA((paths.user + "/cache").c_str(), nullptr);
    extras_into(o, ui::widen(paths.user), installed()); upscale_into(o); trophies_into(o);
#if __has_include("photo.h")
    cards_wait = photo::open;                                         // no message over the photo mode
#endif
    calibration_into(o); if (auto was = o.now) o.now = [was](const string& key) { if (key != "sound_device") return was(key); const string n = sound_device_row(); return n.empty() ? tr("No sound output plays now.") : filled(tr("Now: %1."), n); };
    photo::into(o); photo::covers = calibration_covered; static Book b(std::move(o)); book = &b; on = true; input::host.menu = listening; log("menus: language %s", language() == FRENCH ? "French" : language() == SPANISH ? "Spanish" : "English"); if (window) { theirs = gpu::window_hooks; gpu::window_hooks.message = message; } if (const char* h = getenv("TMX_MENU_HANDS")) hands(h);
}
}
