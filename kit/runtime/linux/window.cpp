// Windows, messages, keys and mouse on X11 (gamescope gives every game an X server; so does WSL). libxcb is loaded at run time. One connection for the process; the thread that makes a window reads its events, as on Windows.
// What the port's window procedure gets is what Windows would send, in the same order: that is why nothing in it had to change
#include "host.h"
#include "../src/game_file.h"
#include <algorithm>
#include <climits>
#include <deque>
#include <dlfcn.h>
#include <map>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sys/eventfd.h>
#include <vector>
#include <sys/uio.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include "window.h"
using namespace tmx::host;
#define TMX_XCB(X) X(xcb_connect) X(xcb_disconnect) X(xcb_connection_has_error) X(xcb_get_setup) X(xcb_setup_roots_iterator) X(xcb_screen_next) X(xcb_generate_id) X(xcb_flush) X(xcb_get_file_descriptor) X(xcb_poll_for_event) X(xcb_create_window) X(xcb_destroy_window) X(xcb_map_window) X(xcb_unmap_window) X(xcb_configure_window) X(xcb_change_window_attributes) X(xcb_change_property) X(xcb_intern_atom) X(xcb_intern_atom_reply) \
    X(xcb_send_event) X(xcb_query_pointer) X(xcb_query_pointer_reply) X(xcb_translate_coordinates) X(xcb_translate_coordinates_reply) X(xcb_warp_pointer) X(xcb_set_input_focus) X(xcb_grab_pointer) X(xcb_ungrab_pointer) X(xcb_grab_pointer_reply) X(xcb_create_pixmap) X(xcb_free_pixmap) X(xcb_create_cursor) X(xcb_open_font) X(xcb_create_glyph_cursor) X(xcb_close_font) X(xcb_get_keyboard_mapping) X(xcb_get_keyboard_mapping_reply) X(xcb_get_keyboard_mapping_keysyms) X(xcb_get_geometry) X(xcb_get_geometry_reply) \
    X(xcb_query_extension) X(xcb_query_extension_reply) X(xcb_send_request) X(xcb_wait_for_reply)
