#include "screen.h"
#include "art.h"
#include "resources.h"
#include "../overlay/cursor.h"
#include <rex/ui/fonts_inter.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <dwmapi.h>
#include <windowsx.h>
#include <SDL3/SDL.h>
#pragma comment(lib, "dwmapi.lib")
namespace tmx::ui {
Screen::Screen() {
    IMGUI_CHECKVERSION(); context = ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_HasGamepad; io.BackendPlatformName = "tmx"; io.BackendRendererName = "tmx processor"; io.ConfigNavMoveSetMousePos = false; io.MouseDrawCursor = false; ImGui::StyleColorsDark();
    ImFontConfig c; c.OversampleH = 2; fonts.ui = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 19, &c); fonts.strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 19, &c);
    static std::string title; if (title.empty()) title = resource(ID_FONT_TITLE); if (!title.empty()) { ImFontConfig d; d.FontDataOwnedByAtlas = false; d.OversampleH = 2; fonts.display = io.Fonts->AddFontFromMemoryTTF(title.data(), (int)title.size(), 26, &d); } if (!fonts.display) fonts.display = fonts.strong;
}
Screen::~Screen() { ImGui::SetCurrentContext(context); drop_textures(); ImGui::DestroyContext(context); }
void Screen::frame(int w, int h, float dt, const std::function<void()>& page) {
    ImGui::SetCurrentContext(context); if (picture.width != w || picture.height != h) picture = Picture(w, h, 0xFF000000); auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = std::max(dt, 0.0001f);
    ImGui::NewFrame(); page(); ImGui::Render(); ImDrawData* d = ImGui::GetDrawData(); serve_textures(d); draw(d, picture);
}
static ImGuiKey key_of(WPARAM k, LPARAM l) {
    bool ext = l >> 24 & 1; if (k >= 'A' && k <= 'Z') return (ImGuiKey)(ImGuiKey_A + (k - 'A')); if (k >= '0' && k <= '9') return (ImGuiKey)(ImGuiKey_0 + (k - '0'));
    switch (k) { case VK_TAB: return ImGuiKey_Tab; case VK_LEFT: return ImGuiKey_LeftArrow; case VK_RIGHT: return ImGuiKey_RightArrow; case VK_UP: return ImGuiKey_UpArrow; case VK_DOWN: return ImGuiKey_DownArrow; case VK_PRIOR: return ImGuiKey_PageUp; case VK_NEXT: return ImGuiKey_PageDown; case VK_HOME: return ImGuiKey_Home; case VK_END: return ImGuiKey_End; case VK_DELETE: return ImGuiKey_Delete; case VK_BACK: return ImGuiKey_Backspace; case VK_SPACE: return ImGuiKey_Space; case VK_RETURN: return ext ? ImGuiKey_KeypadEnter : ImGuiKey_Enter; case VK_ESCAPE: return ImGuiKey_Escape; case VK_SHIFT: return ImGuiKey_LeftShift; case VK_CONTROL: return ImGuiKey_LeftCtrl; case VK_MENU: return ImGuiKey_LeftAlt; } return ImGuiKey_None;
}
bool Screen::message(HWND w, UINT m, WPARAM a, LPARAM l) {
    ImGui::SetCurrentContext(context); auto& io = ImGui::GetIO(); auto button = [&](int b, bool down) { io.AddMouseSourceEvent(ImGuiMouseSource_Mouse); io.AddMousePosEvent((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); io.AddMouseButtonEvent(b, down); if (w && down) SetCapture(w); else if (w && GetCapture() == w) ReleaseCapture(); return true; };
    switch (m) {
    case WM_MOUSEMOVE: io.AddMousePosEvent((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)); return true;
    case WM_MOUSELEAVE: io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); return true;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: return button(0, true); case WM_LBUTTONUP: return button(0, false); case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: return button(1, true); case WM_RBUTTONUP: return button(1, false); case WM_MBUTTONDOWN: return button(2, true); case WM_MBUTTONUP: return button(2, false);
    case WM_MOUSEWHEEL: io.AddMouseWheelEvent(0, (float)GET_WHEEL_DELTA_WPARAM(a) / WHEEL_DELTA); return true;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP: { bool down = m == WM_KEYDOWN || m == WM_SYSKEYDOWN; if (ImGuiKey k = key_of(a, l); k != ImGuiKey_None) { if (a == VK_SHIFT) io.AddKeyEvent(ImGuiMod_Shift, down); if (a == VK_CONTROL) io.AddKeyEvent(ImGuiMod_Ctrl, down); io.AddKeyEvent(k, down); return true; } return false; }
    case WM_SETFOCUS: io.AddFocusEvent(true); return true; case WM_KILLFOCUS: io.AddFocusEvent(false); return true;
    } return false;
}
void Screen::feed(const PadState& p) {
    ImGui::SetCurrentContext(context); auto& io = ImGui::GetIO(); auto k = [&](ImGuiKey key, bool now, bool was) { if (now != was) io.AddKeyEvent(key, now); };
    k(ImGuiKey_GamepadFaceDown, p.confirm, fed.confirm); k(ImGuiKey_GamepadFaceRight, p.back, fed.back); k(ImGuiKey_GamepadDpadUp, p.up, fed.up); k(ImGuiKey_GamepadDpadDown, p.down, fed.down); k(ImGuiKey_GamepadDpadLeft, p.left, fed.left); k(ImGuiKey_GamepadDpadRight, p.right, fed.right); k(ImGuiKey_GamepadStart, p.start, fed.start);      // west and the shoulders stay out: ImGui has uses of its own for them that a player would not expect
    auto axis = [&](ImGuiKey lo, ImGuiKey hi, float v, float old) { auto one = [&](ImGuiKey key, float now, float was) { now = std::max(0.0f, now); was = std::max(0.0f, was); if (now != was) io.AddKeyAnalogEvent(key, now > 0.5f, now); }; one(lo, -v, -old); one(hi, v, old); }; axis(ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight, p.x, fed.x); axis(ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown, p.y, fed.y); fed = pad = p;
}
// ---- controllers
struct Pads::Impl { std::vector<SDL_Gamepad*> open; SDL_JoystickID last = 0; PadState state; bool ok = false; };
Pads::Pads() : in(std::make_unique<Impl>()) { SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0"); SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1"); SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER, "1"); in->ok = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    // the same list of controllers as the game's (runtime/src/input_devices.cpp): beside the program
    wchar_t p[1024]; DWORD n = GetModuleFileNameW(nullptr, p, 1024); while (n && p[n - 1] != L'\\') n--; std::string f = narrow(std::wstring(p, n) + L"gamecontrollerdb.txt"); if (in->ok) added = SDL_AddGamepadMappingsFromFile(f.c_str()); }
