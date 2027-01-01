// "GAME Configuration.exe": all PC settings outside the game, in a window of its own, drawn as the port draws everything (raster.h), with the menu of our other ports (shared/ui/overlay/pause_menu_*).
// The table is the game's own (src/options.cpp by way of pc_settings.h), the words too (runtime/src/menu_texts.cpp). What is special to this game: game.h.
//
// Who may write settings.ini: the game holds a mutex as long as it or its setup runs (src/where.h). Save takes the same one while it writes, so the two never write at the same time; while the game has it nothing is written, and the
// changes wait here. Save reads the file anew first and puts only what was changed here into it: what the game or somebody else has written meanwhile stays.
//
//   --data FOLDER      the installation's data folder, else data beside the program
// For tests: --hidden (no window is shown), --language english|french|spanish, --screen DPI,WIDTH,HEIGHT (a pretended screen and the room on it), --log FILE, --snap FOLDER (alone: a picture of every page and question, then the end), --script "STEP; STEP; ..."
//   snap NAME | say (what is shown, into the log) | rows (all rows and values, into the log) | page NUMBER | row KEY left/right/value/focus | press ROW (settings save defaults close) | answer 0/1 | prompt NUMBER | key NAME ("Down arrow*3") | wheel N | point X,Y (the pointer, without a click) | pad BITS | wait MS | look | size W,H | close
//   Clicks go through the window's own mouse messages, to the middle of what was drawn last.
#include "game.h"
#include "launcher_names.h"
#include "../overlay/look_pictures.h"
#include "../overlay/style.h"
#include "../overlay/world.h"
#include "../src/options.h"
#include "../src/pc_settings.h"
#include "../src/pointer.h"
#include "../src/resources.h"
#include "../src/where.h"
#include "../../runtime/src/input.h"
#include "../../runtime/src/menu_texts.h"
#include "../../runtime/src/sound_device.h"
#include <cstdio>
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <ui/overlay/pause_menu_draw.h>
#include <ui/overlay/pause_menu_state.h>
#include <rex/ui/keybinds.h>
#pragma comment(lib, "dwmapi.lib")
namespace tmx::config {
namespace fs = std::filesystem; using std::string; using std::wstring; using namespace rex::ui::pause_menu; using rex::ui::PauseMenuPad; using rex::ui::PauseMenuRow; using rex::ui::PauseMenuSettings; using rex::ui::VirtualKey; using rt::menus::tr; using rt::menus::filled;
static struct Arguments { wstring data, snap; string language, script; bool hidden = false; int dpi = 0, width = 0, height = 0; FILE* log = nullptr; } args;
static void say(const string& s) { if (args.log) { fprintf(args.log, "%s\n", s.c_str()); fflush(args.log); } }
static double seconds() { return (double)GetTickCount64() / 1000; }

// ---- the settings file and who may write it
static wstring file, lock_name; static bool running, damaged, readable = true; static string note; static uint64_t seen_file;      // note: one line for the player about what happened last
struct Held { HANDLE h; bool mine; explicit Held(const wstring& n) : h(CreateMutexW(nullptr, FALSE, n.c_str())) { mine = h && GetLastError() != ERROR_ALREADY_EXISTS; } ~Held() { if (h) CloseHandle(h); } Held(const Held&) = delete; Held& operator=(const Held&) = delete; };
static bool game_runs() { HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, lock_name.c_str()); if (!h) return GetLastError() == ERROR_ACCESS_DENIED; CloseHandle(h); return true; }
static uint64_t stamp() { WIN32_FILE_ATTRIBUTE_DATA a; return GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &a) ? ((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) * 31 + a.nFileSizeLow + 1 : 0; }
static bool is_damaged(const string& t) { if (t.find('\0') != t.npos) return true; ui::Ini i; i.parse(t); string v; for (auto& o : ui::options()) if (i.find(o.part, o.name, v)) return false; return true; }      // zeros after a power cut, another kind of text, or not one setting in it
using Changes = std::vector<std::pair<string, string>>; static Changes changes(bool all) { Changes c; for (auto& r : pc::rows()) if (all || pc::unsaved(r.key)) c.push_back({ r.key, pc::value(r.key) }); return c; }
static bool read_again() {                                            // what is changed here and not saved yet stays changed
    string t; const bool there = GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES; seen_file = stamp(); if (there && !ui::read_file(file, t)) return readable = false;
    if (!there) { Held l(lock_name); if (!l.mine) return readable = false; const Changes c = changes(false); pc::start(file); for (auto& [k, v] : c) pc::set_value(k, v, false); seen_file = stamp(); damaged = false; return readable = true; }      // the file of a first start, as the game would make it
    damaged = is_damaged(t); const Changes c = changes(false); pc::start(file); for (auto& [k, v] : c) pc::set_value(k, v, false); return readable = true;
}
static bool save() {
    if (readable && !damaged && !pc::unsaved()) { note = "There is nothing to save."; return true; } Held l(lock_name); running = !l.mine; if (running) { note.clear(); return false; }
    note = "The settings cannot be saved: settings.ini is write-protected or another program holds it."; string t; if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES && !ui::read_file(file, t)) return false;
    if (damaged && is_damaged(t)) { const Changes all = changes(true); if (!CopyFileW(file.c_str(), (fs::path(file).parent_path() / "settings_damaged.ini").c_str(), FALSE) || !ui::write_file(file, ui::Settings::default_text())) return false; pc::start(file); for (auto& [k, v] : all) pc::set_value(k, v, false); damaged = false; }
    else { const Changes c = changes(false); pc::start(file); for (auto& [k, v] : c) pc::set_value(k, v, false); damaged = false; }
    if (pc::unsaved() && !pc::save()) { seen_file = stamp(); return false; } readable = true; seen_file = stamp(); note = "The changes are saved."; return true;
}
static bool look() {                                                  // once a second: has the game begun or ended, has somebody else written? True: something is to be drawn anew
    const bool r = game_runs(); if (r != running) { running = r; note.clear(); read_again(); if (!r && pc::unsaved()) note = "The game is closed now: you can save."; say(r ? "the game runs" : "the game does not run"); return true; } if (stamp() != seen_file || (!readable && read_again())) { if (stamp() != seen_file) read_again(); say("the file was changed by somebody else"); return true; } return false;
}