#define X(n) static decltype(&::n) p_##n;
TMX_XCB(X)
#undef X
struct HWND__w; namespace {
struct Window { WNDPROC f = nullptr; DWORD thread = 0; xcb_window_t id = 0; RECT at{}; LONG style = 0; bool visible = false, dirty = false, quiet = false; std::map<std::wstring, HANDLE> props; HCURSOR cursor = nullptr; int pointer = -1; };
struct Timer_ { HWND w; UINT_PTR id; long long every, next; };
struct Queue { std::mutex lock; std::deque<MSG> messages; std::deque<std::pair<MSG, std::pair<LRESULT*, HANDLE>>> sent; int bell = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC); std::vector<Timer_> timers; bool quit = false; int code = 0; };
std::recursive_mutex all; std::map<DWORD, std::shared_ptr<Queue>> queues; std::map<std::wstring, WNDCLASSW> classes; std::vector<Window*> windows; std::vector<std::unique_ptr<Window>> kept;
xcb_connection_t* x; xcb_screen_t* screen; bool tried; xcb_atom_t a_protocols, a_delete, a_state, a_full, a_name, a_utf8, a_icon, a_motif, a_ping; xcb_cursor_t arrow, nothing; int screen_rate; DWORD events_thread;
std::atomic<short> down[256]; std::atomic<HWND> front, hold; std::atomic<int> px, py; bool confined;
std::vector<xcb_keysym_t> symbols; int symbols_first, symbols_per; std::mutex raw_lock; std::deque<RAWINPUT> raws; std::atomic<bool> raw_wanted;
int xi_code; bool xi_moves;                                          // the mouse's own way (XInput 2): the number of the extension, 0: not there; its moves come and count, not the pointer's places
Window* win(HWND h) { return (Window*)h; } bool alive(HWND h) { std::lock_guard l(all); return std::find(windows.begin(), windows.end(), win(h)) != windows.end(); }
std::shared_ptr<Queue> queue(DWORD t) { std::lock_guard l(all); auto& q = queues[t]; if (!q) q = std::make_shared<Queue>(); return q; }
void ring(Queue& q) { uint64_t one = 1; (void)!write(q.bell, &one, 8); }
// ---- keys: the kernel's number (X's minus 8) is, up to 88, the place on the keyboard that Windows calls the scan code
struct Key { BYTE vk, scan; bool e0; };
Key key_of(int k) {
    static const BYTE low[89] = { 0, VK_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', VK_OEM_MINUS, VK_OEM_PLUS, VK_BACK, VK_TAB, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', VK_OEM_4, VK_OEM_6, VK_RETURN, VK_LCONTROL, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', VK_OEM_1, VK_OEM_7, VK_OEM_3, VK_LSHIFT, VK_OEM_5, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2, VK_RSHIFT, VK_MULTIPLY, VK_LMENU, VK_SPACE, VK_CAPITAL,
        VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_NUMLOCK, VK_SCROLL, VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9, VK_SUBTRACT, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_ADD, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD0, VK_DECIMAL, 0, 0, VK_OEM_102, VK_F11, VK_F12 };
    if (k > 0 && k < 89) return { low[k], (BYTE)k, false };
    static const struct { int k; BYTE vk, scan; } more[] = { { 96, VK_RETURN, 0x1C }, { 97, VK_RCONTROL, 0x1D }, { 98, VK_DIVIDE, 0x35 }, { 99, VK_SNAPSHOT, 0x37 }, { 100, VK_RMENU, 0x38 }, { 102, VK_HOME, 0x47 }, { 103, VK_UP, 0x48 }, { 104, VK_PRIOR, 0x49 }, { 105, VK_LEFT, 0x4B }, { 106, VK_RIGHT, 0x4D }, { 107, VK_END, 0x4F }, { 108, VK_DOWN, 0x50 }, { 109, VK_NEXT, 0x51 }, { 110, VK_INSERT, 0x52 }, { 111, VK_DELETE, 0x53 }, { 119, VK_PAUSE, 0x45 }, { 125, VK_LWIN, 0x5B }, { 126, VK_RWIN, 0x5C }, { 127, VK_APPS, 0x5D } };
    for (auto& m : more) if (m.k == k) return { m.vk, m.scan, true }; return {};
}
wchar_t letter(int keycode, bool shift, bool caps) {                  // what the keyboard's own layout writes
    if (keycode < symbols_first || symbols.empty()) return 0; size_t i = (size_t)(keycode - symbols_first) * (size_t)symbols_per; if (i + 1 >= symbols.size()) return 0; xcb_keysym_t a = symbols[i], b = symbols[i + 1] ? symbols[i + 1] : a, s = shift ? b : a; if (caps && a >= 'a' && a <= 'z') s = shift ? a : a - 32;
    if (s >= 0x20 && s <= 0xFF && s != 0x7F) return (wchar_t)s; if (s >= 0x01000100 && s <= 0x0110FFFF) return (wchar_t)(s & 0xFFFFFF); switch (s) { case 0xFF0D: case 0xFF8D: return 13; case 0xFF08: return 8; case 0xFF09: return 9; case 0xFF1B: return 27; case 0x13BC: return 0x152; case 0x13BD: return 0x153; case 0x20AC: return 0x20AC; } return 0;
}
void set_key(int vk, bool on) { auto put = [&](int k) { short was = down[k]; down[k] = on ? (short)0x8001 : (short)(was & 1); }; put(vk); int both = vk == VK_LSHIFT || vk == VK_RSHIFT ? VK_SHIFT : vk == VK_LCONTROL || vk == VK_RCONTROL ? VK_CONTROL : vk == VK_LMENU || vk == VK_RMENU ? VK_MENU : 0; if (both) { int l = both == VK_SHIFT ? VK_LSHIFT : both == VK_CONTROL ? VK_LCONTROL : VK_LMENU; short v = (short)((down[l] | down[l + 1]) & 0x8000); down[both] = v ? (short)0x8001 : 0; } }
int modifiers() { int m = 0; auto on = [](int k) { return down[k] & 0x8000; }; if (on(VK_LBUTTON)) m |= MK_LBUTTON; if (on(VK_RBUTTON)) m |= MK_RBUTTON; if (on(VK_SHIFT)) m |= MK_SHIFT; if (on(VK_CONTROL)) m |= MK_CONTROL; if (on(VK_MBUTTON)) m |= MK_MBUTTON; if (on(VK_XBUTTON1)) m |= MK_XBUTTON1; if (on(VK_XBUTTON2)) m |= MK_XBUTTON2; return m; }
void raw_key(const Key& k, bool up) { if (!raw_wanted) return; RAWINPUT r{}; r.header = { RIM_TYPEKEYBOARD, sizeof r, nullptr, 0 }; int v = k.vk == VK_LSHIFT || k.vk == VK_RSHIFT ? VK_SHIFT : k.vk == VK_LCONTROL || k.vk == VK_RCONTROL ? VK_CONTROL : k.vk == VK_LMENU || k.vk == VK_RMENU ? VK_MENU : k.vk; r.data.keyboard = { k.scan, (USHORT)((up ? RI_KEY_BREAK : 0) | (k.e0 ? RI_KEY_E0 : 0)), 0, (USHORT)v, up ? WM_KEYUP : WM_KEYDOWN, 0 }; std::lock_guard l(raw_lock); if (raws.size() < 1024) raws.push_back(r); }
void raw_mouse(int dx, int dy, int buttons, int wheel) { if (!raw_wanted || (!dx && !dy && !buttons)) return; RAWINPUT r{}; r.header = { RIM_TYPEMOUSE, sizeof r, nullptr, 0 }; r.data.mouse.lLastX = dx; r.data.mouse.lLastY = dy; r.data.mouse.usButtonFlags = (USHORT)buttons; r.data.mouse.usButtonData = (USHORT)(short)wheel; std::lock_guard l(raw_lock); if (!buttons && !raws.empty() && raws.back().header.dwType == RIM_TYPEMOUSE && !raws.back().data.mouse.usButtonFlags) { raws.back().data.mouse.lLastX += dx; raws.back().data.mouse.lLastY += dy; } else if (raws.size() < 1024) raws.push_back(r); }
// The way of the mouse itself. The pointer stops at the edge of the screen and its places with it: until 27 December 2026 the view could turn only as far as the screen is wide (a player on a desktop Linux; the Deck was played with a controller).
// XInput 2 tells every move of the device ("raw motion"), also at the edge, and XWayland does so too. The requests are written by hand: only libxcb itself is loaded, its part for XInput is not on every Linux.
struct Fraction { int32_t whole; uint32_t part; double value() const { return whole + part / 4294967296.0; } };
void* xi_ask(uint8_t what, void* body, size_t size, bool answer) {
    static xcb_extension_t xi{ "XInputExtension", 0 }; xcb_protocol_request_t q{ 2, &xi, what, (uint8_t)!answer }; uint8_t head[4]{}; iovec v[6]{}; v[2] = { head, 4 }; v[3] = { body, size }; const unsigned n = p_xcb_send_request(x, answer ? XCB_REQUEST_CHECKED : 0, v + 2, &q); xcb_generic_error_t* e = nullptr; if (!answer) return nullptr; void* a = p_xcb_wait_for_reply(x, n, &e); free(e); return a;
}
void xi_start() {
    const char* off = getenv("TMX_NO_XI"); if (off && *off == '1') return; auto* r = p_xcb_query_extension_reply(x, p_xcb_query_extension(x, 15, "XInputExtension"), nullptr); const int code = r && r->present ? r->major_opcode : 0; free(r); if (!code) return;
    uint16_t version[2] = { 2, 2 }; auto* a = (uint8_t*)xi_ask(47, version, 4, true); const bool two = a && *(uint16_t*)(a + 8) == 2 && *(uint16_t*)(a + 10) >= 1; free(a); if (!two) return;      // 2.1: raw motion also while the pointer is held for a window
    struct { uint32_t window; uint16_t many, pad, device, words; uint32_t mask; } want{ screen->root, 1, 0, 1, 1, 1u << 17 }; xi_ask(46, &want, sizeof want, false); xi_code = code;
}
bool xi_places(uint16_t device) {                                      // does it tell places, not ways (a tablet, a finger, a virtual PC)? Asked once for each
    static std::map<uint16_t, bool> known; if (auto i = known.find(device); i != known.end()) return i->second; uint16_t q[2] = { device, 0 }; bool places = false; auto* a = (uint8_t*)xi_ask(48, q, 4, true); if (!a) return known[device] = true;
    const uint8_t *p = a + 32, *end = p + *(uint32_t*)(a + 4) * 4ull; for (int n = *(uint16_t*)(a + 8); n > 0 && p + 12 <= end; n--) { const int classes = *(uint16_t*)(p + 6), name = *(uint16_t*)(p + 8); p += 12 + ((name + 3) & ~3); for (int k = 0; k < classes && p + 8 <= end; k++) { const int type = *(uint16_t*)p, words = *(uint16_t*)(p + 2); if (type == 2 && words >= 11 && *(uint16_t*)(p + 6) < 2) places |= p[40] == 1; if (!words) { p = end; break; } p += words * 4; } } free(a); return known[device] = places;
}
void xi_move(const xcb_generic_event_t* e) {                           // 0 type, 8 what, 20 which device it was, 22 words of the mask; from 36 on (libxcb puts a word of its own at 32): mask, the values, the values as the device gave them
    const uint8_t* p = (const uint8_t*)e; if (*(const uint16_t*)(p + 8) != 17) return; const uint16_t device = *(const uint16_t*)(p + 20), words = *(const uint16_t*)(p + 22); const uint32_t* mask = (const uint32_t*)(p + 36); if (!words || !(mask[0] & 3)) return; if (xi_places(device)) { xi_moves = false; return; } xi_moves = true; if (!front) return;
    int all_values = 0; for (int i = 0; i < words; i++) all_values += __builtin_popcount(mask[i]); const Fraction* own = (const Fraction*)(mask + words) + all_values; static double rest[2]; int way[2] = {}; for (int i = 0, k = 0; i < 2; i++) if (mask[0] >> i & 1) { rest[i] += own[k++].value(); way[i] = (int)rest[i]; rest[i] -= way[i]; } if (static int tell = getenv("TMX_XI_TELL") ? atoi(getenv("TMX_XI_TELL")) : 0; tell-- > 0) { const Fraction* v = (const Fraction*)(mask + words); fprintf(stderr, "XI device %u from %u, mask %X, %d values: %g %g, own %g %g\n", *(const uint16_t*)(p + 10), device, mask[0], all_values, v[0].value(), all_values > 1 ? v[1].value() : 0, own[0].value(), all_values > 1 ? own[1].value() : 0); } raw_mouse(way[0], way[1], 0, 0);
}
bool open_display() {
    std::lock_guard l(all); if (tried) return x != nullptr; tried = true; void* m = dlopen("libxcb.so.1", RTLD_NOW | RTLD_LOCAL); if (!m) return false; bool ok = true;
#define X(n) ok &= (p_##n = (decltype(p_##n))dlsym(m, #n)) != nullptr;
    TMX_XCB(X)
#undef X
    if (!ok) return false; int n = 0; auto* c = p_xcb_connect(nullptr, &n); if (p_xcb_connection_has_error(c)) { p_xcb_disconnect(c); return false; } auto i = p_xcb_setup_roots_iterator(p_xcb_get_setup(c)); for (; i.rem && n; n--) p_xcb_screen_next(&i); if (!i.data) { p_xcb_disconnect(c); return false; } x = c; screen = i.data;
    struct { const char* n; xcb_atom_t* to; } atoms[] = { { "WM_PROTOCOLS", &a_protocols }, { "WM_DELETE_WINDOW", &a_delete }, { "_NET_WM_STATE", &a_state }, { "_NET_WM_STATE_FULLSCREEN", &a_full }, { "_NET_WM_NAME", &a_name }, { "UTF8_STRING", &a_utf8 }, { "_NET_WM_ICON", &a_icon }, { "_MOTIF_WM_HINTS", &a_motif }, { "_NET_WM_PING", &a_ping } }; std::vector<xcb_intern_atom_cookie_t> asked; for (auto& a : atoms) asked.push_back(p_xcb_intern_atom(x, 0, (uint16_t)strlen(a.n), a.n)); size_t k = 0; for (auto& a : atoms) { auto* r = p_xcb_intern_atom_reply(x, asked[k++], nullptr); *a.to = r ? r->atom : 0; free(r); }
    xcb_pixmap_t p = p_xcb_generate_id(x); p_xcb_create_pixmap(x, 1, p, screen->root, 1, 1); nothing = p_xcb_generate_id(x); p_xcb_create_cursor(x, nothing, p, p, 0, 0, 0, 0, 0, 0, 0, 0); p_xcb_free_pixmap(x, p);
    xcb_font_t f = p_xcb_generate_id(x); p_xcb_open_font(x, f, 6, "cursor"); arrow = p_xcb_generate_id(x); p_xcb_create_glyph_cursor(x, arrow, f, f, 68, 69, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF); p_xcb_close_font(x, f);
    auto* s = p_xcb_get_setup(x); symbols_first = s->min_keycode; if (auto* r = p_xcb_get_keyboard_mapping_reply(x, p_xcb_get_keyboard_mapping(x, s->min_keycode, (uint8_t)(s->max_keycode - s->min_keycode + 1)), nullptr)) { symbols_per = r->keysyms_per_keycode; auto* v = p_xcb_get_keyboard_mapping_keysyms(r); symbols.assign(v, v + r->length); free(r); }
    if (void* d = dlopen("libxcb-randr.so.0", RTLD_NOW | RTLD_LOCAL)) { struct Info { uint8_t type, rotations; uint16_t sequence; uint32_t length, root, stamp, config_stamp; uint16_t sizes, size, rotation, rate; }; struct Cookie { unsigned n; }; auto ask = (Cookie(*)(xcb_connection_t*, xcb_window_t))dlsym(d, "xcb_randr_get_screen_info"); auto reply = (Info*(*)(xcb_connection_t*, Cookie, xcb_generic_error_t**))dlsym(d, "xcb_randr_get_screen_info_reply"); if (ask && reply) if (auto* r = reply(x, ask(x, screen->root), nullptr)) { screen_rate = r->rate; free(r); } }
    xi_start(); p_xcb_flush(x); return true;
}
void screen_size(int& w, int& h) { w = 1280; h = 720; if (!open_display()) return; w = screen->width_in_pixels; h = screen->height_in_pixels; if (auto* r = p_xcb_get_geometry_reply(x, p_xcb_get_geometry(x, screen->root), nullptr)) { w = r->width; h = r->height; free(r); } }
HWND of_id(xcb_window_t id) { std::lock_guard l(all); for (auto* w : windows) if (w->id == id) return (HWND)w; return nullptr; }
void put(HWND h, UINT m, WPARAM a, LPARAM b) { Window* w = win(h); auto q = queue(w->thread); { std::lock_guard l(q->lock); if (m == WM_MOUSEMOVE && !q->messages.empty() && q->messages.back().message == m && q->messages.back().hwnd == h) { q->messages.back().wParam = a; q->messages.back().lParam = b; return; } q->messages.push_back({ h, m, a, b, GetTickCount(), { px, py } }); } ring(*q); }
void activate(HWND h, bool on) { if (on == (front == h)) return; front = on ? h : nullptr; if (!on) for (int k = 1; k < 256; k++) down[k] = 0; put(h, WM_ACTIVATE, on ? 1 : 0, 0); put(h, on ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0); }
void moved(HWND h, int rx, int ry, int ex, int ey) {
    static bool known, sent, fresh, places; static int cx, cy, wx, wy; if (fresh && std::max(std::abs(rx - cx), std::abs(ry - cy)) > 100 + std::abs(rx - wx) * 4 + std::abs(ry - wy) * 4) { places = true; px = wx; py = wy; } fresh = false; const bool back = sent && std::abs(rx - cx) < 4 && std::abs(ry - cy) < 4; if (back) { sent = false; fresh = true; } if (known && !xi_moves && !back) raw_mouse(rx - px, ry - py, 0, 0); known = true; px = rx; py = ry;
    if (confined && !xi_moves && !sent && !places) if (Window* w = win(h); rx <= w->at.left + 1 || ry <= w->at.top + 1 || rx >= w->at.right - 2 || ry >= w->at.bottom - 2) { cx = (w->at.left + w->at.right) / 2; cy = (w->at.top + w->at.bottom) / 2; sent = true; wx = rx; wy = ry; p_xcb_warp_pointer(x, XCB_NONE, screen->root, 0, 0, 0, 0, (int16_t)cx, (int16_t)cy); p_xcb_flush(x); }      // no ways of the mouse, only places: at the edge the pointer goes back to the middle, and that is no move. If the very next place is where it was before, the device tells places (a virtual PC, a tablet): it is never sent back again
    put(h, WM_SETCURSOR, (WPARAM)h, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)); put(h, WM_MOUSEMOVE, (WPARAM)modifiers(), MAKELPARAM(ex, ey));
}
void events() {                                                       // on the thread of the window: everything X has sent
    static xcb_generic_event_t* ahead; auto next = [] { auto* e = ahead ? ahead : p_xcb_poll_for_event(x); ahead = nullptr; return e; };
    while (auto* e = next()) {
        switch (e->response_type & 0x7F) {
        case XCB_KEY_PRESS: case XCB_KEY_RELEASE: {
            auto* k = (xcb_key_press_event_t*)e; HWND h = of_id(k->event); bool up = (e->response_type & 0x7F) == XCB_KEY_RELEASE; if (!h) break; if (up) { ahead = p_xcb_poll_for_event(x); auto* n = (xcb_key_press_event_t*)ahead; if (n && (n->response_type & 0x7F) == XCB_KEY_PRESS && n->detail == k->detail && n->time == k->time) break; }   // held down: X sends "up, down", Windows only "down"
            Key v = key_of(k->detail - 8); if (!v.vk) break; bool was = down[v.vk] & 0x8000; set_key(v.vk, !up); if (up || !was) raw_key(v, up); int plain = v.vk == VK_LSHIFT || v.vk == VK_RSHIFT ? VK_SHIFT : v.vk == VK_LCONTROL || v.vk == VK_RCONTROL ? VK_CONTROL : v.vk == VK_LMENU || v.vk == VK_RMENU ? VK_MENU : v.vk; bool alt = down[VK_MENU] & 0x8000 || plain == VK_MENU, control = down[VK_CONTROL] & 0x8000, system = alt && !control;
            LPARAM b = 1 | (LPARAM)v.scan << 16 | (v.e0 ? 1 << 24 : 0) | (alt ? 1 << 29 : 0) | (was ? 1ll << 30 : 0) | (up ? 1ll << 31 : 0); put(h, up ? (system ? WM_SYSKEYUP : WM_KEYUP) : system ? WM_SYSKEYDOWN : WM_KEYDOWN, (WPARAM)plain, b); break; }
        case XCB_BUTTON_PRESS: case XCB_BUTTON_RELEASE: {
            auto* k = (xcb_button_press_event_t*)e; HWND h = of_id(k->event); bool up = (e->response_type & 0x7F) == XCB_BUTTON_RELEASE; if (!h) break; if (k->root_x != px || k->root_y != py) moved(h, k->root_x, k->root_y, k->event_x, k->event_y);      /* a finger on the screen: it was not there before */ int b = k->detail; LPARAM at = MAKELPARAM(k->event_x, k->event_y); if (b == 4 || b == 5) { if (!up) { int n = b == 4 ? WHEEL_DELTA : -WHEEL_DELTA; raw_mouse(0, 0, RI_MOUSE_WHEEL, n); put(h, WM_MOUSEWHEEL, (WPARAM)(DWORD)MAKELONG(modifiers(), n), MAKELPARAM(k->root_x, k->root_y)); } break; }
            static const struct { int b, vk; UINT down, up; int raw, more; } t[] = { { 1, VK_LBUTTON, WM_LBUTTONDOWN, WM_LBUTTONUP, 1, 0 }, { 3, VK_RBUTTON, WM_RBUTTONDOWN, WM_RBUTTONUP, 4, 0 }, { 2, VK_MBUTTON, WM_MBUTTONDOWN, WM_MBUTTONUP, 0x10, 0 }, { 8, VK_XBUTTON1, WM_XBUTTONDOWN, WM_XBUTTONUP, 0x40, XBUTTON1 }, { 9, VK_XBUTTON2, WM_XBUTTONDOWN, WM_XBUTTONUP, 0x100, XBUTTON2 } };
            for (auto& i : t) if (i.b == b) { if (!up && front != h) put(h, WM_MOUSEACTIVATE, 0, MAKELPARAM(HTCLIENT, i.down)); set_key(i.vk, !up); raw_mouse(0, 0, up ? i.raw * 2 : i.raw, 0); put(h, up ? i.up : i.down, (WPARAM)(DWORD)MAKELONG(modifiers(), i.more), at); } break; }
        case XCB_MOTION_NOTIFY: { auto* k = (xcb_motion_notify_event_t*)e; HWND h = of_id(k->event); if (h) moved(h, k->root_x, k->root_y, k->event_x, k->event_y); break; }
        case XCB_FOCUS_IN: case XCB_FOCUS_OUT: { auto* k = (xcb_focus_in_event_t*)e; HWND h = of_id(k->event); if (h && k->mode != XCB_NOTIFY_MODE_GRAB && k->mode != XCB_NOTIFY_MODE_UNGRAB && k->detail != XCB_NOTIFY_DETAIL_POINTER) activate(h, (e->response_type & 0x7F) == XCB_FOCUS_IN); break; }
        case XCB_CONFIGURE_NOTIFY: { auto* k = (xcb_configure_notify_event_t*)e; HWND h = of_id(k->window); if (!h) break; Window* w = win(h); int left = k->x, top = k->y; if (!(e->response_type & 0x80)) if (auto* r = p_xcb_translate_coordinates_reply(x, p_xcb_translate_coordinates(x, k->window, screen->root, 0, 0), nullptr)) { left = r->dst_x; top = r->dst_y; free(r); }
            RECT was; { std::lock_guard l(all); was = w->at; w->at = { left, top, left + k->width, top + k->height }; } if (was.right - was.left != k->width || was.bottom - was.top != k->height) put(h, WM_SIZE, SIZE_RESTORED, MAKELPARAM(k->width, k->height)); break; }
        case XCB_EXPOSE: { HWND h = of_id(((xcb_expose_event_t*)e)->window); if (h) win(h)->dirty = true; break; }
        case XCB_MAPPING_NOTIFY: break;
        case 35: if (xi_code && ((const uint8_t*)e)[1] == xi_code) xi_move(e); break;
        case XCB_CLIENT_MESSAGE: { auto* k = (xcb_client_message_event_t*)e; HWND h = of_id(k->window); if (!h || k->type != a_protocols) break; if (k->data.data32[0] == a_delete) put(h, WM_CLOSE, 0, 0); else if (k->data.data32[0] == a_ping) { auto r = *k; r.window = screen->root; p_xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char*)&r); p_xcb_flush(x); } break; }
        }
        free(e);
    }
}
void property(Window* w, xcb_atom_t name, xcb_atom_t type, uint8_t bits, uint32_t n, const void* d) { p_xcb_change_property(x, XCB_PROP_MODE_REPLACE, w->id, name, type, bits, n, d); }
void over_all(Window* w, bool on) {                                   // the whole screen: said beforehand by a property, afterwards by a message to the window manager
    if (!w->visible) { property(w, a_state, XCB_ATOM_ATOM, 32, on ? 1 : 0, &a_full); return; } xcb_client_message_event_t m{}; m.response_type = XCB_CLIENT_MESSAGE; m.format = 32; m.window = w->id; m.type = a_state; m.data.data32[0] = on; m.data.data32[1] = a_full; m.data.data32[3] = 1; p_xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char*)&m);
}
bool take(LPMSG m, UINT from, UINT to, bool remove) {                 // the next message of this thread, in Windows' order: sent, posted, "end", painting, timers
    DWORD me = GetCurrentThreadId(); auto q = queue(me); if (x && events_thread == me) events();
    for (;;) { std::pair<MSG, std::pair<LRESULT*, HANDLE>> s; { std::lock_guard l(q->lock); if (q->sent.empty()) break; s = q->sent.front(); q->sent.pop_front(); } *s.second.first = win(s.first.hwnd)->f(s.first.hwnd, s.first.message, s.first.wParam, s.first.lParam); SetEvent(s.second.second); }
    { std::lock_guard l(q->lock); for (auto i = q->messages.begin(); i != q->messages.end(); ++i) if ((!from && !to) || (i->message >= from && i->message <= to)) { *m = *i; if (remove) q->messages.erase(i); return true; } if (q->quit) { *m = { nullptr, WM_QUIT, (WPARAM)q->code, 0, GetTickCount(), {} }; if (remove) q->quit = false; return true; } }
    { std::lock_guard l(all); for (auto* w : windows) if (w->thread == me && w->dirty && w->visible) { *m = { (HWND)w, WM_PAINT, 0, 0, GetTickCount(), {} }; return true; } }
    std::lock_guard l(q->lock); long long now = clock_now(); for (auto& t : q->timers) if (now >= t.next) { t.next = now + t.every; *m = { t.w, WM_TIMER, t.id, 0, GetTickCount(), {} }; return true; } return false;
}
}
xcb_connection_t* tmx_window_connection() { return open_display() ? x : nullptr; }
xcb_window_t tmx_window_id(HWND h) { return win(h)->id; }

