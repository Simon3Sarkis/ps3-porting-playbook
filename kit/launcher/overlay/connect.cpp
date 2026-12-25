// Puts the menu over the game and the performance overlay (overlay.h) into the runtime. Belongs to the program (tmx.exe), needs window.h, pads.h and dialogs.h of runtime/src; with TMX_INPUT_LAYER=1 also input.h.
// F1 opens and closes the menu, F2 changes the performance overlay. TMX_MENU=20,30 opens it 20 seconds after the start and closes it after 30, TMX_MENU=20,30,quit (or restart, or setup) leaves the game from the open menu, all for tests. It is good for one time: the game that starts next does not get it, or it would start itself again for ever.
// TMX_STAGE_SHOT=FOLDER (program.cpp) also gets the questions that lie over the game, asked_000.png ..: TMX_SHOT only has the game's own picture.
#include "window.h"
#include "dialogs.h"
#include "pads.h"
#if TMX_INPUT_LAYER
#include "input.h"
#endif
#include "overlay.h"
#include "game.h"
#include "gpu.h"
#include "../src/pointer.h"
#include <rex/ui/menu_cursor.h>
#include <windowsx.h>
#include "../src/pc_settings.h"
#include "../src/raster.h"
namespace tmx::rt {
void system_event(u64 status, u64 param); void overlay_start(bool window); extern std::atomic<bool> sound_quiet;
static gpu::WindowHooks theirs; static std::atomic<HWND> window; static std::atomic<bool> asking, held; namespace ov = ui::overlay;      // theirs: the messages of the console's system (player.cpp); asking: one of them wants an answer
// The window's X, Alt+F4 and Windows itself. In the middle of a match the player is asked once, because it is lost; asking again closes. A saved game that is being written is always finished (player.cpp)
static std::atomic<bool> sure, question; static pc::Leave after = pc::Leave::quit; static bool in_a_match() { return somebody_in_match(); }
static bool ask_first(HWND h) {
    if (sure || question.exchange(true) || !player_decides || !in_a_match()) return false; CloseHandle(CreateThread(nullptr, 0, [](void* h) -> DWORD { Dialog d; d.text = "Leave " + game_file().title + "?" + (game_file().lost_by_leaving.empty() ? "" : "\n" + game_file().lost_by_leaving); d.buttons = Buttons::YES_NO; d.cursor_on_no = true; log("the window is to be closed in a match: the player is asked"); if (dialog_ask(d) == Answer::YES) { sure = true; PostMessageW((HWND)h, WM_CLOSE, 0, 0); } else log("the player stays"); question = false; return 0; }, h, 0, nullptr)); return true;
}
static constexpr UINT kTakeOver = WM_APP + 77;                        // the window was there before the game: what its messages said until now
static void own_pointer(HWND h, UINT m, LPARAM b) {                   // where the port shows Windows' arrow, the game's menus have the port's own pointer
    if (!(m == WM_SETCURSOR && LOWORD(b) == HTCLIENT) && m != WM_TIMER) return; if (GetCursor() != LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW)) return; RECT c; POINT p; if (!GetClientRect(h, &c)) return; if (m == WM_TIMER && !(GetCursorPos(&p) && WindowFromPoint(p) == h && ScreenToClient(h, &p) && PtInRect(&c, p))) return;
    SetCursor(ui::menu_cursor(rex::ui::MenuCursorHeight((uint32_t)std::max(c.bottom, 600L), 1), GetKeyState(VK_LBUTTON) < 0));
}
static bool message(HWND h, UINT m, WPARAM a, LPARAM b, LRESULT& r) {
    if (m == WM_CLOSE) { if (ask_first(h)) { r = 0; return true; } sound_quiet = true; }      // the window is gone at once, so the sound is too
    if (m == WM_QUERYENDSESSION) { r = TRUE; return true; } if (m == WM_ENDSESSION && a) { r = 0; for (int i = 0; i < 40 && saves_running(); i++) Sleep(100); finish(0, "Windows is being shut down or the user logs off"); }
    if (m == kTakeOver) { r = 0; LRESULT x; if (theirs.message) { theirs.message(h, WM_CREATE, 0, 0, x); if (GetForegroundWindow() == h) theirs.message(h, WM_ACTIVATE, WA_ACTIVE, 0, x); } return true; }
    window = h; if (m == WM_CREATE) for (int big : { 0, 1 }) if (HANDLE i = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON), GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_SHARED)) PostMessageW(h, WM_SETICON, big, (LPARAM)i);       // the port's own icon
    if (!asking && ov::message(h, m, a, b, r)) return true; bool done = theirs.message && theirs.message(h, m, a, b, r); own_pointer(h, m, b); return done;
}
static void picture_of(const gpu::Cover& t) {                         // on black where the game shows through
    static const char* folder = getenv("TMX_STAGE_SHOT"); static u64 last = ~0ull; static int n; if (!folder || t.number == last || n > 20) return; last = t.number; ui::Picture p; p.width = (int)t.width; p.height = (int)t.height; p.px.assign(t.pixels, t.pixels + (size_t)t.width * t.height); for (auto& x : p.px) x |= 0xFF000000;
    std::string f = folder; char b[32]; snprintf(b, sizeof b, "/asked_%03d.png", n++); f += b; std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), w.data(), (int)w.size()); ui::save_png(w, p);
}
static bool cover(u32 w, u32 h, gpu::Cover& out) {
    gpu::Cover t; bool has = theirs.cover && theirs.cover(w, h, t) && t.pixels; asking = has && t.pixels[0] >> 24; if (asking) picture_of(t); ov::View a{ t.pixels, t.width, t.height, t.x, t.y, t.number }, both; bool ours = ov::cover(w, h, both);       // it darkens the picture only for a question
    if (has && ours) ours = ov::over(a, both); else if (has) both = a; static bool seen; if (ours != seen) { seen = ours; log(ours ? "the port's own picture of %u x %u lies over the game" : "nothing of the port lies over the game any more", both.width, both.height); } if (!has && !ours) return false; out = { both.pixels, both.width, both.height, both.x, both.y, both.number }; if (has && ours) out.number |= 1ull << 63; else if (ours) out.number |= 1ull << 62; return true;      // three kinds of pictures, three kinds of numbers
}
void overlay_start(bool on) {                                         // after player_start and settings_load
    if (!on) return; ov::Host h; { std::string f = paths.user + "/settings.ini"; h.settings_file.resize((size_t)MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), nullptr, 0)); MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), h.settings_file.data(), (int)h.settings_file.size()); } if (!pc::started()) pc::start(h.settings_file);      // the developer's own build has no app.cpp that did it
    h.pads = [](rex::ui::PauseMenuPad& p) { p = ov::pad_from_bits(pads_held()); return true; }; h.covered = [] { return asking.load(); };
    h.opened = [](bool open) { pads_take(open); held = sound_quiet = open; system_event(open ? 0x131 : 0x132, 0); log("the menu is %s", open ? "open" : "closed"); };      // CELL_SYSUTIL_SYSTEM_MENU_OPEN and _CLOSE, as when the PS button is pressed on the console. The game takes notice but plays on, so it is also held at its next picture
    h.quit = [] { pc::quit(); }; h.before_open = [] { pc::save(); }; h.refresh = [] { DEVMODEW d{}; d.dmSize = sizeof d; MONITORINFOEXW m{}; m.cbSize = sizeof m; return GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &m) && EnumDisplaySettingsW(m.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmDisplayFrequency > 1 ? (double)d.dmDisplayFrequency : 60.0; };