// ---- the menu: its rows are the game's
static State* menu;
static string page_name(const string& p) { const string u = rt::menus::upper(p), t = tr(u); return t != u ? t : tr(p); }      // as the game's own pages are called: "Display" alone may also be the display's own size in a row
// "Pad bottom" is the place of a button, which counts for every controller. Here nobody knows which one the player has, so the names of the two best known stand there
static string on_controllers(const string& places) {
    static const std::pair<const char*, const char*> k[] = { { "Pad bottom", "Cross / A" }, { "Pad right", "Circle / B" }, { "Pad left", "Square / X" }, { "Pad top", "Triangle / Y" }, { "Pad L1", "L1 / LB" }, { "Pad R1", "R1 / RB" }, { "Pad L2", "L2 / LT" }, { "Pad R2", "R2 / RT" }, { "Pad left stick press", "L3 / LS" }, { "Pad right stick press", "R3 / RS" }, { "Pad select", "Select / View" }, { "Pad start", "Start / Menu" } };
    string r; for (size_t a = 0; a < places.size();) { const size_t e = std::min(places.find(", ", a), places.size()); const string one = places.substr(a, e - a); string is = rt::menus::tr(one); for (auto& [p, n] : k) if (one == p) is = n; r += (r.empty() ? "" : ", ") + is; a = e + 2; } return r;
}
// A number (mouse sensitivity) is typed like in a field: digits begin it, Enter, another key, a click or three seconds end it
static string typed, typed_row; static double typed_at; static string plain(double x) { return std::format("{:g}", x); }
static bool type_end(bool keep) { if (typed_row.empty()) return false; const string v = typed, k = typed_row; typed.clear(); typed_row.clear(); if (keep && !v.empty()) { pc::Row r; if (!pc::set_value(k, plain(std::round(atof(v.c_str()) * 10) / 10)) && pc::row(k, r) && (atof(v.c_str()) < r.from || atof(v.c_str()) > r.to)) note = filled(tr("Only from %1."), plain(r.from) + " - " + plain(r.to)); } return true; }
struct Table : PauseMenuSettings {
    std::vector<Row> Rows() override {
        std::vector<Row> v; for (auto& r : pc::rows()) {
            Row y; y.key = r.key; y.page = page_name(r.page); y.label = tr(r.label); y.help = tr(r.help); if (!r.is_key && y.help.empty() && r.index >= 0 && r.index < (int)r.choices.size()) y.help = tr(r.choices[(size_t)r.index].tip); y.is_key = r.is_key; y.grey = tr(r.page == "Buttons" ? "The buttons of a controller are changed in the game: PC SETTINGS, CONTROLS, CONTROLLER BUTTONS." : r.grey); y.changed = pc::unsaved(r.key);
            for (auto& c : r.choices) y.choices.push_back(r.is_key ? c.value == "none" ? string() : r.page == "Buttons" ? on_controllers(c.label) : rt::menus::tr_keys(c.label) : tr(c.label)); y.index = r.index; if (r.from < r.to) { y.help += (y.help.empty() ? "" : "  ") + tr("Left, right: one less or more. Or type a number."); if (r.key == typed_row && r.index >= 0) y.choices[(size_t)r.index] = typed + "_"; } v.push_back(std::move(y)); } return v; }
    void Hold(bool) override {} bool HasPendingChanges() override { return pc::unsaved(); } void Revert() override { note.clear(); pc::revert(); } void Apply() override { save(); }
    void Choose(std::string_view k, int i) override {                 // over what this PC cannot have to the next one that it can
        note.clear(); pc::Row r; if (!pc::row(k, r)) return; if (r.from < r.to) { pc::step(k, i > r.index || (i == 0 && r.index == (int)r.choices.size() - 1) ? 1 : -1, seconds()); return; } const int n = (int)r.choices.size(), step = i > r.index || (i == 0 && r.index == n - 1) ? 1 : -1; for (int j = i; j >= 0 && j < n; j += step) if (r.choices[(size_t)j].unavailable.empty()) { pc::set(k, j); return; }
        if (i >= 0 && i < n) note = tr(r.choices[(size_t)i].label) + ": " + tr(r.choices[(size_t)i].unavailable); }
    void ChooseKey(std::string_view k, std::string_view b) override {
        note.clear(); for (auto& r : pc::rows("Buttons")) if (r.key == k) return; string v(b); if (v == "F2" || v == "F11") { note = filled(tr("%1 cannot be used: this key belongs to the window (F2 performance display, F11 full screen)."), v); return; }
        if (v.starts_with("Wheel")) v = v == "WheelUp" ? "Wheel up" : "Wheel down"; else if (v == "LMB") v = pc::key_name(VK_LBUTTON); else if (v == "RMB") v = pc::key_name(VK_RBUTTON); else if (v == "MMB") v = pc::key_name(VK_MBUTTON); pc::set_keys(k, v.empty() ? "none" : v); }
    bool HasDefaults() override { return true; } void RestoreDefaults() override { note.clear(); if (menu->tab() < menu->pages().size()) if (pc::Row r; pc::row(menu->pages()[menu->tab()].rows[0].key, r)) pc::defaults(r.page); }      // of this page
};
static rex::ui::PauseMenuTexts texts() {
    rex::ui::PauseMenuTexts t; t.title = string(game.name) + " Configuration"; t.apply_title = "Save the changes?"; t.apply_text = "Do you want to save the changes?"; t.apply_yes = "Yes"; t.discard = "No"; t.apply = "Save"; t.resume = "Close"; t.defaults = "Page to default"; for (auto* s : { &t.yes, &t.no, &t.apply_title, &t.apply_text, &t.apply, &t.apply_yes, &t.discard, &t.press_key, &t.no_key, &t.select, &t.back, &t.resume, &t.change, &t.page, &t.defaults, &t.cancel, &t.clear }) *s = tr(*s); return t;
}
static HWND window; static bool dirty = true;
static HCURSOR arrow() {                                              // the game's own pointer, as in its menus
#ifdef TMX_OWN_CURSOR
    return ui::menu_cursor((float)MulDiv(30, args.dpi || !window ? std::max(args.dpi, 96) : (int)GetDpiForWindow(window), 96), GetKeyState(VK_LBUTTON) < 0);
#else
    return LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
#endif
}
static const char kReleasePage[] = GAME_PAGE;                          // game.txt, page: where the releases lie; empty: there is no such button
static std::vector<PauseMenuRow> column() {
    static const fs::path game_file_ = [] { wchar_t b[1024]; const DWORD n = GetModuleFileNameW(nullptr, b, 1024); std::wstring s(b, n < 1024 ? n : 0); const std::wstring mine = L" Configuration.exe"; std::error_code e; if (s.size() <= mine.size() || _wcsicmp(s.c_str() + s.size() - mine.size(), mine.c_str())) return fs::path(); s.resize(s.size() - mine.size()); s += L".exe"; return fs::is_regular_file(s, e) && fs::is_directory(fs::path(s).parent_path() / "bin/tools", e) ? fs::path(s) : fs::path(); }();      // the game beside this program: it makes the report (src/report.cpp), also when it does not start any more
    const bool asks = !game_file_.empty() && *kReleasePage; const size_t last = game_file_.empty() ? 3 : 4 + asks; std::vector<PauseMenuRow> r(last + 1); auto put = [&](size_t i, const char* id, const char* label, const char* help, PauseMenuRow::Place p, std::function<void()> f) { r[i].id = id; r[i].label = tr(label); r[i].help = tr(help); r[i].place = p; r[i].action = std::move(f); }; using P = PauseMenuRow::Place;
    put(1, "save", "Save", "Writes the changes into the settings of the game.", P::kLeave, [] { save(); }); put(2, "defaults", "Restore defaults", "Sets everything on all pages back to what suits this PC, for example when a setting has broken the picture. Nothing is written before you save.", P::kLeave, [] { pc::defaults(); note = "The defaults are set. Save to keep them."; });
    r[2].confirm = tr("Everything on all pages goes back to what suits this PC, keys and controller buttons too. Saved games, downloaded upscalers and controllers you have set up stay. Nothing is written before you save."); put(0, "settings", "Settings", "Display, graphics, sound, controls and keys of the PC version. They count from the next start of the game.", P::kSettings, {}); if (asks) put(4, "updates", "Check for updates", "Looks on the page of this port for a newer version and installs it, if you say yes.", P::kLeave, [] { if (pc::unsaved()) { note = "There are changes that are not saved."; return; } wchar_t line[64]; swprintf(line, 64, L"--new-version --from-settings --after %lu%ls", GetCurrentProcessId(), args.hidden ? L" --hidden" : L""); ShellExecuteW(nullptr, L"open", game_file_.c_str(), line, game_file_.parent_path().c_str(), SW_SHOWNORMAL); menu->AskToClose(seconds()); }); if (last >= 4) put(3, "report", "SAVE A REPORT", "Puts the logs and your settings into one file for whoever helps you, without names and folders of this PC. Neither the game nor saved games are in it, and nothing is sent.", P::kLeave, [] { std::wstring c = L"\"" + game_file_.wstring() + L"\" --report" + (args.hidden ? L" --hidden" : L""); STARTUPINFOW s{ sizeof s }; PROCESS_INFORMATION p{}; if (CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, game_file_.parent_path().c_str(), &s, &p)) { AllowSetForegroundWindow(p.dwProcessId); CloseHandle(p.hThread); CloseHandle(p.hProcess); } else note = "The game's program could not be started."; });
    put(last, "close", "Close", "Closes this window. If something is not saved, you are asked first.", P::kQuit, [] { menu->AskToClose(seconds()); }); r[0].focus = true; return r;
}
static string status() { return running ? tr("The game or its setup is running. Close it first: until then nothing can be saved here.") : !readable ? tr("The settings cannot be saved: settings.ini is write-protected or another program holds it.") : !note.empty() ? tr(note) : damaged ? tr("The settings file is damaged. What can be read is shown; Save writes a new file and keeps the old one as settings_damaged.ini.") : pc::unsaved() ? tr("There are changes that are not saved.") : string(); }
static void speak() {                                                 // the language of the row "Language", at once
    static int was = -1; rt::menus::speak_as(args.language.empty() ? pc::value("language").c_str() : args.language.c_str()); if (const int l = rt::menus::language(); l != was) { was = l; menu->SetTexts(texts()); if (menu->visible()) menu->SetRows(column()); }
}
static void act() {                                                   // after every input: what the player chose, and what follows from it
    for (const Output& o : menu->TakeOutputs()) { if (o.kind == Output::Kind::kClosed) { DestroyWindow(window); return; } if (o.kind == Output::Kind::kChosen && menu->rows()[o.row].action) { const auto f = menu->rows()[o.row].action; f(); act(); if (!window) return; } }
    speak(); menu->Refresh(); if (menu->Tick(seconds())) act(); dirty = true; if (window) InvalidateRect(window, nullptr, FALSE);
}