ATOM RegisterClassW(const WNDCLASSW* c) { std::lock_guard l(all); classes[c->lpszClassName] = *c; return 1; }
BOOL UnregisterClassW(LPCWSTR n, HINSTANCE) { std::lock_guard l(all); return classes.erase(n) != 0; }
HWND CreateWindowExW(DWORD, LPCWSTR cls, LPCWSTR title, DWORD style, int left, int top, int w, int h, HWND parent, HMENU, HINSTANCE, LPVOID) {
    auto owner = std::make_unique<Window>(); Window* n = owner.get(); { std::lock_guard l(all); auto i = classes.find(cls); if (i == classes.end()) { fail(1407); return nullptr; } n->f = i->second.lpfnWndProc; } n->thread = GetCurrentThreadId(); n->style = (LONG)(style & ~WS_VISIBLE); queue(n->thread);
    if (parent != HWND_MESSAGE) {
        if (!open_display()) { fail(1459); return nullptr; } if (left == CW_USEDEFAULT) left = top = 0; if (w == CW_USEDEFAULT) { w = 1280; h = 720; } n->id = p_xcb_generate_id(x); events_thread = n->thread; n->at = { left, top, left + std::max(w, 1), top + std::max(h, 1) };
        uint32_t v[2] = { screen->black_pixel, XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE | XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_EXPOSURE };
        p_xcb_create_window(x, XCB_COPY_FROM_PARENT, n->id, screen->root, (int16_t)left, (int16_t)top, (uint16_t)std::max(w, 1), (uint16_t)std::max(h, 1), 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, v); property(n, a_protocols, XCB_ATOM_ATOM, 32, 1, &a_delete); static const std::string kClass = [] { std::string l; for (char c : tmx::game_file().program) l += c == ' ' ? '-' : c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; return l + '\0' + tmx::game_file().program + '\0'; }(); property(n, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, (int)kClass.size(), kClass.data()); p_xcb_flush(x);
    }
    { std::lock_guard l(all); windows.push_back(n); kept.push_back(std::move(owner)); } HWND r = (HWND)n; if (title && n->id) SetWindowTextW(r, title); n->f(r, WM_CREATE, 0, 0); return r;   // the object stays: somebody may still hold its number
}
BOOL SetWindowTextW(HWND h, LPCWSTR t) { Window* w = win(h); if (!w || !w->id) return FALSE; std::string s = utf8(t); property(w, a_name, a_utf8, 8, (uint32_t)s.size(), s.data()); property(w, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, (uint32_t)s.size(), s.data()); p_xcb_flush(x); return TRUE; }
BOOL DestroyWindow(HWND h) { if (!alive(h)) return FALSE; Window* w = win(h); w->f(h, WM_DESTROY, 0, 0); { std::lock_guard l(all); std::erase(windows, w); if (front == h) front = nullptr; } if (w->id) { p_xcb_destroy_window(x, w->id); p_xcb_flush(x); } auto q = queue(w->thread); std::lock_guard l(q->lock); std::erase_if(q->messages, [&](auto& m) { return m.hwnd == h; }); std::erase_if(q->timers, [&](auto& t) { return t.w == h; }); return TRUE; }
BOOL ShowWindow(HWND h, int how) { Window* w = win(h); bool was = w->visible, on = how != SW_HIDE && how != SW_MINIMIZE; w->visible = on; w->style = (LONG)(on ? (DWORD)w->style | WS_VISIBLE : (DWORD)w->style & ~WS_VISIBLE); if (w->id && on != was) { if (on) p_xcb_map_window(x, w->id); else p_xcb_unmap_window(x, w->id); p_xcb_flush(x); if (!on && front == h) activate(h, false); } return was; }
BOOL IsWindow(HWND h) { return alive(h); }
BOOL IsWindowVisible(HWND h) { return win(h)->visible; }
BOOL IsIconic(HWND) { return FALSE; } BOOL IsZoomed(HWND) { return FALSE; }
BOOL UpdateWindow(HWND) { return TRUE; }
BOOL InvalidateRect(HWND h, LPCRECT, BOOL) { win(h)->dirty = true; ring(*queue(win(h)->thread)); return TRUE; }
BOOL ValidateRect(HWND h, LPCRECT) { win(h)->dirty = false; return TRUE; }
HDC BeginPaint(HWND h, PAINTSTRUCT* p) { *p = {}; win(h)->dirty = false; return nullptr; }
BOOL EndPaint(HWND, const PAINTSTRUCT*) { return TRUE; }
BOOL PeekMessageW(LPMSG m, HWND, UINT from, UINT to, UINT flags) { return take(m, from, to, flags & PM_REMOVE); }
BOOL GetMessageW(LPMSG m, HWND, UINT from, UINT to) {
    DWORD me = GetCurrentThreadId(); auto q = queue(me); for (;;) {
        if (take(m, from, to, true)) return m->message != WM_QUIT; long long next = -1; { std::lock_guard l(q->lock); for (auto& t : q->timers) if (next < 0 || t.next < next) next = t.next; } int wait = next < 0 ? -1 : (int)std::max(0ll, (next - clock_now() + 999999) / 1000000);
        pollfd f[2] = { { q->bell, POLLIN, 0 }, { -1, POLLIN, 0 } }; if (x && events_thread == me) { p_xcb_flush(x); f[1].fd = p_xcb_get_file_descriptor(x); if (p_xcb_connection_has_error(x)) { f[1].fd = -1; static bool told; if (!told) { told = true; for (auto* w : windows) if (w->id) put((HWND)w, WM_CLOSE, 0, 0); continue; } } }   // the X server is gone: as if the window had been closed
        poll(f, 2, wait); if (f[0].revents & POLLIN) { uint64_t n; (void)!read(q->bell, &n, 8); }
    }
}
BOOL TranslateMessage(const MSG* m) { if (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN) return FALSE; int k = (int)(m->lParam >> 16 & 0xFF); if (m->lParam & 1 << 24) k = m->wParam == VK_RETURN ? 96 : 0; if (!k || down[VK_CONTROL] & 0x8000) return FALSE; wchar_t c = letter(k + 8, down[VK_SHIFT] & 0x8000, false); if (!c) return FALSE; auto q = queue(GetCurrentThreadId()); std::lock_guard l(q->lock); q->messages.push_front({ m->hwnd, m->message == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR, (WPARAM)c, m->lParam, m->time, m->pt }); return TRUE; }
LRESULT DispatchMessageW(const MSG* m) { return m->hwnd && alive(m->hwnd) ? win(m->hwnd)->f(m->hwnd, m->message, m->wParam, m->lParam) : 0; }
LRESULT DefWindowProcW(HWND h, UINT m, WPARAM a, LPARAM) { switch (m) { case WM_CLOSE: DestroyWindow(h); break; case WM_SYSKEYDOWN: if (a == VK_F4) PostMessageW(h, WM_CLOSE, 0, 0); break; case WM_SETCURSOR: SetCursor((HCURSOR)IDC_ARROW); return FALSE; case WM_PAINT: ValidateRect(h, nullptr); break; case WM_MOUSEACTIVATE: return MA_ACTIVATE; case WM_ERASEBKGND: return 1; } return 0; }
BOOL PostMessageW(HWND h, UINT m, WPARAM a, LPARAM b) { if (!h) return PostThreadMessageW(GetCurrentThreadId(), m, a, b); if (!alive(h)) return fail(1400); put(h, m, a, b); return TRUE; }
LRESULT SendMessageW(HWND h, UINT m, WPARAM a, LPARAM b) { if (!alive(h)) return fail(1400); Window* w = win(h); if (w->thread == GetCurrentThreadId()) return w->f(h, m, a, b); LRESULT r = 0; HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); auto q = queue(w->thread); { std::lock_guard l(q->lock); q->sent.push_back({ { h, m, a, b, GetTickCount(), {} }, { &r, done } }); } ring(*q); while (WaitForSingleObject(done, 200) == WAIT_TIMEOUT && alive(h)) {} CloseHandle(done); return r; }
BOOL PostThreadMessageW(DWORD t, UINT m, WPARAM a, LPARAM b) { auto q = queue(t); { std::lock_guard l(q->lock); if (m == WM_QUIT) { q->quit = true; q->code = (int)a; } else q->messages.push_back({ nullptr, m, a, b, GetTickCount(), {} }); } ring(*q); return TRUE; }
void PostQuitMessage(int c) { PostThreadMessageW(GetCurrentThreadId(), WM_QUIT, (WPARAM)c, 0); }
UINT_PTR SetTimer(HWND h, UINT_PTR id, UINT ms, TIMERPROC) { auto q = queue(win(h)->thread); { std::lock_guard l(q->lock); std::erase_if(q->timers, [&](auto& t) { return t.w == h && t.id == id; }); long long e = std::max(ms, 10u) * 1000000ll; q->timers.push_back({ h, id, e, clock_now() + e }); } ring(*q); return id; }
BOOL KillTimer(HWND h, UINT_PTR id) { auto q = queue(win(h)->thread); std::lock_guard l(q->lock); return std::erase_if(q->timers, [&](auto& t) { return t.w == h && t.id == id; }) != 0; }

