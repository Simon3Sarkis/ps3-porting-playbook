// Between the player and the game: keys and mouse of the window, the console's own messages, questions, keyboard and notices drawn over the picture, and closing the window.
// The panels are painted by the CPU, text by Windows (GDI), whenever something on them changes; surfaces.cpp lays the result over the picture (window.h). Sizes are for a window 720 high and grow with it.
// Threads: message() runs on the window's thread, cover() and may_close() on the graphics thread, which also looks at the controllers for the dialogs; `ui` guards what both need.
#include "dialogs.h"
#include "pads.h"
#include "input.h"
#include "window.h"
#include "menu_texts.h"
#include "trophy_card.h"
#include "trophies_page.h"
#include "../../launcher/overlay/look_pictures.h"
#include "../../launcher/overlay/panel.h"
#include "../../launcher/src/resources.h"
#include "button_pictures.h"
#include "skip.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <thread>

#ifndef TMX_LOOK_PICTURES
namespace tmx::look { const Messages& messages() { static const Messages none{}; return none; } }      // a game without launcher/look/pictures.cpp: from_game stays null and this is never asked
#endif
namespace tmx::rt {
// ---- keys and focus, from the window's messages: they do not see what is typed into other programs, and Alt+Enter is no Enter
static std::atomic<u8> keys[256]; static std::atomic<bool> front, pointer_seen{ true }; static constexpr UINT kPointer = WM_APP + 78;        // kPointer: the input layer says that the mouse or a controller leads now
static SHORT key_state(int k) { return keys[k & 255] ? (SHORT)0x8000 : (SHORT)0; }
static bool in_front() { return front; }
static void let_go() { for (auto& k : keys) k = 0; }

// ---- what the player does with a dialog
enum Act : u32 { NOTHING, PRESS, YES, NO, CANCEL, SHIFT, SPACE, ERASE, LETTER };   // LETTER + its place in the rows of the keyboard. PRESS: the button the cursor stands on
struct Spot { RECT r; Act act; };
static SRWLOCK ui = SRWLOCK_INIT; static u32 shown; static Dialog dialog; static std::u16string typed; static int column, row; static bool shift; static std::vector<Spot> spots; static std::atomic<bool> asking; static POINT place; static std::atomic<u32> own_changes{ 1 };
static const char* const kRows[2][4] = { { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-" }, { "!\"#$%&/()=", "QWERTYUIOP", "ASDFGHJKL?", "ZXCVBNM;:_" } };
static const Act kLast[4] = { SHIFT, SPACE, ERASE, YES };             // the row below the letters
static void done(Answer a) { dialog_answer(shown, a, typed); own_changes++; }
static void letter(char16_t x) { if (typed.size() < dialog.limit) typed += x; own_changes++; }
static void act(Act a) {                                              // ui held
    own_changes++; if (!shown) return;
    if (a >= LETTER) { u32 k = a - LETTER; letter((char16_t)kRows[shift][k / 10][k % 10]); return; }
    switch (a) {
    case PRESS: if (dialog.typing) act(row < 4 ? (Act)(LETTER + row * 10 + column) : kLast[column * 4 / 10]); else act(dialog.buttons == Buttons::YES_NO && column ? NO : YES); break;
    case YES: done(Answer::YES); break; case NO: done(Answer::NO); break;
    case CANCEL: done(dialog.can_cancel ? Answer::CANCEL : dialog.buttons == Buttons::YES_NO ? Answer::NO : dialog.buttons == Buttons::OK ? Answer::YES : Answer::CANCEL); break;   // the button for back always leads out
    case SHIFT: shift = !shift; break; case SPACE: letter(u' '); break; case ERASE: if (!typed.empty()) typed.pop_back(); if (!typed.empty() && typed.back() >= 0xD800 && typed.back() < 0xDC00) typed.pop_back(); break;
    default: break;
    }
}
static void go(int dx, int dy) {
    own_changes++; if (!shown) return; if (!dialog.typing) { if (dialog.buttons == Buttons::YES_NO) column = dx < 0 || dy < 0 ? 0 : 1; return; } row = (row + dy + 5) % 5; if (row < 4) column = (column + dx + 10) % 10; else if (dx) { int k = (column * 4 / 10 + dx + 4) % 4; column = (k * 10 + 5) / 4; }
}
// The dialog in front has changed: the cursor starts where the game wants it
static void look_at_dialogs() {                                       // ui held
    static u32 seen; u32 n = dialog_changes; if (n == seen) return; seen = n; own_changes++; Dialog d; u32 id = dialog_in_front(d); if (id != shown) { typed = d.typed; row = d.typing ? 1 : 0; column = !d.typing && d.cursor_on_no ? 1 : 0; shift = false; spots.clear(); } shown = id; dialog = d;
    bool wants = shown && dialog.buttons != Buttons::NONE; pads_take(wants); asking = wants;
}
static void pads_for_dialogs() {                                      // ui held; a held direction repeats
    static u32 before, on; static u64 again; if (shown != on) { on = shown; before = ~0u; } if (!shown) return; u32 now = pads_held(); u64 t = micros(); static const u32 kWays = 0xFu << PAD_UP | 0xFu << PAD_LEFT_X_MINUS; u32 fresh = now & ~before;
    if (fresh & kWays) again = t + 400000; else if (now & kWays && t > again) { fresh |= now & kWays; again = t + 120000; } before = now; auto any = [&](std::initializer_list<PadInput> p) { for (PadInput x : p) if (fresh >> x & 1) return true; return false; };
    int dx = any({ PAD_RIGHT, PAD_LEFT_X_PLUS }) - any({ PAD_LEFT, PAD_LEFT_X_MINUS }), dy = any({ PAD_DOWN, PAD_LEFT_Y_PLUS }) - any({ PAD_UP, PAD_LEFT_Y_MINUS }); if (dx || dy) go(dx, dy);
    if (any({ PAD_CROSS })) act(PRESS); else if (any({ PAD_CIRCLE })) act(CANCEL); else if (dialog.typing) { if (any({ PAD_START })) act(YES); if (any({ PAD_SQUARE })) act(ERASE); if (any({ PAD_TRIANGLE })) act(SPACE); if (any({ PAD_L3, PAD_L2 })) act(SHIFT); }
}
static bool key_for_dialog(WPARAM k) {                                // ui held; true: the key belongs to the dialog
    if (!shown) return false; if (dialog.buttons == Buttons::NONE) { if (k != VK_ESCAPE || !dialog.can_cancel) return false; act(CANCEL); return true; }
    switch (k) {
    case VK_RETURN: if (dialog.typing) act(YES); else act(PRESS); return true; case VK_ESCAPE: act(CANCEL); return true; case VK_LEFT: go(-1, 0); return true; case VK_RIGHT: go(1, 0); return true; case VK_UP: go(0, -1); return true; case VK_DOWN: go(0, 1); return true;
    case VK_BACK: act(dialog.typing ? ERASE : CANCEL); return true; case VK_TAB: if (!dialog.typing) go(column ? -1 : 1, 0); return true; case VK_SPACE: if (!dialog.typing) act(PRESS); return true;
    } return true;
}
static bool under(LPARAM b, bool press) {                             // ui held; the pointer over a button
    POINT p{ GET_X_LPARAM(b) - place.x, GET_Y_LPARAM(b) - place.y }; for (auto& s : spots) if (PtInRect(&s.r, p)) {
        if (press) { act(s.act); return true; } int r = row, c = column; if (s.act >= LETTER) { r = (s.act - LETTER) / 10; c = (s.act - LETTER) % 10; } else if (dialog.typing) { r = 4; for (int k = 0; k < 4; k++) if (kLast[k] == s.act) c = (k * 10 + 5) / 4; } else c = s.act == NO; if (r != row || c != column) { row = r; column = c; own_changes++; } return true; }
    return false;
}

// ---- messages of the window
// The pointer: there while the mouse leads (input_leader.h), and it stays until a controller, or in play a key that drives, is used. In play it is not on the picture as long as the mouse looks or steers; in menus, in the pause menu and over a
// question it is. Another program in front: Windows decides
static bool pointer_wanted() {
    if (!front) { HWND h = gpu::window(); if (h && GetForegroundWindow() == h) front = true; }      // Windows tells only the change: a window that was in front before anybody listened would count as behind for ever
    return !front || (input::mouse_leads() && (asking || !(input::uses_mouse() || input::match_runs())));
}
static HCURSOR arrow(HWND h) { HCURSOR c = own_arrow ? (HCURSOR)own_arrow(h) : nullptr; return c ? c : LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); }
static bool pointer_there() { CURSORINFO c{ sizeof c }; return GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING) && c.hCursor; }
static void show_pointer(HWND h) {
    bool seen = pointer_wanted(); static u32 told; if (seen != pointer_seen && told < 40) { told++; log("the pointer: %s (%s leads, %s, window %s)", seen ? "shown" : "away", input::mouse_leads() ? "the mouse" : "a controller or the keys", input::match_runs() ? "a match runs" : "a menu", front ? "in front" : "behind"); }
    if (seen == pointer_seen && (seen || !pointer_there())) return;      // away, but still on the picture: something has put it back, or it was not over the window when it should go. Asked again with every tick of the timer
    pointer_seen = seen; POINT p; RECT r; if (GetCursorPos(&p) && WindowFromPoint(p) == h && GetClientRect(h, &r) && ScreenToClient(h, &p) && PtInRect(&r, p)) SetCursor(seen ? arrow(h) : nullptr); }