// ---- drawing
static look::FromGame theirs;                                         // pictures and letters from the player's copy, for a look that wants them (overlay/look_pictures.h)
#ifdef TMX_LOOK_WINDOW                                                // the game's look.h has a shape of its own for this window: kWindowWidth, kWindowHeight, kNoteGap, kNoteSize, make_window_style(are the pictures there?)
constexpr int kWide = ui::kWindowWidth, kHigh = ui::kWindowHeight; constexpr float kGap = ui::kNoteGap, kSize = ui::kNoteSize;
static rex::ui::PauseMenuStyle look_of_window() { return ui::make_window_style(theirs.there()); }
#else
constexpr int kWide = 1240, kHigh = 820; constexpr float kGap = 14, kSize = 25;
static rex::ui::PauseMenuStyle look_of_window() {                     // the menu's look, with room for the line that says how things stand, on a ground of its own instead of a game
    auto s = ui::make_pause_style(); s.layout.title_top = 40; s.layout.rows_top = 236; s.layout.panel_top = 206; s.layout.margin = std::min(s.layout.margin, 60.0f); s.layout.column_width = 400; s.layout.setting_height = 50; s.layout.help_height = 100; return s;
}
#endif
struct Canvas : ui::World {
    Painter painter; float font_scale = 0; string title = theirs.font.empty() ? ui::resource(ID_FONT_TITLE) : theirs.font; std::vector<std::unique_ptr<ui::Texture>> pictures;
    Canvas() : World(theirs.font) {
        std::vector<PictureRef> r; for (auto& i : theirs.images) { ui::Picture p; p.width = i.width; p.height = i.height; p.px = std::move(i.px); pictures.push_back(std::make_unique<ui::Texture>(std::move(p))); r.push_back({ pictures.back()->id(), (float)i.width, (float)i.height }); } SetPictures(std::move(r));
    }
    ~Canvas() { ImGui::SetCurrentContext(c); SetPictures({}); painter.Release(); }
    void paint(int w, int h) {
        w = std::max(w, 64); h = std::max(h, 64); begin(w, h); const float scale = ScaleFor((float)w, (float)h); if (scale != font_scale && !title.empty()) { rex::ui::perf_overlay::Font f; f.name = "Anton"; f.ttf.assign(title.begin(), title.end()); painter.SetGameFont(MakeFontSizes(f, menu->style(), scale)); font_scale = scale; }
        painter.SetPlainFonts(plain, strong); painter.Prepare(&drawer); menu->UpdateLayout((float)w, (float)h, painter); auto* list = ImGui::GetBackgroundDrawList(); painter.Draw(list, *menu, 1);
        if (const string t = rex::ui::overlay_text::Upper(status(), menu->style().uppercase_help); !t.empty()) {                  // between the title and the rows; smaller, then in two lines, when it is long
            const Layout& l = menu->layout(); const float room = l.title.width(), y = l.title.y1 + kGap * scale; float size = kSize * scale; const float wide = strong->CalcTextSizeA(size, FLT_MAX, 0, t.c_str()).x; if (wide > room) size = std::max(size * room / wide * 0.99f, 19 * scale); const ImU32 colour = running || !readable || damaged ? IM_COL32(255, 176, 96, 255) : ui::kNote;
            if (!menu->layout().box_up) list->AddText(strong, size, { l.title.x0, y }, colour, t.c_str(), nullptr, room); }
        finish(ui::kGround);
    }
}; static Canvas* canvas;
static void paint_now() { if (!dirty || !window) return; RECT r; GetClientRect(window, &r); canvas->paint(r.right, r.bottom); dirty = false; }