BOOL GetClientRect(HWND h, LPRECT r) { if (!alive(h)) return FALSE; std::lock_guard l(all); auto& a = win(h)->at; *r = { 0, 0, a.right - a.left, a.bottom - a.top }; return TRUE; }
BOOL GetWindowRect(HWND h, LPRECT r) { if (!alive(h)) return FALSE; std::lock_guard l(all); *r = win(h)->at; return TRUE; }
BOOL ClientToScreen(HWND h, LPPOINT p) { std::lock_guard l(all); p->x += win(h)->at.left; p->y += win(h)->at.top; return TRUE; }
BOOL ScreenToClient(HWND h, LPPOINT p) { std::lock_guard l(all); p->x -= win(h)->at.left; p->y -= win(h)->at.top; return TRUE; }
BOOL SetWindowPos(HWND h, HWND, int left, int top, int w, int t, UINT f) {
    Window* o = win(h); if (!o->id) return TRUE; int sw, sh; screen_size(sw, sh); bool full = (DWORD)o->style & WS_POPUP; if (f & SWP_FRAMECHANGED) over_all(o, full); RECT was; { std::lock_guard l(all); was = o->at; if (f & SWP_NOMOVE) { left = was.left; top = was.top; } if (f & SWP_NOSIZE) { w = was.right - was.left; t = was.bottom - was.top; } w = std::max(w, 1); t = std::max(t, 1); o->at = { left, top, left + w, top + t }; }
    uint32_t v[4] = { (uint32_t)left, (uint32_t)top, (uint32_t)w, (uint32_t)t }; p_xcb_configure_window(x, o->id, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, v); p_xcb_flush(x); if (was.right - was.left != w || was.bottom - was.top != t) put(h, WM_SIZE, SIZE_RESTORED, MAKELPARAM(w, t)); if (f & SWP_SHOWWINDOW) ShowWindow(h, SW_SHOW); if (f & SWP_HIDEWINDOW) ShowWindow(h, SW_HIDE); return TRUE;
}
LONG GetWindowLongW(HWND h, int i) { return i == GWL_STYLE ? win(h)->style : 0; }
LONG SetWindowLongW(HWND h, int i, LONG v) { LONG was = GetWindowLongW(h, i); if (i == GWL_STYLE) win(h)->style = v; return was; }
BOOL SetPropW(HWND h, LPCWSTR n, HANDLE v) { std::lock_guard l(all); win(h)->props[n] = v; return TRUE; }
BOOL AdjustWindowRectExForDpi(LPRECT, DWORD, BOOL, DWORD, UINT) { return TRUE; }   // the frame is the window manager's: a window's size is that of its inside
UINT GetDpiForWindow(HWND) { return 96; }
HWND GetForegroundWindow() { return front; }
BOOL SetForegroundWindow(HWND h) { if (!win(h)->id) return FALSE; if (win(h)->visible) { p_xcb_set_input_focus(x, XCB_INPUT_FOCUS_PARENT, win(h)->id, XCB_CURRENT_TIME); p_xcb_flush(x); } return TRUE; }
HWND SetFocus(HWND h) { SetForegroundWindow(h); return h; }
DWORD GetWindowThreadProcessId(HWND h, DWORD* p) { if (p) *p = h ? GetCurrentProcessId() : 0; return h ? win(h)->thread : 0; }   // a window that is not ours is never named here
HWND WindowFromPoint(POINT p) { std::lock_guard l(all); for (auto* w : windows) if (w->id && w->visible && PtInRect(&w->at, p)) return (HWND)w; return nullptr; }