static bool message(HWND h, UINT m, WPARAM a, LPARAM b, LRESULT& out) {
    static u64 closed; out = 0; switch (m) {
    case WM_CLOSE: if (!closed) closed = micros(); return false;
    case WM_CREATE: SetTimer(h, 1, 300, nullptr); return false;
    case WM_ACTIVATE: front = LOWORD(a) != WA_INACTIVE && !HIWORD(a); if (!front) let_go(); else if (LOWORD(a) == WA_CLICKACTIVE) input::pointer_clicked(); return false;
    case kPointer: show_pointer(h); return true;
    case WM_KILLFOCUS: let_go(); return false;
    case WM_MOUSEACTIVATE: if (LOWORD(b) == HTCLIENT && !front) { out = MA_ACTIVATEANDEAT; return true; } return false;                        // the click that brings the window to the front is no shot
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        if (m == WM_SYSKEYDOWN && (a == VK_RETURN || a == VK_F4)) return false; if (a == VK_F11 && !(b & 1 << 30)) { SendMessageW(h, WM_SYSKEYDOWN, VK_RETURN, 1 << 29); return true; }
        { Lock l(ui); if (key_for_dialog(a)) { return false; } }      // on to TranslateMessage's letters
        int k = (int)a, own = (int)MapVirtualKeyW(((UINT)b >> 16 & 0xFF) | (b & 1 << 24 ? 0xE000u : 0), MAPVK_VSC_TO_VK_EX); if (b & 1 << 30 && !keys[k & 255]) return m == WM_SYSKEYDOWN && k != VK_SPACE;     // the repetition of a press that was not for the game: it answered a question, or the window was not in front
        keys[k & 255] = 1; if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU) keys[own & 255] = 1; return m == WM_SYSKEYDOWN && k != VK_SPACE; }
    case WM_KEYUP: case WM_SYSKEYUP: { int k = (int)a, own = (int)MapVirtualKeyW(((UINT)b >> 16 & 0xFF) | (b & 1 << 24 ? 0xE000u : 0), MAPVK_VSC_TO_VK_EX); keys[k & 255] = 0; if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU) { keys[own & 255] = 0; if (k == VK_SHIFT) keys[VK_LSHIFT] = keys[VK_RSHIFT] = 0; } return false; }
    case WM_CHAR: { Lock l(ui); if (shown && dialog.typing && a >= 32 && a != 127) letter((char16_t)a); return true; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: { { Lock l(ui); if (shown && dialog.buttons != Buttons::NONE) { under(b, true); return true; } } keys[VK_LBUTTON] = 1; SetCapture(h); return true; }
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: keys[VK_RBUTTON] = !asking; SetCapture(h); return true;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: keys[VK_MBUTTON] = !asking; SetCapture(h); return true;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: keys[HIWORD(a) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2] = !asking; SetCapture(h); out = TRUE; return true;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP: keys[m == WM_LBUTTONUP ? VK_LBUTTON : m == WM_RBUTTONUP ? VK_RBUTTON : m == WM_MBUTTONUP ? VK_MBUTTON : HIWORD(a) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2] = 0; if (!(a & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2))) ReleaseCapture(); out = m == WM_XBUTTONUP; return true;
    case WM_CAPTURECHANGED: for (int k : { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 }) if ((HWND)b != h) keys[k] = 0; return false;
    case WM_MOUSEMOVE: { static POINT was{ -1, -1 }; POINT p{ GET_X_LPARAM(b), GET_Y_LPARAM(b) }; if (p.x != was.x || p.y != was.y) { was = p; input::pointer_at(p.x, p.y); Lock l(ui); if (shown) under(b, false); } return false; }     // Windows also sends it when only something under the pointer has changed
    case WM_SETCURSOR: if (LOWORD(b) != HTCLIENT) return false; SetCursor(pointer_wanted() ? arrow(h) : nullptr); out = TRUE; return true;
    case WM_TIMER: { if (closed && micros() - closed > 30000000) finish(0, "the window was closed, and the game did not end in time"); show_pointer(h); return true; }
    } return false;
}