// ---- the window
static bool pads_on, pointer_hidden; static HANDLE single;
static void pads() {                                                  // the controllers, through the game's own layer; only while this window is in front
    if (GetForegroundWindow() != window && !args.hidden) { menu->ReleaseInput(); return; } input::Pad p; input::look(p, false); PauseMenuPad m; static const u16 to[16] = { 0x20, 0x40, 0x80, 0x10, 1, 8, 2, 4, 0, 0, 0x100, 0x200, 0x8000, 0x2000, 0x1000, 0x4000 }; for (int i = 0; i < 16; i++) if (p.press[i] > 64) m.buttons |= to[i]; m.left_x = (int16_t)std::clamp((p.stick[2] - 128) * 256, -32767, 32767); m.left_y = (int16_t)std::clamp((128 - p.stick[3]) * 256, -32767, 32767);
    PromptDevice d = PromptDevice::kKeyboard; switch (input::pictures()) { case input::PLAYSTATION: d = PromptDevice::kPlayStation; break; case input::XBOX: d = PromptDevice::kXbox; break; case input::NINTENDO: d = PromptDevice::kNintendo; break; default: break; }
    bool there = false; for (auto& x : input::devices()) there |= x.kind != input::KEYS; if (!there) d = PromptDevice::kKeyboard;      // without one the layer still says PlayStation, the game's own pictures
    const bool hide = there && !input::mouse_leads() && d != PromptDevice::kKeyboard; if (hide != pointer_hidden) { pointer_hidden = hide; if (POINT c; GetCursorPos(&c) && WindowFromPoint(c) == window) SetCursor(hide ? nullptr : arrow()); }
    const bool by_label = pc::value("nintendo") == "on"; const double t = seconds(); bool c = menu->SetDevice(d, by_label); c = menu->Pad(m, t) || c; c = menu->Tick(t) || c; if (c) act();
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
    const double t = seconds(); const bool first = !(b & 1 << 30); if (!menu || !window) return DefWindowProcW(h, m, a, b); State& s = *menu; auto at = [&](bool real) { paint_now(); return s.PointerMove((float)GET_X_LPARAM(b), (float)GET_Y_LPARAM(b), real); };
    switch (m) {
    case WM_PAINT: { paint_now(); PAINTSTRUCT p; HDC d = BeginPaint(h, &p); const ui::Picture& x = canvas->pic; BITMAPINFO i{}; i.bmiHeader = { sizeof(BITMAPINFOHEADER), x.width, -x.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }; SetDIBitsToDevice(d, 0, 0, (DWORD)x.width, (DWORD)x.height, 0, 0, 0, (UINT)x.height, x.px.data(), &i, DIB_RGB_COLORS); EndPaint(h, &p); return 0; }
    case WM_ERASEBKGND: return 1; case WM_SIZE: dirty = true; InvalidateRect(h, nullptr, FALSE); return 0; case WM_DPICHANGED: { const RECT& r = *(const RECT*)b; SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_GETMINMAXINFO: { const int d = args.dpi ? args.dpi : (int)GetDpiForWindow(h); ((MINMAXINFO*)b)->ptMinTrackSize = { std::min(MulDiv(820, d, 96), GetSystemMetrics(SM_CXMAXIMIZED)), std::min(MulDiv(560, d, 96), GetSystemMetrics(SM_CYMAXIMIZED)) }; return 0; }
    case WM_TIMER: if (a == 1) { bool ended = !typed_row.empty() && seconds() - typed_at > 3 && type_end(true); if (look() || ended) act(); } else pads(); return 0;
    case WM_ACTIVATE: if (LOWORD(a) == WA_INACTIVE) s.ReleaseInput(); else if (look()) act(); break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        int k = (int)a; if (s.capturing_key()) { const UINT scan = b >> 16 & 0xFF; const bool ext = b >> 24 & 1; if (k == VK_SHIFT) k = (int)MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX); if (k == VK_CONTROL) k = ext ? VK_RCONTROL : VK_LCONTROL; if (k == VK_MENU) k = ext ? VK_RMENU : VK_LMENU; }
        if (!s.capturing_key() && s.in_settings() && m == WM_KEYDOWN) {
            const string row = s.pages()[s.tab()].rows[s.focused_setting()].key; pc::Row r; if (!typed_row.empty() && row != typed_row) type_end(true); const int digit = k >= '0' && k <= '9' ? k - '0' : k >= VK_NUMPAD0 && k <= VK_NUMPAD9 ? k - VK_NUMPAD0 : -1; const bool point = k == VK_DECIMAL || k == VK_OEM_COMMA || k == VK_OEM_PERIOD;
            if (pc::row(row, r) && r.from < r.to && r.grey.empty() && (digit >= 0 || (!typed_row.empty() && (point || k == VK_BACK || k == VK_RETURN || k == VK_ESCAPE)))) {
                note.clear(); if (digit >= 0 && typed.size() < 6) typed_row = row, typed += (char)('0' + digit); if (point && !typed.empty() && typed.find('.') == string::npos) typed += '.'; if (k == VK_BACK && !typed.empty()) typed.pop_back(); typed_at = seconds(); if (k == VK_RETURN || k == VK_ESCAPE) type_end(k == VK_RETURN); act(); return 0; }
            if (type_end(true)) act();
        }
        const auto v = (VirtualKey)k; const bool alt = m == WM_SYSKEYDOWN && a != VK_MENU && a != VK_F10; if (!s.TakesKey(v, !first, alt)) break; if (s.KeyDown(v, !first, alt, t)) act(); return 0; }
    case WM_KEYUP: case WM_SYSKEYUP: s.KeyUp((VirtualKey)a); for (int k : { VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU }) if ((a == VK_SHIFT && (k == VK_LSHIFT || k == VK_RSHIFT)) || (a == VK_CONTROL && (k == VK_LCONTROL || k == VK_RCONTROL)) || (a == VK_MENU && (k == VK_LMENU || k == VK_RMENU))) s.KeyUp((VirtualKey)k); break;
    case WM_SYSCHAR: return 0; case WM_MOUSEMOVE: { static LPARAM before = -1; const bool real = b != before; before = b; if (at(real)) act(); return 0; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: SetCapture(h); if (type_end(true)) act(); at(false); if (s.PointerDown(m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK ? 0 : m == WM_RBUTTONDOWN || m == WM_RBUTTONDBLCLK ? 1 : 2, t)) act(); return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: if (GetCapture() == h) ReleaseCapture(); paint_now(); if (s.PointerUp(m == WM_LBUTTONUP ? 0 : m == WM_RBUTTONUP ? 1 : 2, t)) act(); return 0;
    case WM_XBUTTONDOWN: { const auto k = (VirtualKey)(HIWORD(a) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2); if (s.capturing_key()) { const bool c = s.KeyDown(k, false, false, t); s.KeyUp(k); if (c) act(); } return TRUE; }
    case WM_MOUSEWHEEL: paint_now(); if (s.Wheel((float)GET_WHEEL_DELTA_WPARAM(a) / WHEEL_DELTA)) act(); return 0; case WM_SETCURSOR: if (LOWORD(b) == HTCLIENT) { SetCursor(pointer_hidden ? nullptr : arrow()); return TRUE; } break;
    case WM_CLOSE: s.AskToClose(t); act(); return 0; case WM_QUERYENDSESSION: return TRUE; case WM_DESTROY: window = nullptr; PostQuitMessage(0); return 0;
    } return DefWindowProcW(h, m, a, b);
}
static bool make_window() {
    WNDCLASSEXW c{ sizeof c }; c.style = CS_DBLCLKS; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"tmx_configuration"; c.hIcon = (HICON)LoadImageW(c.hInstance, MAKEINTRESOURCEW(ID_ICON), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED); c.hIconSm = (HICON)LoadImageW(c.hInstance, MAKEINTRESOURCEW(ID_ICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED); RegisterClassExW(&c);
    POINT p{}; GetCursorPos(&p); MONITORINFO i{ sizeof i }; HMONITOR on = MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY); GetMonitorInfoW(on, &i); const DWORD style = WS_OVERLAPPEDWINDOW; window = nullptr; HWND h = CreateWindowExW(0, c.lpszClassName, ui::widen(string(game.name) + " Configuration").c_str(), style, i.rcWork.left, i.rcWork.top, 100, 100, nullptr, nullptr, c.hInstance, nullptr); if (!h) return false;
    const int dpi = args.dpi ? args.dpi : (int)GetDpiForWindow(h), room_w = args.width ? args.width : i.rcWork.right - i.rcWork.left, room_h = args.height ? args.height : i.rcWork.bottom - i.rcWork.top; RECT r{ 0, 0, MulDiv(kWide, dpi, 96), MulDiv(kHigh, dpi, 96) }; AdjustWindowRectExForDpi(&r, style, FALSE, 0, (UINT)dpi); const int w = std::min((int)(r.right - r.left), room_w), t = std::min((int)(r.bottom - r.top), room_h);      // no larger than the screen has room
    SetWindowPos(h, nullptr, i.rcWork.left + std::max(0, (room_w - w) / 2), i.rcWork.top + std::max(0, (room_h - t) / 2), w, t, SWP_NOZORDER | SWP_NOACTIVATE); BOOL dark = TRUE; DwmSetWindowAttribute(h, 20, &dark, sizeof dark); SetPropW(h, ui::installation_name(fs::path(file).parent_path().parent_path()).c_str(), (HANDLE)1); window = h; return true;
}