Pads::~Pads() { for (auto* g : in->open) SDL_CloseGamepad(g); if (in->ok) SDL_QuitSubSystem(SDL_INIT_GAMEPAD); }
void Pads::shake() { for (auto* g : in->open) if (SDL_GetGamepadID(g) == in->last || in->open.size() == 1) SDL_RumbleGamepad(g, 0xC000, 0xC000, 400); }
bool Pads::look(PadState& out) {
    if (!in->ok) return false; SDL_UpdateGamepads(); SDL_Event e; bool list = false; while (SDL_PollEvent(&e)) { if (e.type == SDL_EVENT_GAMEPAD_ADDED) { if (auto* g = SDL_OpenGamepad(e.gdevice.which)) { in->open.push_back(g); list = true; } } if (e.type == SDL_EVENT_GAMEPAD_REMOVED) std::erase_if(in->open, [&](SDL_Gamepad* g) { if (SDL_GetGamepadID(g) != e.gdevice.which) return false; SDL_CloseGamepad(g); return list = true; }); if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) in->last = e.gbutton.which; }
    PadState s; bool foreground = GetActiveWindow() != nullptr; auto family = [](SDL_Gamepad* g) { switch (SDL_GetGamepadType(g)) { case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return Family::playstation; case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return Family::nintendo; default: return Family::xbox; } };
    for (auto* g : in->open) { const char* n = SDL_GetGamepadName(g); if (!s.names.empty()) s.names += ", "; s.names += n ? n : "Controller"; const bool swap = letters && family(g) == Family::nintendo; if (SDL_GetGamepadID(g) == in->last || !s.there) { s.family = family(g); s.swap = swap; } s.there = true; if (!foreground) continue;
        auto b = [&](SDL_GamepadButton x) { return SDL_GetGamepadButton(g, x); }; s.confirm |= b(swap ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH); s.back |= b(swap ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST); s.west |= b(swap ? SDL_GAMEPAD_BUTTON_NORTH : SDL_GAMEPAD_BUTTON_WEST); s.north |= b(swap ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_NORTH); s.up |= b(SDL_GAMEPAD_BUTTON_DPAD_UP); s.down |= b(SDL_GAMEPAD_BUTTON_DPAD_DOWN); s.left |= b(SDL_GAMEPAD_BUTTON_DPAD_LEFT); s.right |= b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); s.start |= b(SDL_GAMEPAD_BUTTON_START); s.l1 |= b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); s.r1 |= b(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        auto a = [&](SDL_GamepadAxis x) { float v = SDL_GetGamepadAxis(g, x) / 32767.0f; return std::abs(v) < 0.35f ? 0 : std::round(v * 8) / 8; }; if (float x = a(SDL_GAMEPAD_AXIS_LEFTX)) s.x = x; if (float y = a(SDL_GAMEPAD_AXIS_LEFTY)) s.y = y; }
    auto same = [&](const PadState& a, const PadState& b) { return a.there == b.there && a.family == b.family && a.swap == b.swap && a.names == b.names && a.confirm == b.confirm && a.back == b.back && a.west == b.west && a.north == b.north && a.up == b.up && a.down == b.down && a.left == b.left && a.right == b.right && a.start == b.start && a.l1 == b.l1 && a.r1 == b.r1 && a.x == b.x && a.y == b.y; }; bool changed = list || !same(s, in->state); in->state = out = s; return changed;
}
// ---- the window
static struct Shown { Screen* s = nullptr; Launcher* l = nullptr; HWND w = nullptr; const std::function<void()>* closing = nullptr; bool dirty = true, closed = false, moving = false, tracked = false; UINT dpi = 96; ULONGLONG last = 0; } now;
HWND launcher_window() { return now.w; }
// ---- its size. The page is drawn from the window's height, so it fits into every window; only the window itself must not be bigger than the screen without the taskbar
PretendedScreen pretended; static RECT room_at(HMONITOR m) { MONITORINFO i{ sizeof i }; GetMonitorInfoW(m, &i); return pretended.height ? RECT{ 0, 0, pretended.width, pretended.height } : i.rcWork; }
POINT smallest_window(UINT dpi, const RECT& room) { RECT r{ 0, 0, MulDiv(760, dpi, 96), MulDiv(620, dpi, 96) }; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi); return { std::min(r.right - r.left, room.right - room.left), std::min(r.bottom - r.top, room.bottom - room.top) }; }
static void paint(HWND w, HDC dc) {
    RECT r; GetClientRect(w, &r); int cw = r.right, ch = r.bottom; if (cw < 8 || ch < 8) return; LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); static LARGE_INTEGER before = t; float dt = std::clamp((float)(t.QuadPart - before.QuadPart) / f.QuadPart, 0.0005f, 0.05f); before = t; if (now.s->picture.width != cw || now.s->picture.height != ch) art_forget();
    now.s->frame(cw, ch, dt, [&] { now.l->draw(now.s->fonts, now.s->pad); }); BITMAPINFO b{}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), cw, -ch, 1, 32, BI_RGB }; SetDIBitsToDevice(dc, 0, 0, cw, ch, 0, 0, 0, ch, now.s->picture.px.data(), &b, DIB_RGB_COLORS);
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM l) {
    if (!now.s) return DefWindowProcW(w, m, a, l);
    if (now.l->capturing()) { int vk = 0; if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) { vk = (int)a; UINT scan = l >> 16 & 0xFF; bool ext = l >> 24 & 1; if (vk == VK_SHIFT) vk = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX); if (vk == VK_CONTROL) vk = ext ? VK_RCONTROL : VK_LCONTROL; if (vk == VK_MENU) vk = ext ? VK_RMENU : VK_LMENU; } else if (m == WM_LBUTTONDOWN) vk = VK_LBUTTON; else if (m == WM_RBUTTONDOWN) vk = VK_RBUTTON; else if (m == WM_MBUTTONDOWN) vk = VK_MBUTTON; else if (m == WM_XBUTTONDOWN) vk = HIWORD(a) == 1 ? VK_XBUTTON1 : VK_XBUTTON2; if (vk) { now.l->key(vk); now.dirty = true; return 0; } }
    if (now.s->message(w, m, a, l)) now.dirty = true;
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT p; HDC dc = BeginPaint(w, &p); paint(w, dc); EndPaint(w, &p); return 0; } case WM_ERASEBKGND: return 1;
    case WM_SIZE: now.dirty = true; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_DPICHANGED: { now.dpi = HIWORD(a); RECT r = *(RECT*)l, a = room_at(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST)); LONG x = std::min(r.right - r.left, a.right - a.left), y = std::min(r.bottom - r.top, a.bottom - a.top); SetWindowPos(w, nullptr, std::clamp(r.left, a.left, a.right - x), std::clamp(r.top, a.top, a.bottom - y), x, y, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = smallest_window(now.dpi, room_at(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST))); return 0;
    case WM_MOUSEMOVE: if (!now.tracked) { TRACKMOUSEEVENT t{ sizeof t, TME_LEAVE, w, 0 }; now.tracked = TrackMouseEvent(&t); } return 0; case WM_MOUSELEAVE: now.tracked = false; return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { RECT r; GetClientRect(w, &r); SetCursor(menu_cursor(rex::ui::MenuCursorHeight((uint32_t)std::max(r.bottom, 600L), 1), GetKeyState(VK_LBUTTON) < 0)); return TRUE; } break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: PostMessageW(w, WM_SETCURSOR, (WPARAM)w, HTCLIENT); return 0; case WM_SYSKEYDOWN: if (a != VK_F4) return 0; break; case WM_SYSCOMMAND: if ((a & 0xFFF0) == SC_KEYMENU) return 0; break;      // Alt alone would open a menu that is not there
    case WM_CLOSE: now.l->close(false); now.dirty = true; return 0; case WM_ENDSESSION: if (a && *now.closing) (*now.closing)(); return 0;
    } return DefWindowProcW(w, m, a, l);
}
bool show_window(Screen& s, Launcher& l, const std::function<bool()>& done, const std::function<void()>& closing, WindowOptions o) {
    HINSTANCE me = GetModuleHandleW(nullptr); WNDCLASSEXW c{ sizeof c }; c.lpfnWndProc = proc; c.hInstance = me; c.lpszClassName = L"TwistedMetalLauncher"; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.style = CS_HREDRAW | CS_VREDRAW; c.hIcon = (HICON)LoadImageW(me, MAKEINTRESOURCEW(ID_ICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE); RegisterClassExW(&c);
    now = {}; now.s = &s; now.l = &l; now.closing = &closing; POINT p; GetCursorPos(&p); HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY); HMODULE sh = LoadLibraryW(L"shcore.dll"); if (auto f = (HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*))GetProcAddress(sh, "GetDpiForMonitor")) { UINT x = 96, y = 96; f(m, 0, &x, &y); now.dpi = x; } if (pretended.dpi) now.dpi = pretended.dpi;
    RECT area = room_at(m), r{ 0, 0, MulDiv(o.width, now.dpi, 96), MulDiv(o.height, now.dpi, 96) }; DWORD style = WS_OVERLAPPEDWINDOW; AdjustWindowRectExForDpi(&r, style, FALSE, 0, now.dpi); int w = std::min<int>(r.right - r.left, area.right - area.left), h = std::min<int>(r.bottom - r.top, area.bottom - area.top), x = area.left + (area.right - area.left - w) / 2, y = area.top + (area.bottom - area.top - h) / 2; if (!o.shown) x = y = -20000;
    now.w = CreateWindowExW(o.shown ? 0 : WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c.lpszClassName, widen(l.state().title).c_str(), style, x, y, w, h, nullptr, nullptr, me, nullptr); if (!now.w) return true; BOOL dark = TRUE; DwmSetWindowAttribute(now.w, 20, &dark, sizeof dark); COLORREF cap = RGB(12, 9, 9); DwmSetWindowAttribute(now.w, 35, &cap, sizeof cap);
    { HDC dc = GetDC(now.w); paint(now.w, dc); ReleaseDC(now.w, dc); } ShowWindow(now.w, o.shown ? SW_SHOW : SW_SHOWNOACTIVATE); if (o.shown) SetForegroundWindow(now.w); Pads pads; bool end = false;        // the first picture is ready before the window appears: no white flash
    while (!end) {
        MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { if (msg.message == WM_QUIT) { end = true; break; } TranslateMessage(&msg); DispatchMessageW(&msg); } PadState ps; pads.letters = l.by_label(); if (pads.look(ps)) { s.feed(ps); now.dirty = true; } if (done()) break;
        static ULONGLONG slow = 0; ULONGLONG t = GetTickCount64(); bool visible = !IsIconic(now.w); if (visible && (now.dirty || l.animating() || t - slow > 500 || ps.up || ps.down || ps.left || ps.right || ps.x || ps.y)) { now.dirty = l.animating(); static int settle = 0; if (!now.dirty) { if (++settle < 3) now.dirty = true; else settle = 0; } slow = t; HDC dc = GetDC(now.w); paint(now.w, dc); ReleaseDC(now.w, dc); if (now.dirty) DwmFlush(); continue; }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, visible && GetForegroundWindow() == now.w ? 12 : 100, QS_ALLINPUT);           // asleep until something happens
    }
    HWND win = now.w; now.s = nullptr; now.w = nullptr; DestroyWindow(win); return !end;
}
}