// ---- painting
#ifdef TMX_OWN_LOOK
#include <launcher/look/colours.h>
#else
namespace look { constexpr u32 PAPER = 0x16181C, INK = 0xF2F2F0, DIM = 0xA8ABB0, MARK = 0xC8281C, ON_MARK = INK, KEY = 0x33373E; constexpr wchar_t FACE[] = L"Anton"; }      // a game may bring its own (launcher/overlay/style.h). ON_MARK: letters on MARK. FACE: the name in title.ttf
#endif
static std::atomic<const tmx::look::FromGame*> from_game;                // pictures and letters of the game's own menus from the player's copy, for a look that wants them (launcher/overlay/look_pictures.h); null: drawn by us
std::string game_lettering() { const auto* g = from_game.load(); return g ? g->font : std::string(); }      // for the counter of pictures (launcher/overlay): empty while they are being read, or when there are none
static bool has_letters(const std::wstring& t) {                      // can the game's lettering write this?
    const auto* g = from_game.load(); if (!g || g->face.empty()) return false; static HDC dc; static bool seen[0x3000], good[0x3000]; if (!dc) { dc = CreateCompatibleDC(nullptr); SelectObject(dc, CreateFontW(-32, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, std::wstring(g->face.begin(), g->face.end()).c_str())); }
    for (wchar_t c : t) { if (c < 32) continue; if (c >= 0x3000) return false; if (!seen[c]) { WORD i = 0xFFFF; good[c] = GetGlyphIndicesW(dc, &c, 1, &i, GGI_MARK_NONEXISTING_GLYPHS) == 1 && i != 0xFFFF; seen[c] = true; } if (!good[c]) return false; } return true;
}
static const wchar_t* title_face() {                                  // the port's own capitals, when the program has them with it (tests have not)
    static const wchar_t* face = [] { HMODULE m = GetModuleHandleW(nullptr); HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(ID_FONT_TITLE), (LPCWSTR)RT_RCDATA); HGLOBAL h = r ? LoadResource(m, r) : nullptr; DWORD n = 0; return h && AddFontMemResourceEx(LockResource(h), SizeofResource(m, r), nullptr, &n) && n ? look::FACE : L"Segoe UI"; }(); return face;
}
struct Canvas {
    u32 w = 0, h = 0; std::vector<u32> px; HDC dc = nullptr; HBITMAP map = nullptr; u32* ink = nullptr; std::map<std::pair<int, int>, HFONT> fonts, own_fonts;   // ink: white text on black, from which only the brightness is taken
    void size(u32 a, u32 b) {
        if (a == w && b == h) { std::fill(px.begin(), px.end(), 0); return; } w = a; h = b; px.assign((size_t)w * h, 0); if (!dc) dc = CreateCompatibleDC(nullptr); if (!dc) stop("Windows gives no drawing context for text"); BITMAPINFO i{}; i.bmiHeader = { sizeof(BITMAPINFOHEADER), (LONG)w, -(LONG)h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
        HBITMAP fresh = CreateDIBSection(dc, &i, DIB_RGB_COLORS, (void**)&ink, nullptr, 0); if (!fresh) stop("Windows gives no bitmap of %ux%u for text", w, h); SelectObject(dc, fresh); if (map) DeleteObject(map); map = fresh; SetBkMode(dc, TRANSPARENT); SetTextColor(dc, 0xFFFFFF);
    }
    RECT inside(const RECT& r) const { return { std::max(r.left, (LONG)0), std::max(r.top, (LONG)0), std::min(r.right, (LONG)w), std::min(r.bottom, (LONG)h) }; }
    static u32 over(u32 under, u32 colour, u32 alpha) { u32 r = 0; for (int s = 0; s < 32; s += 8) { u32 c = s == 24 ? 255 : colour >> s & 255, u = under >> s & 255; r |= std::min(255u, (c * alpha + u * (255 - alpha) + 127) / 255) << s; } return r; }
    void box(RECT r, u32 colour, u32 alpha, int round = 0) {
        r = inside(r); int rw = r.right - r.left, rh = r.bottom - r.top; round = std::min({ round, rw / 2, rh / 2 });
        for (int y = 0; y < rh; y++) for (int x = 0; x < rw; x++) {
            u32 a = alpha; if (round) { float cx = x < round ? (float)round - x - 0.5f : x >= rw - round ? x - (float)(rw - round) + 0.5f : 0, cy = y < round ? (float)round - y - 0.5f : y >= rh - round ? y - (float)(rh - round) + 0.5f : 0; if (cx > 0 && cy > 0) a = (u32)((float)alpha * std::clamp((float)round - sqrtf(cx * cx + cy * cy) + 0.5f, 0.0f, 1.0f)); }
            if (a) { u32& p = px[(size_t)(r.top + y) * w + r.left + x]; p = over(p, colour, a); } }
    }
    void image(const std::vector<u32>& from, int iw, int ih, int x0, int y0) {       // a picture whose colours are multiplied by alpha already
        for (int y = 0; y < ih; y++) for (int x = 0; x < iw; x++) { const int a = x0 + x, b = y0 + y; if (a < 0 || b < 0 || a >= (int)w || b >= (int)h) continue; u32& p = px[(size_t)b * w + a]; const u32 q = from[(size_t)y * iw + x], n = 255 - (q >> 24); u32 r = 0; for (int s = 0; s < 32; s += 8) r |= std::min(255u, (q >> s & 255) + ((p >> s & 255) * n + 127) / 255) << s; p = r; }
    }
    void blend(int x, int y, const Png& p) {                          // colours already multiplied by alpha
        const RECT r = inside({ x, y, x + (int)p.width, y + (int)p.height }); for (LONG j = r.top; j < r.bottom; j++) for (LONG i = r.left; i < r.right; i++) { const u32 a = p.px[(size_t)(j - y) * p.width + (size_t)(i - x)]; u32& d = px[(size_t)j * w + i]; u32 o = 0; for (int b = 0; b < 32; b += 8) o |= std::min(255u, (a >> b & 255) + ((d >> b & 255) * (255 - (a >> 24)) + 127) / 255) << b; d = o; }
    }
    void frame(const tmx::look::Image& p, const tmx::look::Frame& f, RECT r, float s) {       // round r, or on it: nine pieces, the borders in their own shape
        const float k = std::min({ f.grain * s, (float)(r.right - r.left) / (float)std::max(1, f.keep[0] + f.keep[2]), (float)(r.bottom - r.top) / (float)std::max(1, f.keep[1] + f.keep[3]) }); const int x0 = r.left - (int)lroundf((float)f.out[0] * k), y0 = r.top - (int)lroundf((float)f.out[1] * k), x1 = r.right + (int)lroundf((float)f.out[2] * k), y1 = r.bottom + (int)lroundf((float)f.out[3] * k);
        const auto from = [k](int at, int size, int a, int b, int near_, int far_) { const float t = (float)at + 0.5f, n = (float)near_ * k, m = (float)size - (float)far_ * k; return (t < n ? (float)a + t / k : t >= m ? (float)b - ((float)size - t) / k : (float)(a + near_) + (t - n) / std::max(m - n, 1e-3f) * (float)(b - far_ - a - near_)) - 0.5f; };
        for (int y = std::max(y0, 0); y < std::min(y1, (int)h); y++) {
            const float v = std::clamp(from(y - y0, y1 - y0, f.y0, f.y1, f.keep[1], f.keep[3]), 0.0f, (float)(p.height - 1)); const int v0 = (int)v, v1 = std::min(v0 + 1, p.height - 1); const u32 fv = (u32)((v - (float)v0) * 256), *a = &p.px[(size_t)v0 * p.width], *b = &p.px[(size_t)v1 * p.width];
            for (int x = std::max(x0, 0); x < std::min(x1, (int)w); x++) {
                const float u = std::clamp(from(x - x0, x1 - x0, f.x0, f.x1, f.keep[0], f.keep[2]), 0.0f, (float)(p.width - 1)); const int u0 = (int)u, u1 = std::min(u0 + 1, p.width - 1); const u32 fu = (u32)((u - (float)u0) * 256); u32 q = 0;
                for (int c = 0; c < 32; c += 8) q |= (((a[u0] >> c & 255) * (256 - fu) + (a[u1] >> c & 255) * fu) * (256 - fv) + ((b[u0] >> c & 255) * (256 - fu) + (b[u1] >> c & 255) * fu) * fv) >> 16 << c; if (!q) continue;
                u32& d = px[(size_t)y * w + x]; const u32 n = 255 - (q >> 24); u32 o = 0; for (int c = 0; c < 32; c += 8) o |= std::min(255u, (q >> c & 255) + ((d >> c & 255) * n + 127) / 255) << c; d = o; }
        }
    }
    void glow(RECT r, u32 colour, u32 alpha) {                        // strongest in the middle, nothing at the edge
        const float cx = (float)(r.left + r.right) / 2, cy = (float)(r.top + r.bottom) / 2, rx = std::max(1.0f, cx - (float)r.left), ry = std::max(1.0f, cy - (float)r.top); r = inside(r);
        for (LONG y = r.top; y < r.bottom; y++) for (LONG x = r.left; x < r.right; x++) { const float dx = ((float)x + 0.5f - cx) / rx, dy = ((float)y + 0.5f - cy) / ry, d = 1 - dx * dx - dy * dy; if (d > 0) { u32& p = px[(size_t)y * w + x]; p = over(p, colour, (u32)((float)alpha * d + 0.5f)); } }
    }
    HFONT font(int size, int weight, const std::wstring& t) {
        if (!has_letters(t)) return font(size, weight); size = size * 9 / 10; HFONT& f = own_fonts[{ size, weight >= 600 }]; if (!f) { const std::string& n = from_game.load()->face; f = CreateFontW(-size, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, std::wstring(n.begin(), n.end()).c_str()); if (!f) return font(size, weight); } return f; }
    HFONT font(int size, int weight) { HFONT& f = fonts[{ size, weight }]; if (!f) { f = CreateFontW(-size, 0, 0, 0, weight == trophies::TITLE_FACE ? 400 : weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, weight == trophies::TITLE_FACE ? title_face() : L"Segoe UI"); if (!f) stop("Windows has no font for the messages"); } return f; }
    int height(const std::wstring& t, int width, int size, int weight) { SelectObject(dc, font(size, weight, t)); RECT r{ 0, 0, width, 0 }; DrawTextW(dc, t.c_str(), (int)t.size(), &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL); return r.bottom; }
    int width(const std::wstring& t, int size, int weight) { SelectObject(dc, font(size, weight, t)); SIZE s{}; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s); return s.cx; }
    void text(RECT r, const std::wstring& t, int size, int weight, u32 colour, UINT how) {
        SelectObject(dc, font(size, weight, t)); RECT q = r; DrawTextW(dc, t.c_str(), (int)t.size(), &q, how | DT_NOPREFIX); GdiFlush(); r = inside(r);
        for (LONG y = r.top; y < r.bottom; y++) for (LONG x = r.left; x < r.right; x++) { u32& i = ink[(size_t)y * w + x]; if (u32 a = i >> 8 & 255) { u32& p = px[(size_t)y * w + x]; p = over(p, colour, a); } i = 0; }
    }
};
static std::wstring wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n); return r; }
static std::wstring word(const std::string& s) { return wide(menus::tr(s)); }
static std::wstring sign(input::Input i, const char* key) {           // the name of a button on the device used last
    const auto p = input::pictures(); return p == input::KEYBOARD ? word(key) : word(input::label(p, i));
}
using namespace look;                                                 // PAPER, INK, DIM, MARK, KEY
static Canvas canvas; static bool closing;
static RECT skip_sign(const skip::Sign& k, u32 w, u32 h, float s) {   // at the bottom right, over a logo or a film: the button of the device used last, and for a film how much of the time it is held already
    auto z = [&](float x) { return (int)lroundf(x * s); }; const bool holds = k.how == skip::How::HOLD; const std::wstring t = word(holds ? "HOLD TO SKIP" : "SKIP"); static std::vector<u32> px; static int pw, made; static u32 of; const int size = z(30); const u32 set = (u32)buttons_shown() + 1;
    if (made != size || of != set) { made = 0; if (button_image(PAD_CROSS, size, px, pw)) made = size, of = set; } const std::wstring name = made ? L"" : sign(input::CROSS, "Enter"); const int bw = made ? pw : canvas.width(name, z(18), 600), tw = canvas.width(t, z(18), 600), in = z(14), bh = z(46);
    RECT r{ (LONG)w - z(28) - 3 * in + z(4) - bw - tw, (LONG)h - z(28) - bh, (LONG)w - z(28), (LONG)h - z(28) }; canvas.box(r, PAPER, 200, z(10)); if (made) canvas.image(px, pw, size, r.left + in, r.top + (bh - size) / 2); else canvas.text({ r.left + in, r.top, r.left + in + bw + z(2), r.bottom }, name, z(18), 600, INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    canvas.text({ r.left + 2 * in - z(4) + bw, r.top, r.right, r.bottom }, t, z(18), 600, INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE); if (holds) { RECT b{ r.left + z(10), r.bottom - z(6), r.right - z(10), r.bottom - z(3) }; canvas.box(b, KEY, 255); b.right = b.left + (b.right - b.left) * k.filled / skip::STEPS; if (b.right > b.left) canvas.box(b, MARK, 255); } return r;
}
static void button(RECT r, const std::wstring& t, bool on, float s, int size) {
    if (const auto* g = from_game.load()) { const auto& m = tmx::look::messages(); const auto& f = on ? m.button_on : m.button; canvas.frame(g->images[(size_t)f.picture], f, r, s); if (on) { RECT i = r; InflateRect(&i, -(int)(4 * s), -(int)(4 * s)); canvas.box(i, m.lit, 72, (int)(10 * s)); } canvas.text(r, t, size, 400, on ? ON_MARK : INK, DT_CENTER | DT_VCENTER | DT_SINGLELINE); return; }
    canvas.box(r, on ? MARK : KEY, 255, (int)(6 * s)); canvas.text(r, t, size, on ? 600 : 400, on ? ON_MARK : INK, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
// Paints everything that is to be seen into the canvas, which is as large as the window. Only what was painted goes to the graphics card: `used`
static skip::Sign skipping;                                          // what is to be seen of skip.h
static RECT paint(u32 w, u32 h, const std::vector<Notice>& notes, const trophies::Card* beside) {   // ui held
    float s = std::max(0.4f, std::min((float)w / 1280, (float)h / 720)); auto z = [&](float x) { return (int)lroundf(x * s); }; canvas.size(w, h); spots.clear(); RECT used{};
    if (beside) { const float f = std::min((float)w / 1280, (float)h / 720); const RECT r = trophies::beside_place(((float)w - 1280 * f) / 2, ((float)h - 720 * f) / 2, f, beside->narrow); trophies::draw_beside(canvas, *beside, wide(menus::upper(beside->name)), wide(beside->head), r, f, INK); used = r; }
    if (shown) {
        const auto* game_look = from_game.load(); const auto caps = [&](std::wstring v) { if (game_look && !v.empty()) CharUpperBuffW(v.data(), (DWORD)v.size()); return v; }; const std::wstring t = caps(wide(dialog.text)); int pw = std::min(z(dialog.typing ? 780.0f : 740.0f), (int)w - z(20)), in = z(32), tw = pw - 2 * in, big = z(24), small_ = z(16), th = t.empty() ? 0 : canvas.height(t, tw, big, 400), y, ph = in + th + in; const int bh = z(44), kh = z(46);
        std::wstring hint = dialog.buttons == Buttons::NONE ? dialog.can_cancel ? sign(input::CIRCLE, "Esc") + L": " + word("cancel") : L"" : dialog.typing ? word("Type, or choose letters with the controller.") + L"  " + sign(input::START, "Enter") + L": " + word("done") + L"   " + sign(input::CIRCLE, "Esc") + L": " + word("cancel") : dialog.buttons == Buttons::YES_NO ? sign(input::CROSS, "Enter") + L": " + word("choose") + L"   " + sign(input::CIRCLE, "Esc") + L": " + word("back") : sign(input::CROSS, "Enter") + L": OK";
        if (dialog.typing) ph += z(46) + z(14) + 5 * kh + z(10); else if (dialog.buttons != Buttons::NONE) ph += bh + z(8); ph += (int)dialog.bars.size() * z(54); if (!hint.empty()) ph += z(26);
        RECT p{ ((int)w - pw) / 2, std::max(0, ((int)h - ph) / 2), 0, 0 }; p.right = p.left + pw; p.bottom = std::min((int)h, (int)p.top + ph); used = p; RECT whole = p;
        if (game_look) { const auto& m = tmx::look::messages(); canvas.box(p, m.inside, 255, z(4)); canvas.glow(p, m.glow, 130); canvas.frame(game_look->images[(size_t)m.box.picture], m.box, p, s); const float k = m.box.grain * s; whole = canvas.inside({ p.left - (LONG)ceilf((float)m.box.out[0] * k) - 1, p.top - (LONG)ceilf((float)m.box.out[1] * k) - 1, p.right + (LONG)ceilf((float)m.box.out[2] * k) + 1, p.bottom + (LONG)ceilf((float)m.box.out[3] * k) + 1 }); }
        else { canvas.box(p, 0, 255, z(12)); InflateRect(&p, -std::max(1, z(1)), -std::max(1, z(1))); canvas.box(p, PAPER, 255, z(11)); RECT stripe{ p.left, p.top + z(12), p.left + z(5), p.bottom - z(12) }; canvas.box(stripe, dialog.error ? 0xE0A020 : MARK, 255); }
        const int x = used.left + in; y = used.top + in; if (th) canvas.text({ x, y, x + tw, y + th }, t, big, 400, INK, DT_WORDBREAK | DT_EDITCONTROL | (dialog.typing ? DT_LEFT : DT_CENTER)); y += th + in;
        if (dialog.typing) {
            RECT f{ x, y, x + tw, y + z(46) }; canvas.box(f, 0x050608, 255, z(6)); std::wstring v(typed.begin(), typed.end()); int size = z(24), room = tw - z(28); while (!v.empty() && canvas.width(v, size, 400) > room) v.erase(v.begin()); RECT q{ x + z(12), y, x + tw - z(8), y + z(46) }; canvas.text(q, v, size, 400, INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE); int cx = q.left + canvas.width(v, size, 400) + z(2);
            canvas.box({ cx, y + z(9), cx + std::max(1, z(2)), y + z(37) }, INK, 255); if (dialog.limit) canvas.text({ x, y + z(46), x + tw, y + z(46) + z(14) }, std::to_wstring(typed.size()) + L" of " + std::to_wstring(dialog.limit), z(11), 400, DIM, DT_RIGHT | DT_SINGLELINE); y += z(46) + z(14); int gap = std::max(1, z(3));
            for (int r = 0; r < 4; r++) for (int c = 0; c < 10; c++) { RECT k{ x + tw * c / 10 + gap, y + r * kh + gap, x + tw * (c + 1) / 10 - gap, y + (r + 1) * kh - gap }; button(k, std::wstring(1, (wchar_t)kRows[shift][r][c]), row == r && column == c, s, z(20)); spots.push_back({ k, (Act)(LETTER + r * 10 + c) }); }
            const std::wstring kNames[4] = { L"Shift", word("Space"), word("Delete"), word("Done") }; for (int c = 0; c < 4; c++) { RECT k{ x + tw * c / 4 + gap, y + 4 * kh + gap, x + tw * (c + 1) / 4 - gap, y + 5 * kh - gap }; button(k, kNames[c], row == 4 && column * 4 / 10 == c, s, z(18)); spots.push_back({ k, kLast[c] }); } y += 5 * kh + z(10);
        } else if (dialog.buttons != Buttons::NONE) {
            bool two = dialog.buttons == Buttons::YES_NO; int bw = z(150), gap = z(20), bx = used.left + (pw - (two ? 2 * bw + gap : bw)) / 2; RECT k{ bx, y, bx + bw, y + bh }; button(k, caps(two ? word("Yes") : L"OK"), !column, s, z(20)); spots.push_back({ k, YES }); if (two) { OffsetRect(&k, bw + gap, 0); button(k, caps(word("No")), column != 0, s, z(20)); spots.push_back({ k, NO }); } y += bh + z(8);
        }
        for (size_t i = 0; i < dialog.bars.size(); i++, y += z(54)) { u32 n = i < dialog.percent.size() ? dialog.percent[i] : 0; canvas.text({ x, y, x + tw, y + z(24) }, wide(dialog.bars[i]), small_, 400, DIM, DT_LEFT | DT_SINGLELINE); canvas.text({ x, y, x + tw, y + z(24) }, std::to_wstring(n) + L" %", small_, 400, DIM, DT_RIGHT | DT_SINGLELINE); RECT k{ x, y + z(28), x + tw, y + z(38) }; canvas.box(k, KEY, 255, z(5)); k.right = k.left + (int)((s64)tw * n / 100); if (k.right > k.left) canvas.box(k, MARK, 255, z(5)); }
        if (!hint.empty()) canvas.text({ x - z(20), y, x + tw + z(20), y + z(22) }, caps(hint), z(14), 400, DIM, DT_CENTER | DT_SINGLELINE);
        canvas.px[0] = 0x78000000; used = whole;                      // the game's picture goes darker
    }
    int y = z(20); auto note = [&](const std::string& text, u32 colour) {
        std::wstring t = wide(text); int size = z(20), bh = z(48), dot = colour ? z(30) : 0, bw = std::min(canvas.width(t, size, 400) + z(36) + dot, (int)w - z(20)); RECT r{ (int)w - bw - z(20), y, (int)w - z(20), y + bh }; r.left = std::max<LONG>(r.left, 0); canvas.box(r, PAPER, 225, z(10)); if (dot) canvas.box({ r.left + z(16), y + z(15), r.left + z(34), y + z(33) }, colour, 255, z(9));
        canvas.text({ r.left + z(18) + dot, y, r.right - z(12), y + bh }, t, size, 400, INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); UnionRect(&used, &used, &r); y += bh + z(8); };
    if (closing) note(menus::tr("The game is ending"), 0); for (auto& n : notes) if (!n.card) note(n.text, n.colour); else {
        const auto part = trophies::game::first_view(); const float f = part.wide < 0.7f ? s * 0.7f : part.wide < 1 ? s * 0.8f : s; auto q = [&](float x) { return (int)lroundf(x * f); }; const int right = (int)lroundf((float)w * part.right) - q(trophies::kCardMargin), bw = std::min(q(trophies::kCardWide), right - z(4)), bh = q(trophies::kCardHigh), at = y + (int)lroundf((float)h * part.top);
        const RECT r{ right - bw, at, right, at + bh }; trophies::draw_card(canvas, *n.card, wide(menus::upper(n.card->head)), wide(menus::upper(n.card->name)), wide(n.card->detail), r, f, INK, 0xFFCDC4B8); UnionRect(&used, &used, &r); y += bh + z(8); }
    if (skipping.how != skip::How::NOTHING && !shown) { const RECT r = skip_sign(skipping, w, h, s); UnionRect(&used, &used, &r); } return used;
}
static bool cover(u32 w, u32 h, gpu::Cover& out) {
    static u32 set; if (u32 n = (u32)buttons_shown() * 64 + (u32)input::pictures() * 8 + (u32)menus::language(); n != set) { set = n; own_changes++; }       // the names of the buttons and the words follow at once
    static std::shared_ptr<const trophies::Card> seen_beside; const auto beside = menus::trophy_beside(seconds()); static u32 seen_w, seen_h, seen; static size_t seen_notes; static bool any, seen_closing; static std::vector<u32> cut; static u64 number; static RECT r; Lock l(ui); look_at_dialogs(); pads_for_dialogs(); look_at_dialogs(); std::vector<Notice> notes = notices_now(); if (w < 40 || h < 40) return false; if (const skip::Sign k = skip::sign(); !(k == skipping)) { skipping = k; own_changes++; }
    if (w != seen_w || h != seen_h || seen != own_changes || notes.size() != seen_notes || closing != seen_closing || beside != seen_beside) {
        seen_w = w; seen_h = h; seen = own_changes; seen_notes = notes.size(); seen_closing = closing; seen_beside = beside; any = beside || shown || !notes.empty() || closing || skipping.how != skip::How::NOTHING; if (any) {
            r = paint(w, h, notes, beside.get()); u32 cw = (u32)(r.right - r.left), ch = (u32)(r.bottom - r.top); cut.assign((size_t)cw * (ch + 1), 0); cut[0] = canvas.px[0]; for (u32 y = 0; y < ch; y++) memcpy(&cut[(size_t)(y + 1) * cw], &canvas.px[(size_t)(r.top + y) * w + r.left], cw * 4); number++; place = { 0, 0 }; }   // the first row is for the first pixel
    }
    int aside = 0; if (any && !shown && !beside && notes.size() == 1 && notes[0].card) if (const u64 now = micros(), end = notes[0].until; end > now) aside = (int)lroundf(trophies::card_away(end - now) * (float)((LONG)w - r.left));      // it slides in and out; the picture itself stays as it was painted
    if (any) out = { cut.data(), (u32)(r.right - r.left), (u32)(r.bottom - r.top) + 1, r.left + aside, r.top, number }; return any;
}

// ---- closing the window: the game is told as the console would, and gets a moment to end by itself. A saved game that is being written is always finished
static u64 since;                                                     // when the window was closed, 0: it is not
static bool may_close() {
    u64 now = micros(); if (!since) { since = now; log("the window is closed: the game is asked to end"); closing = true; dialogs_give_up = true; system_event(EVENT_EXIT_GAME, 0); } u64 t = now - since; if (saves_running() && t < 20000000) return false; return t > 2000000;
}
void settings_wrong(const std::string& what) { notice("settings.ini, " + what); }
void player_start(bool window) {
    if (!window) return;
#ifdef TMX_LOOK_PICTURES
    if (!getenv("TMX_LOOK_DRAWN")) std::thread([] {                   // a moment of its own thread at the start; the messages are drawn by us until it is there. TMX_LOOK_DRAWN: for tests, as if the copy were not there
        auto* g = new tmx::look::FromGame(tmx::look::from_game({}, wide(paths.user), wide(paths.disc))); DWORD n = 0; if (!g->there()) { log("the look of the messages: drawn, the pictures of the player's copy cannot be read"); delete g; return; }
        if (g->font.empty() || !AddFontMemResourceEx(g->font.data(), (DWORD)g->font.size(), nullptr, &n) || !n) g->face.clear(); log("the look of the messages: %u pictures from the player's copy, %s letters", (unsigned)g->images.size(), g->face.empty() ? "our" : "the game's"); { std::vector<tmx::ui::overlay::PanelImage> p; for (auto& i : g->images) { tmx::ui::overlay::PanelImage x; x.width = i.width; x.height = i.height; x.px.assign(i.px.begin(), i.px.end()); p.push_back(std::move(x)); } tmx::ui::overlay::panel_look(std::move(p), g->font); }      // and a page of ours over a running game gets them too
        Lock l(ui); from_game = g; own_changes++; }).detach();
#endif
    since = 0; closing = false; gpu::window_hooks = { message, cover, may_close }; pad_host.key = key_state; pad_host.in_front = in_front; input::host.leads = [](bool) { if (HWND h = gpu::window()) PostMessageW(h, kPointer, 0, 0); }; player_decides = !getenv("TMX_YES");
}
}