// ---- for tests: the window driven from inside
static void snap(const string& name) { dirty = true; paint_now(); std::error_code e; fs::create_directories(args.snap.empty() ? L"." : args.snap, e); ui::save_png((fs::path(args.snap) / (name + ".png")).wstring(), canvas->pic); }
static void click(const Rect& r, bool wheel = false, int notches = 0) { const LPARAM p = MAKELPARAM((int)r.middle_x(), (int)r.middle_y()); if (r.width() < 1) { say("NOT ON THE SCREEN"); return; } SendMessageW(window, WM_MOUSEMOVE, 0, p); SendMessageW(window, WM_MOUSEMOVE, 0, p + 1); if (wheel) { SendMessageW(window, WM_MOUSEWHEEL, (WPARAM)(notches * WHEEL_DELTA) << 16, p); return; } SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, p); if (window) SendMessageW(window, WM_LBUTTONUP, 0, p); }
static void tell() {
    paint_now(); const State& s = *menu; string r = std::format("page {} | in settings {} | row {} | box {} | unsaved {} | running {} | status {}", s.tab() < s.pages().size() ? s.pages()[s.tab()].title : "?", (int)s.in_settings(), s.in_settings() ? s.pages()[s.tab()].rows[s.focused_setting()].key : s.rows()[s.focused_row()].id, s.box() == State::Box::kNone ? "none" : s.box() == State::Box::kConfirm ? "confirm" : "save", (int)pc::unsaved(), (int)running, status()); say(r); if (s.box() != State::Box::kNone) say("asked: " + s.box_title() + " | " + s.box_text() + " | " + s.button_text(0) + " | " + s.button_text(1)); }