HMONITOR MonitorFromWindow(HWND, DWORD) { return (HMONITOR)1; }
HMONITOR MonitorFromPoint(POINT, DWORD) { return (HMONITOR)1; }
HMONITOR MonitorFromRect(LPCRECT r, DWORD f) { int w, h; screen_size(w, h); RECT s{ 0, 0, w, h }, o; return f != MONITOR_DEFAULTTONULL || IntersectRect(&o, r, &s) ? (HMONITOR)1 : nullptr; }
BOOL GetMonitorInfoW(HMONITOR, MONITORINFO* m) { int w, h; screen_size(w, h); m->rcMonitor = m->rcWork = { 0, 0, w, h }; m->dwFlags = 1; return TRUE; }
BOOL EnumDisplaySettingsW(LPCWSTR, DWORD, DEVMODEW* d) { int w, h; screen_size(w, h); if (!x) return FALSE; d->dmPelsWidth = (DWORD)w; d->dmPelsHeight = (DWORD)h; d->dmBitsPerPel = 32; d->dmDisplayFrequency = (DWORD)(screen_rate > 1 ? screen_rate : 60); return TRUE; }
int GetSystemMetrics(int i) { int w, h; screen_size(w, h); switch (i) { case SM_CXSCREEN: case SM_CXVIRTUALSCREEN: return w; case SM_CYSCREEN: case SM_CYVIRTUALSCREEN: return h; case SM_CXICON: case SM_CYICON: return 32; case SM_CXSMICON: case SM_CYSMICON: return 16; } return 0; }