#if TMX_INPUT_LAYER
    h.family = [](bool& by_label) { by_label = input::get("nintendo_labels") == "on"; switch (input::pictures()) { case input::PLAYSTATION: return ui::Family(1); case input::XBOX: return ui::Family(2); case input::NINTENDO: return ui::Family(3); default: return ui::Family(0); } };
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "controls" || part == "keys") if (!input::set((part == "keys" ? "key." : "") + name, v)) log("the option %s cannot be \"%s\"", name.c_str(), v.c_str()); });
#endif
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part != "picture") return; if (name == "resolution") gpu::picture_size(gpu::lines_of(v.c_str()), 0); else if (name == "scale") gpu::picture_size(~0u, (float)atof(v.c_str())); else if (game.option) game.option(name, v); });
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "picture" && name == "overlay") ov::performance(v == "advanced" ? 2 : v == "basic"); }); h.changed = [](const ui::Option& o, const std::string& v) { o.is_key ? pc::set_keys(o.key, v) : pc::set_value(o.key, v); };      // the menu over the game has a copy of its own of the settings
    pc::on_leave([](pc::Leave l) { if (l == pc::Leave::setup && !pc::can_set_up()) { log("the setup is in RecompLauncher"); notice("To set up the game again, use RecompLauncher"); return; } after = l; sure = true; log(l == pc::Leave::quit ? "the player leaves" : l == pc::Leave::restart ? "the player starts the game again" : "the player wants the setup"); if (HWND w = window) PostMessageW(w, WM_CLOSE, 0, 0); else finish(0, "the player leaves"); });
    ov::start(std::move(h)); theirs = gpu::window_hooks; gpu::window_hooks.message = message; gpu::window_hooks.cover = cover; gpu::window_hooks.shown = [] { ov::picture_shown(); }; gpu::window_hooks.held = [] { return held.load(); }; if (HWND w = gpu::window()) { window = w; PostMessageW(w, kTakeOver, 0, 0); }
    if (const char* o = getenv("TMX_OVERLAY")) ov::performance(!strcmp(o, "advanced") ? 2 : !strcmp(o, "basic"));
    if (const char* t = getenv("TMX_MENU")) { static double from, to; if (sscanf(t, "%lf,%lf", &from, &to) == 2) CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep((DWORD)(from * 1000)); ov::open(); Sleep((DWORD)((to - from) * 1000)); std::string t = getenv("TMX_MENU"); _putenv("TMX_MENU="); if (t.find("quit") != t.npos) pc::quit(); else if (t.find("restart") != t.npos) pc::restart(); else if (t.find("setup") != t.npos) pc::setup_again(); else ov::close(); return 0; }, nullptr, 0, nullptr)); }
}
pc::Leave leave_wish() { return after; }                              // what is to be started after the end (launcher/src/app.cpp)
}