static void step(const string& line) {
    std::vector<string> w; for (size_t a = 0; a < line.size();) { const size_t e = std::min(line.find(' ', a), line.size()); if (e > a) w.push_back(line.substr(a, e - a)); a = e + 1; } if (w.empty()) return; const string what = w[0], x = w.size() > 1 ? w[1] : ""; const int n = atoi(x.c_str()); say("> " + line); State& s = *menu; paint_now(); if ((what == "page" || what == "row") && s.layout().tabs.empty()) { click(s.layout().rows[0].box); paint_now(); } const Layout l = s.layout();      // SETTINGS first
    if (what == "snap") snap(x); else if (what == "say") tell(); else if (what == "wait") { const ULONGLONG end = GetTickCount64() + n; MSG m; while (window && GetTickCount64() < end) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } } else if (what == "look") { if (look()) act(); } else if (what == "close") SendMessageW(window, WM_CLOSE, 0, 0);
    else if (what == "rows") { for (auto& p : s.pages()) for (auto& r : p.rows) { const pc::Row o = [&] { pc::Row o; pc::row(r.key, o); return o; }(); say("row\t" + p.title + "\t" + r.key + "\t" + r.label + "\t" + pc::value(r.key) + "\t" + r.choices[(size_t)r.index] + "\t" + r.grey + "\t" + r.help); for (auto& c : o.choices) if (!r.is_key) say("choice\t" + r.key + "\t" + c.value + "\t" + tr(c.label) + "\t" + tr(c.unavailable)); } }
    else if (what == "page") { if (n >= 0 && n < (int)l.tabs.size()) click(l.tabs[(size_t)n]); else say("NO SUCH PAGE"); } else if (what == "answer") { if (l.box_up) click(l.buttons[n ? 1 : 0]); else say("NOTHING IS ASKED"); } else if (what == "prompt") { if (n < (int)l.prompts.size()) click(l.prompts[(size_t)n].box); else say("NO SUCH PROMPT"); }
    else if (what == "press") { for (size_t i = 0; i < s.rows().size(); i++) if (s.rows()[i].id == x) { click(l.rows[i].box); return; } say("NO SUCH ROW"); }
    else if (what == "row" && w.size() > 2) {                         // on whatever page it is; brought into view by the wheel, as a player does
        for (size_t p = 0; p < s.pages().size(); p++) for (size_t i = 0; i < s.pages()[p].rows.size(); i++) if (s.pages()[p].rows[i].key == x) { if (s.tab() != p || !s.in_settings()) { click(l.tabs[p]); paint_now(); } for (int k = 0; k < 80 && !menu->layout().settings_rows[i].visible; k++) { const Rect& at = menu->layout().settings_help; const LPARAM q = MAKELPARAM((int)at.middle_x(), (int)at.middle_y()); SendMessageW(window, WM_MOUSEMOVE, 0, q); SendMessageW(window, WM_MOUSEWHEEL, (WPARAM)((k < 40 ? -1 : 1) * WHEEL_DELTA) << 16, q); paint_now(); } const RowBox r = menu->layout().settings_rows[i]; click(w[2] == "left" ? r.left : w[2] == "right" ? r.right : w[2] == "value" ? r.value : r.label); return; } say("NO SUCH ROW"); }
    else if (what == "key") { string k = line.substr(line.find(' ') + 1); int times = 1; if (const size_t c = k.find('*'); c != k.npos) { times = atoi(k.c_str() + c + 1); k.resize(c); } const int v = k == "F1" ? VK_F1 : ui::vk_from_key(k); if (!v) say("NO SUCH KEY"); for (int i = 0; i < times && v && window; i++) { SendMessageW(window, WM_KEYDOWN, (WPARAM)v, 1); if (window) SendMessageW(window, WM_KEYUP, (WPARAM)v, (LPARAM)(3u << 30 | 1)); } }
    else if (what == "point") { int a = 0, b = 0; if (sscanf(x.c_str(), "%d,%d", &a, &b) == 2) { SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(a + 1, b)); SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(a, b)); } }
    else if (what == "wheel") click(l.settings ? l.settings_help : l.column, true, n); else if (what == "size") { int a = 0, b = 0; if (sscanf(x.c_str(), "%d,%d", &a, &b) == 2) SetWindowPos(window, nullptr, 0, 0, a, b, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    else if (what == "pad") { PauseMenuPad p; s.Pad(p, seconds()); s.SetDevice(PromptDevice::kXbox, false); p.buttons = (uint16_t)strtoul(x.c_str(), nullptr, 16); const bool c = s.Pad(p, seconds()); p.buttons = 0; s.Pad(p, seconds()); if (c) act(); } else say("NOT KNOWN");
}
static void play(const string& script) { for (size_t a = 0; a < script.size() && window;) { size_t e = std::min(script.find(';', a), script.size()); while (a < e && script[a] == ' ') a++; step(script.substr(a, e - a)); a = e + 1; } }
static string every_page() { string s; for (size_t i = 0; i < menu->pages().size(); i++) s += std::format("page {}; snap page_{}; ", i, i); return s + "page 0; key Esc; press defaults; snap ask_defaults; answer 0; snap defaults; key Up arrow; snap save; page 0; row vsync value; snap changed; key Esc; press close; snap ask_save; answer 1"; }
// The outputs of this PC for the row "Sound output". Without letters outside ASCII: the fonts of the menu have no others for certain
static void sound_outputs() {
    pc::Row r; if (!pc::row("sound_device", r)) return; std::vector<pc::Choice> v;
    for (auto& d : rt::sound_devices()) { string n; for (char c : d.name) if ((unsigned char)c >= 32 && (unsigned char)c < 127) n += c; v.push_back({ n.empty() ? "Sound output " + std::to_string(v.size() + 1) : n, d.id, "Only this one. When it is not there, Windows' choice takes its place.", "" }); }
    pc::set_choices("sound_device", 1, std::move(v), { "Not connected", "", "The chosen output is not there: Windows' choice plays until it is back.", "" });
}
static int run() {
    wchar_t b[32768]; GetModuleFileNameW(nullptr, b, 32768); std::error_code e; const fs::path home = fs::path(b).parent_path(); const wchar_t* given = _wgetenv(L"RECOMPLAUNCHER_DATA"); const fs::path data = ui::data_of(home, !args.data.empty() ? fs::absolute(args.data, e) : given && *given ? fs::absolute(given, e) : fs::path()); file = (data / "user/settings.ini").wstring(); lock_name = ui::kGameLock + ui::installation_name(data); rt::menus::speak_as(args.language.empty() ? "auto" : args.language.c_str());
    if (!fs::exists(data / "user/setup.ini", e) && !fs::exists(file, e)) { const string t = filled(tr("%1 is not set up here yet. Start \"%1\" first."), game.name); say(t); if (!args.hidden) MessageBoxW(nullptr, ui::widen(t).c_str(), ui::widen(string(game.name) + " Configuration").c_str(), MB_ICONINFORMATION | MB_SETFOREGROUND); return 2; }
    const wstring mine = wstring(game.id) + L"." + ui::installation_name(data); single = CreateMutexW(nullptr, FALSE, mine.c_str()); if (single && GetLastError() == ERROR_ALREADY_EXISTS) { say("it is open already"); HWND w = nullptr; while ((w = FindWindowExW(nullptr, w, L"tmx_configuration", nullptr))) if (GetPropW(w, ui::installation_name(data).c_str()) && !args.hidden) { if (IsIconic(w)) ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); } return 0; }
    
#ifdef TMX_LOOK_PICTURES
    if (!_wgetenv(L"TMX_LOOK_DRAWN")) theirs = look::from_game(home, data / "user", {}); say(theirs.there() ? "the look: pictures from the player's copy" : "the look: drawn");      // TMX_LOOK_DRAWN: for tests, as if the copy were not there
#endif
    game.rows((data / "user")); sound_outputs(); running = game_runs(); read_again(); Table table; State state(look_of_window(), texts(), &table, &rex::ui::VirtualKeyToString); menu = &state; state.AsWindow(); speak(); Canvas* c = new Canvas; canvas = c; state.Open(column(), false, seconds()); if (!make_window()) return 3; state.KeyDown(VirtualKey::kReturn, false, false, seconds()); state.KeyUp(VirtualKey::kReturn); act();      // the pages are open at once
    if (args.hidden) { say(std::format("window {} x {}", [] { RECT r; GetClientRect(window, &r); return r.right; }(), [] { RECT r; GetClientRect(window, &r); return r.bottom; }())); play(!args.script.empty() ? args.script : args.snap.empty() ? "say" : every_page()); say(std::format("the end, window {}", window ? "open" : "closed")); if (window) DestroyWindow(window); }
    else {
        static string taught; taught = ui::narrow((data / "user/controllers.txt").wstring()); if (fs::path list = home / "bin/gamecontrollerdb.txt"; fs::exists(list, e) && !_wgetenv(L"TMX_CONTROLLERS")) _wputenv_s(L"TMX_CONTROLLERS", list.c_str()); input::host.in_front = [] { return GetForegroundWindow() == window; }; input::host.free_pointer = true; input::host.own_mappings = [] { return taught.c_str(); }; input::set("nintendo_labels", pc::value("nintendo")); pads_on = input::start();
        SetTimer(window, 1, 1000, nullptr); if (pads_on) SetTimer(window, 2, 15, nullptr); paint_now(); ShowWindow(window, SW_SHOWNORMAL); SetForegroundWindow(window); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } if (pads_on) { input::quiet(); input::stop(); }
    }
    canvas = nullptr; delete c; menu = nullptr; return 0;
}
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    using namespace tmx::config; SetCurrentProcessExplicitAppUserModelID(game.id); int n = 0; wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 1; i < n; i++) {
        const wstring x = a[i], v = i + 1 < n ? a[i + 1] : L""; const auto u = [&] { return tmx::ui::narrow(v); }; if (x == L"--hidden") { args.hidden = true; continue; } if (i++ + 1 >= n) return 2;
        if (x == L"--data") args.data = v; else if (x == L"--snap") args.snap = v; else if (x == L"--language") args.language = u(); else if (x == L"--script") args.script = u(); else if (x == L"--log") args.log = _wfopen(v.c_str(), L"wb"); else if (x == L"--screen") swscanf(v.c_str(), L"%d,%d,%d", &args.dpi, &args.width, &args.height); else return 2;
    }
    if (!args.script.empty() || !args.snap.empty()) args.hidden = true; (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); const int r = run(); if (args.log) fclose(args.log); return r;
}
