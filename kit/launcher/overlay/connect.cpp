// Puts the performance overlay (overlay.h) into the runtime, connects the settings with what they change, and asks before the window closes. Belongs to the program (tmx.exe), needs window.h, pads.h and dialogs.h of runtime/src; with TMX_INPUT_LAYER=1 also input.h.
// F2 changes the performance overlay. TMX_LEAVE=30,quit (or restart, setup, update) leaves the game 30 seconds after the start, as its own menu does it, for tests. It is good for one time: the game that starts next does not get it, or it would start itself again for ever.
// TMX_STAGE_SHOT=FOLDER (program.cpp) also gets the questions that lie over the game, asked_000.png ..: TMX_SHOT only has the game's own picture.
#include "window.h"
#include "dialogs.h"
#include "menu_texts.h"
#include "pads.h"
#if TMX_INPUT_LAYER
#include "input.h"
#endif
#include "overlay.h"
#include "game.h"
#include "gpu.h"
#include "rate.h"
#include "sound.h"
#include "pause_self.h"
#include "sound_device.h"
#include "menu_texts.h"
#include "hdr.h"
#include "new_version.h"
#include "tricks.h"
#include "../src/pointer.h"
#include <rex/ui/menu_cursor.h>
#include <windowsx.h>
#include <thread>
#include "../src/pc_settings.h"
#include "../src/raster.h"
#include "../src/options.h"
namespace tmx::rt {
std::string game_lettering();                                          // player.cpp
void system_event(u64 status, u64 param); void overlay_start(bool window); extern std::atomic<bool> sound_quiet;
static gpu::WindowHooks theirs; static std::atomic<HWND> window; static std::atomic<bool> asking; namespace ov = ui::overlay;      // theirs: the messages of the console's system (player.cpp); asking: one of them wants an answer
// The window's X, Alt+F4 and Windows itself. In the middle of a match the player is asked once, because it is lost; asking again closes. A saved game that is being written is always finished (player.cpp)
static std::atomic<bool> sure, question; static pc::Leave after = pc::Leave::quit; static bool in_a_match() { return somebody_in_match(); }
#ifndef _WIN32
void deck_again(); extern void (*program_ends)(int);                  // runtime/linux/deck.cpp
#endif
void sound_set(bool on); void sound_night(bool on); void rate_ask(const char* text, int vsync);      // audio.cpp, rate.cpp
static std::string letters_only(const std::string& s) { std::string r; for (size_t i = 0; i < s.size(); i++) { const unsigned char c = (unsigned char)s[i]; if (c >= 32 && c < 127) r += (char)c; else if (c == 0xC3 && i + 1 < s.size()) { r += (char)c; r += s[++i]; } else if (c >= 0xC0) r += '?'; } return r; }       // the letters that the game's own type has
static void sound_rows() {
    static std::atomic<u32> seen{ 0 }; if (const u32 n = sound_device_changes; seen.exchange(n) == n) return;
    std::thread([] { std::vector<pc::Choice> v; for (auto& d : sound_devices()) v.push_back({ letters_only(d.name), d.id, "Only this one. When it is not there, Windows' choice takes its place.", "" }); pc::set_choices("sound_device", 1, std::move(v), { "Not connected", "", "The chosen output is not there: Windows' choice plays until it is back.", "" }); }).detach();
}
std::string sound_device_row() { sound_rows(); return sound_device_name(); }      // for the game's menus: what really plays now
static bool ask_first(HWND h) {
    if (sure || question.exchange(true) || !player_decides || (!in_a_match() && !pc::unsaved())) return false; CloseHandle(CreateThread(nullptr, 0, [](void* h) -> DWORD { Answer a = Answer::YES; if (in_a_match()) { Dialog d; d.text = menus::tr("Leave " + game_file().title + "?" + (game_file().lost_by_leaving.empty() ? "" : "\n" + game_file().lost_by_leaving)); d.buttons = Buttons::YES_NO; d.cursor_on_no = true; log("the window is to be closed in a match: the player is asked"); a = dialog_ask(d); }
        if (a == Answer::YES && pc::unsaved()) { Dialog d; d.text = menus::tr("Do you want to save the changes?"); d.buttons = Buttons::YES_NO; d.can_cancel = true; log("the window is to be closed with changes that are not saved: the player is asked"); Answer b = dialog_ask(d); if (b == Answer::YES) { if (!pc::save()) { notice(menus::tr("The settings cannot be saved: settings.ini is write-protected or another program holds it.")); a = Answer::NO; } } else if (b == Answer::NO) pc::revert(); else a = Answer::NO; }      // Esc: neither, the game goes on
        if (a == Answer::YES) { sure = true; PostMessageW((HWND)h, WM_CLOSE, 0, 0); } else log("the player stays"); question = false; return 0; }, h, 0, nullptr)); return true;
}
static constexpr UINT kTakeOver = WM_APP + 77;                        // the window was there before the game: what its messages said until now
static HCURSOR own_shape(HWND h) { RECT c{}; GetClientRect(h, &c); return ui::menu_cursor(rex::ui::MenuCursorHeight((uint32_t)std::max(c.bottom, (LONG)600), 1), GetKeyState(VK_LBUTTON) < 0); }      // at once in the right shape: Windows' arrow first and ours behind it was seen while the mouse moved fast (a player, 27 December 2026)
static void own_pointer(HWND h, UINT m, LPARAM b) {                   // where the port shows Windows' arrow, the game's menus have the port's own pointer
    if (!(m == WM_SETCURSOR && LOWORD(b) == HTCLIENT) && m != WM_TIMER && m != WM_APP + 78) return; if (GetCursor() != LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW)) return; RECT c; POINT p; if (!GetClientRect(h, &c)) return; if (m != WM_SETCURSOR && !(GetCursorPos(&p) && WindowFromPoint(p) == h && ScreenToClient(h, &p) && PtInRect(&c, p))) return;
    SetCursor(own_shape(h));
}
static bool message(HWND h, UINT m, WPARAM a, LPARAM b, LRESULT& r) {
    if (m == WM_CLOSE) { if (ask_first(h)) { r = 0; return true; } sound_quiet = true; }      // the window is gone at once, so the sound is too
    if (m == WM_ACTIVATEAPP) pause_self(PAUSE_BACKGROUND, !a);      // another program has the front, or we have it again. Only a window that had it hears that it has lost it
    if (m == WM_QUERYENDSESSION) { r = TRUE; return true; } if (m == WM_ENDSESSION && a) { r = 0; for (int i = 0; i < 40 && saves_running(); i++) Sleep(100); finish(0, "Windows is being shut down or the user logs off"); }
    if (m == kTakeOver) { r = 0; LRESULT x; if (theirs.message) { theirs.message(h, WM_CREATE, 0, 0, x); if (GetForegroundWindow() == h) theirs.message(h, WM_ACTIVATE, WA_ACTIVE, 0, x); } return true; }
    window = h; own_arrow = [](void* w) -> void* { return own_shape((HWND)w); }; if (m == WM_CREATE) for (int big : { 0, 1 }) if (HANDLE i = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON), GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_SHARED)) PostMessageW(h, WM_SETICON, big, (LPARAM)i);       // the port's own icon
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
// TMX_ROWS=@FILE, for tests (tests/rows/rows.py): commands for the settings while the game runs, one a line, as if a menu had done it: "set KEY VALUE", "save", "revert", "rows", "flips" (how many pictures so far, seconds). The answers go to FILE.out. Not in a program that lies with players: it does nothing without the variable
u32 pictures_so_far();                                                // gcm.cpp
static void rows_by_hand() {
    const char* e = getenv("TMX_ROWS"); if (!e || *e != '@') return; static const std::string file = e + 1;
    CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD {
        FILE* out = fopen((file + ".out").c_str(), "wb"); if (!out) return 0; auto quoted = [](const std::string& s) { std::string r = "\""; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; if ((unsigned char)c >= 32) r += c; } return r + "\""; };
        for (long at = 0;; Sleep(50)) if (FILE* f = fopen(file.c_str(), "rb")) {
            fseek(f, at, SEEK_SET); char l[400]; while (fgets(l, sizeof l, f) && strchr(l, '\n')) { at = ftell(f); std::string s = l; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
                if (s == "save") fprintf(out, "save %d\n", pc::save()); else if (s == "revert") pc::revert(), fprintf(out, "revert 1\n");
                else if (s == "flips") fprintf(out, "flips %u %.4f\n", pictures_so_far(), GetTickCount64() / 1000.);
                else if (s == "rows") { for (auto& r : pc::rows()) { fprintf(out, "{\"key\":%s,\"page\":%s,\"live\":%d,\"is_key\":%d,\"grey\":%s,\"value\":%s,\"values\":[", quoted(r.key).c_str(), quoted(r.page).c_str(), r.live, r.is_key, quoted(r.grey).c_str(), quoted(pc::value(r.key)).c_str()); bool first = true; for (auto& c : r.choices) if (c.unavailable.empty()) fprintf(out, "%s%s", first ? "" : ",", quoted(c.value).c_str()), first = false; fprintf(out, "]}\n"); } fprintf(out, "rows 1\n"); }
                else if (s.rfind("set ", 0) == 0) if (size_t b = s.find(' ', 4); b != s.npos) { const std::string k = s.substr(4, b - 4), v = s.substr(b + 1); const bool ok = pc::set_value(k, v); fprintf(out, "set %s %d now %s\n", k.c_str(), ok, quoted(pc::value(k)).c_str()); }
                fflush(out); }
            fclose(f); }
    }, nullptr, 0, nullptr));
}
void overlay_start(bool on) {                                         // after player_start and settings_load
    if (!on) return; if (!pc::started()) pc::start(ui::widen(paths.user + "/settings.ini"));      // the developer's own build has no app.cpp that did it
#if TMX_INPUT_LAYER
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "controls" || part == "keys" || part == "buttons") if (!input::set((part == "keys" ? "key." : part == "buttons" ? "pad." : "") + name, v)) log("the option %s cannot be \"%s\"", name.c_str(), v.c_str()); });
#endif
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "game" && name == "mouse_aim_assist" && game.option) game.option(name, v); if (part != "picture") return; if (name == "resolution") gpu::picture_size(gpu::lines_of(v.c_str()), 0); else if (name == "scale") gpu::picture_size(~0u, (float)atof(v.c_str())); else if (game.option) game.option(name, v); });
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) {      // what used to count from the next start only
        if (part == "sound" && name == "on") sound_set(v != "0"); if (part != "picture") return; if (name == "fullscreen") gpu::window_change(v != "0", 0, 0); else if (u32 w = 0, h = 0; name == "window") { if (sscanf(v.c_str(), "%ux%u", &w, &h) == 2) gpu::window_change(-1, w, h); }
        else if (name == "vsync") { gpu::show_vsync(v != "0"); rate_ask(pc::value("frame_rate").c_str(), v != "0"); } else if (name == "fps") rate_ask(v.c_str()); else if (name == "even_frames") even_set(v != "0"); });
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) {      // what used to count from the next start only
        if (part == "sound" && name == "on") sound_set(v != "0"); if (part == "sound" && name == "device") sound_device_set(v); if (part == "sound" && name == "night_mode") sound_night(v != "0"); if (part == "game" && name == "pause_background") pause_background(v != "0"); if (part != "picture") return; if (name == "fullscreen") gpu::window_change(v != "0", 0, 0); else if (u32 w = 0, h = 0; name == "window") { if (sscanf(v.c_str(), "%ux%u", &w, &h) == 2) gpu::window_change(-1, w, h); }
        else if (name == "vsync") { gpu::show_vsync(v != "0"); rate_ask(pc::value("frame_rate").c_str(), v != "0"); } else if (name == "fps") rate_ask(v.c_str()); else if (name == "even_frames") even_set(v != "0"); });
    gpu::size_refused = [](u32, u32 got, u32 w, u32 h) { notice(menus::filled(menus::tr("Internal resolution: this graphics card can do %1 at most (%2)."), std::to_string(got) + "%", std::to_string(w) + " x " + std::to_string(h))); };
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "picture" && name == "overlay") ov::performance(v == "advanced" ? 2 : v == "counter" ? 3 : v == "basic"); });
    pc::on_leave([](pc::Leave l) { if ((l == pc::Leave::setup || l == pc::Leave::update) && !pc::can_set_up()) { log("the setup is in RecompLauncher"); notice("To set up the game again, use RecompLauncher"); return; } after = l; sure = true; log(l == pc::Leave::quit ? "the player leaves" : l == pc::Leave::restart ? "the player starts the game again" : l == pc::Leave::update ? "the player wants the update of the game" : "the player wants the setup"); if (HWND w = window) PostMessageW(w, WM_CLOSE, 0, 0); else finish(0, "the player leaves"); });
    hdr::watch([] { return (void*)gpu::window(); }); sound_rows();
    ov::start({ [] { DEVMODEW d{}; d.dmSize = sizeof d; MONITORINFOEXW m{}; m.cbSize = sizeof m; return GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &m) && EnumDisplaySettingsW(m.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmDisplayFrequency > 1 ? (double)d.dmDisplayFrequency : 60.0; }, game_lettering }); theirs = gpu::window_hooks; gpu::window_hooks.message = message; gpu::window_hooks.cover = cover; gpu::window_hooks.shown = [] { ov::picture_shown(); }; gpu::window_hooks.toggled = [](bool full) { pc::keep("screen_mode", full ? "1" : "0"); }; gpu::window_hooks.held = [] { return pause_holds(); }; if (HWND w = gpu::window()) { window = w; PostMessageW(w, kTakeOver, 0, 0); }
#ifndef _WIN32
    program_ends = [](int code) { if (!code && after == pc::Leave::restart && newer::wanted) std::_Exit(78);      /* start.sh brings the new version then */ if (!code && after == pc::Leave::restart) deck_again(); };      // no launcher waits here to start the game once more
#endif
    rows_by_hand();
    pc::on_change([](const std::string& part, const std::string& name, const std::string& v) { if (part == "extras") tricks::set(name, v); }); if (tricks::on()) ov::sign("EXTRAS");
    if (const char* o = getenv("TMX_OVERLAY")) ov::performance(!strcmp(o, "advanced") ? 2 : !strcmp(o, "counter") ? 3 : !strcmp(o, "basic"));
    if (const char* t = getenv("TMX_LEAVE")) { static double at; static std::string how; if (const char* c = strchr(t, ',')) { at = atof(t); how = c + 1; _putenv("TMX_LEAVE="); CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep((DWORD)(at * 1000)); if (how == "restart") pc::add_update(); else if (how == "setup") pc::setup_again(); else pc::quit(); return 0; }, nullptr, 0, nullptr)); } }
}
pc::Leave leave_wish() { return after; }                              // what is to be started after the end (launcher/src/app.cpp)
}