// Windows' own arrow, nothing, or a picture that the port draws (menu_cursor): X takes such a picture through its Render extension
struct Drawn { int w, h, x, y; std::vector<uint32_t> px; xcb_cursor_t id; }; static HCURSOR shown_cursor = (HCURSOR)IDC_ARROW;
static xcb_cursor_t drawn(Drawn& d) {
    if (d.id) return d.id; static struct { bool tried; uint32_t format; void* lib; uint8_t major; } r; std::lock_guard l(all);
    struct Form { uint32_t id; uint8_t type, depth, pad[2]; uint16_t rs, rm, gs, gm, bs, bm, as, am; uint32_t map; }; struct Reply { uint8_t type, pad; uint16_t sequence; uint32_t length, formats, screens, depths, visuals, subpixels; uint32_t pad2[1]; }; struct Cookie { unsigned n; };
    static uint32_t (*picture)(xcb_connection_t*, uint32_t, uint32_t, uint32_t, uint32_t, const void*); static uint32_t (*cursor)(xcb_connection_t*, uint32_t, uint32_t, uint16_t, uint16_t); static uint32_t (*drop)(xcb_connection_t*, uint32_t); static decltype(&xcb_put_image) image; static decltype(&xcb_create_gc) gc; static decltype(&xcb_free_gc) no_gc;
    if (!r.tried) {
        r.tried = true; void* m = dlopen("libxcb-render.so.0", RTLD_NOW | RTLD_LOCAL); void* c = dlopen("libxcb.so.1", RTLD_NOW | RTLD_LOCAL); if (!m || !c) return arrow; auto ask = (Cookie(*)(xcb_connection_t*))dlsym(m, "xcb_render_query_pict_formats"); auto reply = (Reply*(*)(xcb_connection_t*, Cookie, void*))dlsym(m, "xcb_render_query_pict_formats_reply"); auto list = (Form*(*)(const Reply*))dlsym(m, "xcb_render_query_pict_formats_formats");
        picture = (decltype(picture))dlsym(m, "xcb_render_create_picture"); cursor = (decltype(cursor))dlsym(m, "xcb_render_create_cursor"); drop = (decltype(drop))dlsym(m, "xcb_render_free_picture"); image = (decltype(image))dlsym(c, "xcb_put_image"); gc = (decltype(gc))dlsym(c, "xcb_create_gc"); no_gc = (decltype(no_gc))dlsym(c, "xcb_free_gc");
        if (ask && reply && list && picture && cursor && drop && image && gc && no_gc) if (Reply* a = reply(x, ask(x), nullptr)) { Form* f = list(a); for (uint32_t i = 0; i < a->formats; i++) if (f[i].type == 1 && f[i].depth == 32 && f[i].am == 255 && f[i].as == 24 && f[i].rs == 16 && f[i].bs == 0) { r.format = f[i].id; break; } free(a); }
    }
    if (!r.format) return arrow; xcb_pixmap_t p = p_xcb_generate_id(x); p_xcb_create_pixmap(x, 32, p, screen->root, (uint16_t)d.w, (uint16_t)d.h); xcb_gcontext_t g = p_xcb_generate_id(x); gc(x, g, p, 0, nullptr); image(x, XCB_IMAGE_FORMAT_Z_PIXMAP, p, g, (uint16_t)d.w, (uint16_t)d.h, 0, 0, 0, 32, (uint32_t)(d.px.size() * 4), (const uint8_t*)d.px.data());
    uint32_t v = p_xcb_generate_id(x); picture(x, v, p, r.format, 0, nullptr); d.id = p_xcb_generate_id(x); cursor(x, d.id, v, (uint16_t)d.x, (uint16_t)d.y); drop(x, v); no_gc(x, g); p_xcb_free_pixmap(x, p); return d.id;
}
HCURSOR LoadCursorW(HINSTANCE, LPCWSTR n) { return (HCURSOR)n; }
HCURSOR GetCursor() { return shown_cursor; }
HCURSOR SetCursor(HCURSOR c) { HCURSOR r = shown_cursor; std::lock_guard l(all); shown_cursor = c; if (!x) return r; uint32_t v = !c ? nothing : (size_t)c < 0x10000 ? arrow : drawn(*(Drawn*)c); for (auto* w : windows) if (w->id && w->pointer != (int)v) { w->pointer = (int)v; p_xcb_change_window_attributes(x, w->id, XCB_CW_CURSOR, &v); p_xcb_flush(x); } return r; }
bool tmx_bitmap(HBITMAP, int& w, int& h, const uint32_t*& px);         // draw.cpp
HCURSOR CreateIconIndirect(ICONINFO* i) { int w, h; const uint32_t* p; if (!tmx_bitmap(i->hbmColor, w, h, p)) return (HCURSOR)IDC_ARROW; auto* d = new Drawn{ w, h, (int)i->xHotspot, (int)i->yHotspot, {}, 0 }; for (int n = 0; n < w * h; n++) { uint32_t v = p[n], a = v >> 24; auto k = [&](int s) { return ((v >> s & 255) * a + 127) / 255; }; d->px.push_back(a << 24 | k(16) << 16 | k(8) << 8 | k(0)); } return (HCURSOR)d; }   // Render wants the colours multiplied
int tmx_graphics_memory() {                                           // MB of the biggest card. A chip that shares the PC's memory names what the firmware has set aside; the Deck's 1 GB would mean the smallest settings, so what it may borrow counts too
    long long most = 0; for (int i = 0; i < 16; i++) { long long v[2] = {}; const char* n[2] = { "vram", "gtt" }; for (int k = 0; k < 2; k++) { char p[96]; snprintf(p, sizeof p, "/sys/class/drm/card%d/device/mem_info_%s_total", i, n[k]); if (FILE* f = fopen(p, "r")) { if (fscanf(f, "%lld", &v[k]) != 1) v[k] = 0; fclose(f); } } most = std::max(most, v[0] >= 3ll << 30 ? v[0] : v[0] + v[1] / 2); } return (int)(most >> 20);
}
int ShowCursor(BOOL) { return 0; }
BOOL GetCursorPos(LPPOINT p) { p->x = px; p->y = py; return TRUE; }
BOOL SetCursorPos(int a, int b) { if (!x) return FALSE; p_xcb_warp_pointer(x, XCB_NONE, screen->root, 0, 0, 0, 0, (int16_t)a, (int16_t)b); p_xcb_flush(x); return TRUE; }
BOOL ClipCursor(LPCRECT r) { if (!x) return FALSE; if (!r) { if (confined) { p_xcb_ungrab_pointer(x, XCB_CURRENT_TIME); p_xcb_flush(x); } confined = false; return TRUE; } HWND f = front; if (!f || confined) return TRUE; auto* a = p_xcb_grab_pointer_reply(x, p_xcb_grab_pointer(x, 0, win(f)->id, XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, win(f)->id, XCB_NONE, XCB_CURRENT_TIME), nullptr); confined = a && a->status == XCB_GRAB_STATUS_SUCCESS; free(a); return confined; }
HWND SetCapture(HWND h) { return hold.exchange(h); }                  // X itself keeps the pointer for a window while a button is held
BOOL ReleaseCapture() { HWND h = hold.exchange(nullptr); if (h && alive(h)) SendMessageW(h, WM_CAPTURECHANGED, 0, 0); return TRUE; }
HWND GetCapture() { return hold; }
SHORT GetAsyncKeyState(int k) { short v = down[k & 255]; if (v & 1) down[k & 255] = (short)(v & ~1); return v; }
SHORT GetKeyState(int k) { return (SHORT)(down[k & 255] & 0x8000); }
UINT MapVirtualKeyW(UINT c, UINT how) {
    if (how == MAPVK_VSC_TO_VK || how == MAPVK_VSC_TO_VK_EX) { bool e0 = c >> 8 == 0xE0; for (int k = 1; k < 128; k++) { Key v = key_of(k); if (v.vk && v.scan == (c & 0xFF) && v.e0 == e0) { if (how == MAPVK_VSC_TO_VK) return v.vk == VK_LSHIFT || v.vk == VK_RSHIFT ? VK_SHIFT : v.vk == VK_LCONTROL || v.vk == VK_RCONTROL ? VK_CONTROL : v.vk == VK_LMENU || v.vk == VK_RMENU ? VK_MENU : v.vk; return v.vk; } } return 0; }
    if (c == VK_SHIFT) c = VK_LSHIFT; if (c == VK_CONTROL) c = VK_LCONTROL; if (c == VK_MENU) c = VK_LMENU; for (int k = 1; k < 128; k++) { Key v = key_of(k); if (v.vk != c) continue; if (how == MAPVK_VK_TO_VSC) return v.scan; if (how == MAPVK_VK_TO_VSC_EX) return v.scan | (v.e0 ? 0xE000u : 0); if (v.e0) return 0; open_display(); wchar_t l = letter(k + 8, false, false); if (!l && symbols.empty()) { static const char plain[] = "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./"; l = k < (int)sizeof plain ? plain[k] : k == 57 ? ' ' : 0; } return (UINT)(up_letter(l)); } return 0;
}
int GetKeyNameTextW(LONG, LPWSTR w, int n) { if (n) *w = 0; return 0; }
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE* d, UINT, UINT) { raw_wanted = !(d->dwFlags & RIDEV_REMOVE); if (!raw_wanted) { std::lock_guard l(raw_lock); raws.clear(); } return TRUE; }
UINT GetRawInputBuffer(RAWINPUT* to, UINT* size, UINT) { std::lock_guard l(raw_lock); UINT n = 0, room = *size / (UINT)sizeof *to; while (n < room && !raws.empty()) { to[n++] = raws.front(); raws.pop_front(); } return n; }
int MessageBoxA(HWND, LPCSTR text, LPCSTR title, UINT) {              // zenity or kdialog, if there is one (SteamOS has both); the text always goes to the terminal
    fprintf(stderr, "%s: %s\n", title ? title : "", text ? text : ""); if (getenv("TMX_NO_DIALOG") || (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY"))) return IDOK; pid_t p = fork(); if (!p) { execlp("kdialog", "kdialog", "--title", title, "--error", text, nullptr); execlp("zenity", "zenity", "--error", "--no-markup", "--title", title, "--text", text, nullptr); _exit(127); } if (p > 0) waitpid(p, nullptr, 0); return IDOK;
}
int MessageBoxW(HWND h, LPCWSTR text, LPCWSTR title, UINT f) { return MessageBoxA(h, utf8(text).c_str(), utf8(title).c_str(), f); }
