#include "overlay.h"
#include "style.h"
#include "../src/pointer.h"
#include "../src/resources.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <windowsx.h>
#include <rex/ui/fonts_inter.h>
#include <ui/overlay/fps_overlay.h>
#include <ui/overlay/pause_menu_draw.h>
#include <ui/overlay/pause_menu_state.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/menu_cursor.h>
namespace tmx::ui::overlay {
using namespace rex::ui::pause_menu; using rex::ui::PauseMenuPad; using rex::ui::PauseMenuRow; using rex::ui::PauseMenuSettings; using rex::ui::VirtualKey;
static double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// ---- the table of options, as the shared menu wants it
struct PcSettings : PauseMenuSettings {
    Settings& s; explicit PcSettings(Settings& x) : s(x) {}
    std::vector<Row> Rows() override { std::vector<Row> r; for (auto& x : s.rows()) { Row y; y.key = x.option->key; y.page = x.option->page; y.label = x.option->label; y.help = x.option->help; if (!x.option->is_key && y.help.empty() && x.index >= 0) y.help = x.values[(size_t)x.index].tip; y.restart = !x.option->live; y.is_key = x.option->is_key; for (auto& v : x.values) y.choices.push_back(v.label); y.index = x.index; r.push_back(std::move(y)); } return r; }
    void Hold(bool h) override { s.hold(h); } void Choose(std::string_view k, int i) override { s.choose(k, i); } bool HasPendingChanges() override { return s.pending(); } void Apply() override { s.apply(); } void Revert() override { s.revert(); } bool HasDefaults() override { return true; } void RestoreDefaults() override { s.restore_defaults(); }
    void ChooseKey(std::string_view k, std::string_view b) override { std::string v(b); if (v.starts_with("Wheel")) {
#if TMX_INPUT_LAYER
        v = v == "WheelUp" ? "Wheel up" : "Wheel down";
#else
        return;                                                       // the wheel holds nothing down, so without the input layer it cannot be a button of the game
#endif
        } if (v == "LMB") v = key_from_vk(VK_LBUTTON); else if (v == "RMB") v = key_from_vk(VK_RBUTTON); else if (v == "MMB") v = key_from_vk(VK_MBUTTON); s.choose_value(k, v); }
};
std::unique_ptr<PauseMenuSettings> make_settings(Settings& s) { return std::make_unique<PcSettings>(s); }
std::vector<PauseMenuRow> make_rows(std::function<void()> resume, std::function<void()> quit) {
    std::vector<PauseMenuRow> r(3); r[0].id = "resume"; r[0].label = "Resume"; r[0].help = "Back to the game."; r[0].place = PauseMenuRow::Place::kResume; r[0].action = std::move(resume); r[1].id = "settings"; r[1].label = "PC Settings"; r[1].help = "Display, graphics, sound and controls of the PC version."; r[1].place = PauseMenuRow::Place::kSettings;
    r[2].id = "quit"; r[2].label = "Quit to Desktop"; r[2].help = "Closes the game."; r[2].confirm = "Progress since the last save is lost."; r[2].place = PauseMenuRow::Place::kQuit; r[2].stay_open = true; r[2].action = std::move(quit); return r;
}
// ---- one ImGui world for the overlay: fonts, menu, numbers
struct World {
    ImGuiContext* c; ImFont *plain, *strong; Drawer drawer; Painter painter; float font_scale = 0; rex::ui::PauseMenuStyle style = make_pause_style(); std::string title = resource(ID_FONT_TITLE); std::unique_ptr<rex::ui::PerfOverlay> numbers; Picture pic; Box dirty;
    World() {
        c = ImGui::CreateContext(); ImGui::SetCurrentContext(c); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset; ImFontConfig f; f.OversampleH = 2; plain = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 19, &f); strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 19, &f);
        rex::ui::perf_overlay::SetTheme(make_perf_theme()); rex::ui::perf_overlay::SetFontCallback([t = title](rex::ui::perf_overlay::Font& o) { o.name = "Anton"; o.ttf.assign(t.begin(), t.end()); return !t.empty(); });
    }
    ~World() { numbers.reset(); painter.Release(); ImGui::SetCurrentContext(c); drop_textures(); ImGui::DestroyContext(c); }
    void begin(int w, int h) { ImGui::SetCurrentContext(c); auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = 0.016f; ImGui::NewFrame(); }
    void menu(State& s, double t) {
        auto& io = ImGui::GetIO(); float scale = ScaleFor(io.DisplaySize.x, io.DisplaySize.y); if (scale != font_scale && !title.empty()) { rex::ui::perf_overlay::Font f; f.ttf.assign(title.begin(), title.end()); painter.SetGameFont(MakeFontSizes(f, style, scale)); font_scale = scale; }
        painter.SetPlainFonts(plain, strong); painter.Prepare(&drawer); s.UpdateLayout(io.DisplaySize.x, io.DisplaySize.y, painter); painter.Draw(ImGui::GetBackgroundDrawList(), s, s.Presence(t));
    }
    Box finish() {                                                    // the slow part: needs nobody's data any more
        auto& io = ImGui::GetIO(); int w = (int)io.DisplaySize.x, h = (int)io.DisplaySize.y; ImGui::Render(); ImDrawData* d = ImGui::GetDrawData(); serve_textures(d); if (pic.width != w || pic.height != h) { pic = Picture(w, h); dirty = {}; } for (int y = dirty.y0; y < dirty.y1; y++) std::fill(pic.row(y) + dirty.x0, pic.row(y) + dirty.x1, 0u); dirty = used(d, w, h); draw(d, pic); return dirty;
    }
};
Picture render(PauseMenuSettings* settings, int w, int h, const std::function<void(int)>& steps) { World o; State s(o.style, {}, settings, &rex::ui::VirtualKeyToString); s.Open(make_rows({}, {}), false, 0); (void)steps; o.begin(w, h); o.menu(s, 1); o.finish(); return o.pic; }
// ---- running
struct Finished { Picture px; Box at; u64 number = 0; bool any = false; };
static struct Running {
    Host host; std::unique_ptr<Settings> settings; std::unique_ptr<PauseMenuSettings> rows; std::unique_ptr<State> state; std::thread thread; std::condition_variable wake;
    std::mutex m;                                                     // the menu's state: the window's thread puts input in, ours does the rest
    bool stop = false, changed = false, want_open = false, want_close = false, told = false; float px = 0, py = 0;
    std::mutex swap; Finished front, ready; bool fresh = false;       // finished pictures: held only to exchange two pointers
}* run; static std::atomic<bool> visible, opened; static std::atomic<int> numbers; static std::atomic<u32> width, height; static std::atomic<u64> shown; static std::atomic<s64> shown_at;
static s64 ticks() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
void picture_shown() { shown_at = ticks(); shown++; if (numbers && run) run->wake.notify_one(); }
static void publish(Running& r, World& w, const Box& b, u64& number) {
    static thread_local Finished back; back.any = !b.empty(); back.at = b; back.number = ++number; if (back.any) { int bw = b.x1 - b.x0, bh = b.y1 - b.y0; if (back.px.width != bw || back.px.height != bh + 1) back.px = Picture(bw, bh + 1); std::fill(back.px.row(0), back.px.row(0) + bw, 0u); for (int y = 0; y < bh; y++) memcpy(back.px.row(y + 1), w.pic.row(b.y0 + y) + b.x0, (size_t)bw * 4); } std::lock_guard l(r.swap); std::swap(back, r.ready); r.fresh = true;
}
static void work(Running& r) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); std::unique_ptr<World> w; u64 number = 0; u32 lw = 0, lh = 0; int last_numbers = 0; bool pad_there = false, was_visible = false; LARGE_INTEGER f; QueryPerformanceFrequency(&f); std::vector<std::pair<s64, u64>> rate; u64 drawn_for = 0; rex::ui::FrameStats stats;
    for (std::unique_lock l(r.m);;) {
        State& s = *r.state; double t = clock_now(); int n = numbers; auto due = [&] { return r.stop || r.changed || r.want_open || r.want_close || width != lw || height != lh || numbers != n; };
        if (s.visible()) r.wake.wait_for(l, std::chrono::milliseconds(s.animating(t) ? 8 : pad_there ? 12 : 40), due); else if (n) { r.wake.wait_for(l, std::chrono::milliseconds(n == 2 ? 33 : 250), due); } else r.wake.wait(l, [&] { return due() && (width || r.stop); });
        if (r.stop) return; t = clock_now(); n = numbers; bool draw_it = r.changed || width != lw || height != lh || n != last_numbers; r.changed = false; std::vector<std::function<void()>> actions; bool covered = false; if (r.host.covered && (s.open() || r.want_open)) { l.unlock(); covered = r.host.covered(); l.lock(); }
        if (r.want_open && !s.open() && !covered) { if (r.host.before_open) r.host.before_open(); r.settings->load(); s.Open(make_rows({}, [&r] { if (r.host.quit) r.host.quit(); }), true, t); draw_it = true; if (r.host.opened && !r.told) { r.told = true; actions.push_back([&r] { r.host.opened(true); }); } } r.want_open = false; if (r.want_close) { s.Close(t); r.want_close = false; draw_it = true; }
        if (s.visible()) {
            draw_it |= s.animating(t); PauseMenuPad p; Family fam = Family::keys; bool label = false; l.unlock(); for (auto& a : actions) a(); actions.clear(); pad_there = r.host.pads && r.host.pads(p); if (r.host.family) fam = r.host.family(label); l.lock();
            draw_it |= s.SetDevice(fam == Family::xbox ? PromptDevice::kXbox : fam == Family::playstation ? PromptDevice::kPlayStation : fam == Family::nintendo ? PromptDevice::kNintendo : PromptDevice::kKeyboard, label); if (s.open()) { if (covered) s.ReleaseInput(); else draw_it |= s.Pad(p, t); } draw_it |= s.Tick(t);
        }
        for (auto& o : s.TakeOutputs()) if (o.kind == Output::Kind::kChosen && s.rows()[o.row].action) actions.push_back(s.rows()[o.row].action); opened = s.open(); visible = s.visible(); if (was_visible && !s.visible()) { draw_it = true; if (r.told) { r.told = false; actions.push_back([&r] { r.host.opened(false); }); } } was_visible = s.visible();
        if (n) {                                                      // the frame rate: pictures in the last second
            u64 have = shown; s64 at = shown_at; if (rate.empty() || rate.back().second != have) rate.push_back({ at, have }); while (rate.size() > 2 && rate.back().first - rate[1].first > f.QuadPart) rate.erase(rate.begin()); double span = rate.size() > 1 ? (double)(rate.back().first - rate.front().first) / f.QuadPart : 0; stats.frame_count = have; stats.fps = span > 0 && ticks() - at < 2 * f.QuadPart ? (rate.back().second - rate.front().second) / span : 0; stats.frame_time_ms = stats.fps > 0 ? 1000 / stats.fps : 0; static double hz = 60; if (r.host.refresh && (have & 63) == 0) hz = r.host.refresh(); stats.refresh_hz = hz; if (n == 2 && have != drawn_for) draw_it = true; else if (n == 1) { static double next = 0; if (t >= next) { next = t + 0.25; draw_it = true; } } }
        if (draw_it && width && height) {
            lw = width; lh = height; last_numbers = n; drawn_for = shown; if (!s.visible() && !n) { l.unlock(); if (w) { publish(r, *w, {}, number); w->painter.Release(); w->font_scale = 0; w->numbers.reset(); } } else {
                if (!w) { l.unlock(); w = std::make_unique<World>(); l.lock(); } if (n && !w->numbers) w->numbers = std::make_unique<rex::ui::PerfOverlay>(); if (!n) w->numbers.reset(); w->begin((int)lw, (int)lh); if (s.visible()) w->menu(s, t); l.unlock(); if (n) w->numbers->Draw(ImGui::GetForegroundDrawList(), stats, &w->drawer, w->strong, (float)lw, (float)lh, n == 2); publish(r, *w, w->finish(), number); }
        } else l.unlock();
        for (auto& a : actions) a(); l.lock();
    }
}
void start(Host h) {
    if (run) return; options_for_display(); auto* r = new Running; r->host = std::move(h); r->settings = std::make_unique<Settings>(r->host.settings_file); r->settings->applied = [r](const Option& o, const std::string& v) { if (o.key == "overlay") performance(v == "advanced" ? 2 : v == "basic"); if (r->host.changed) r->host.changed(o, v); }; r->rows = make_settings(*r->settings); r->state = std::make_unique<State>(make_pause_style(), rex::ui::PauseMenuTexts{}, r->rows.get(), &rex::ui::VirtualKeyToString); run = r; r->thread = std::thread([r] { work(*r); });
}
void stop() { Running* r = run; if (!r) return; { std::lock_guard l(r->m); r->stop = true; } r->wake.notify_all(); r->thread.join(); run = nullptr; delete r; visible = opened = false; }
static void ask(bool Running::* what) { if (!run) return; { std::lock_guard l(run->m); run->*what = true; } run->wake.notify_one(); }
void open() { ask(&Running::want_open); } void close() { ask(&Running::want_close); } void toggle() { opened ? close() : open(); } bool is_open() { return opened; }
void performance(int n) { numbers = std::clamp(n, 0, 2); if (run) run->wake.notify_one(); } int performance() { return numbers; }
bool cover(u32 w, u32 h, View& v) {
    if (!run) return false; if (w != width || h != height) { { std::lock_guard l(run->m); width = w; height = h; } run->wake.notify_one(); } std::lock_guard l(run->swap); if (run->fresh) { std::swap(run->front, run->ready); run->fresh = false; } auto& f = run->front; if (!f.any) return false; v = { f.px.px.data(), (u32)f.px.width, (u32)f.px.height, f.at.x0, f.at.y0, f.number }; return true;
}
bool over(const View& theirs, View& v) {                              // v: ours, then both. The result lives until the next call
    static Picture both; static u64 seen[2], number; s32 x0 = std::min(v.x, theirs.x), y0 = std::min(v.y, theirs.y), x1 = std::max(v.x + (s32)v.width, theirs.x + (s32)theirs.width), y1 = std::max(v.y + (s32)v.height - 1, theirs.y + (s32)theirs.height - 1); int w = x1 - x0, h = y1 - y0;
    auto lay = [](u32 s, u32 d) { u32 a = 255 - (s >> 24); if (a == 0) return s; u32 x = (d & 0xFF00FF) * a + 0x800080, y = (d >> 8 & 0xFF00FF) * a + 0x800080; x += x >> 8 & 0xFF00FF; y += y >> 8 & 0xFF00FF; return s + ((x >> 8 & 0xFF00FF) | (y & 0xFF00FF00)); };
    if (seen[0] != v.number || seen[1] != theirs.number || both.width != w || both.height != h + 1) { seen[0] = v.number; seen[1] = theirs.number; number++; u32 dark = theirs.pixels[0]; both = Picture(w, h + 1, 0); for (s32 y = 0; y < (s32)v.height - 1; y++) memcpy(both.row(v.y - y0 + y + 1) + (v.x - x0), v.pixels + (size_t)(y + 1) * v.width, (size_t)v.width * 4); if (dark) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { u32& p = both.row(y + 1)[x]; if (p) { u32 k = 255 - (dark >> 24), q = 0; for (int b = 0; b < 32; b += 8) q |= ((p >> b & 255) * k + 127) / 255 << b; p = q; } }      // what darkens the game darkens our part too
        both.row(0)[0] = dark; for (s32 y = 0; y < (s32)theirs.height - 1; y++) { u32* d = both.row(theirs.y - y0 + y + 1) + (theirs.x - x0); const u32* s = theirs.pixels + (size_t)(y + 1) * theirs.width; for (u32 x = 0; x < theirs.width; x++) d[x] = lay(s[x], d[x]); } }
    v = { both.px.data(), (u32)w, (u32)h + 1, x0, y0, number }; return true;
}
// ---- the window's messages
bool message(HWND h, UINT m, WPARAM a, LPARAM b, LRESULT& out) {
    if (!run) return false; Running& r = *run; bool first = !(b & 1 << 30); out = 0; if (m == WM_KEYDOWN && first && a == VK_F1) { toggle(); return true; } if (m == WM_KEYDOWN && first && a == VK_F2) { performance((numbers + 1) % 3); return true; } if (!visible && !(m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP)) return false;
    std::unique_lock l(r.m); State& s = *r.state; auto moved = [&](bool x) { if (x) { r.changed = true; l.unlock(); r.wake.notify_one(); } return true; }; double t = clock_now(); auto at = [&](bool real) { return s.PointerMove(r.px = (float)GET_X_LPARAM(b), r.py = (float)GET_Y_LPARAM(b), real); };
    switch (m) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN: { int k = (int)a; if (s.capturing_key()) { UINT scan = b >> 16 & 0xFF; bool ext = b >> 24 & 1; if (k == VK_SHIFT) k = (int)MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX); if (k == VK_CONTROL) k = ext ? VK_RCONTROL : VK_LCONTROL; if (k == VK_MENU) k = ext ? VK_RMENU : VK_LMENU; } auto v = (VirtualKey)k; bool alt = m == WM_SYSKEYDOWN && a != VK_MENU && a != VK_F10; if (!s.open() && first) s.KeyUp(v); if (!s.TakesKey(v, !first, alt)) return false; return moved(s.KeyDown(v, !first, alt, t)); }
    case WM_KEYUP: case WM_SYSKEYUP: s.KeyUp((VirtualKey)a); for (int k : { VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU }) if ((a == VK_SHIFT && (k == VK_LSHIFT || k == VK_RSHIFT)) || (a == VK_CONTROL && (k == VK_LCONTROL || k == VK_RCONTROL)) || (a == VK_MENU && (k == VK_LMENU || k == VK_RMENU))) s.KeyUp((VirtualKey)k); return false;       // never kept from the game: it may have seen the press before the menu came
    } if (!s.open()) return false;
    switch (m) {
    case WM_CHAR: return true; case WM_MOUSEMOVE: { static LPARAM before = -1; bool real = b != before; before = b; if (at(real)) { r.changed = true; r.wake.notify_one(); } return false; }      // passed on: the window hides and shows its pointer by it
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: SetCapture(h); at(false); return moved(s.PointerDown(m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK ? 0 : m == WM_RBUTTONDOWN || m == WM_RBUTTONDBLCLK ? 1 : 2, t) | true);
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: if (GetCapture() == h) { l.unlock(); ReleaseCapture(); l.lock(); } moved(s.PointerUp(m == WM_LBUTTONUP ? 0 : m == WM_RBUTTONUP ? 1 : 2, t)); return false;
    case WM_XBUTTONDOWN: { out = TRUE; auto k = (VirtualKey)(HIWORD(a) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2); if (!s.capturing_key()) return true; bool c = s.KeyDown(k, false, false, t); s.KeyUp(k); return moved(c); }
    case WM_MOUSEWHEEL: return moved(s.Wheel((float)GET_WHEEL_DELTA_WPARAM(a) / WHEEL_DELTA)); case WM_KILLFOCUS: s.ReleaseInput(); return false;
    case WM_SETCURSOR: { if (LOWORD(b) != HTCLIENT) return false; l.unlock(); RECT c; GetClientRect(h, &c); SetCursor(menu_cursor(rex::ui::MenuCursorHeight((uint32_t)std::max(c.bottom, 600L), 1), GetKeyState(VK_LBUTTON) < 0)); out = TRUE; return true; }
    } return false;
}
PauseMenuPad pad_from_bits(u32 b) {                                   // pads.h: SELECT L3 R3 START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRIANGLE CIRCLE CROSS SQUARE, then the sticks -x +x -y(up) +y
    PauseMenuPad p; static const u16 to[16] = { 0x20, 0x40, 0x80, 0x10, 1, 8, 2, 4, 0, 0, 0x100, 0x200, 0x8000, 0x2000, 0x1000, 0x4000 }; for (int i = 0; i < 16; i++) if (b >> i & 1) p.buttons |= to[i]; auto axis = [&](int lo, int hi) { return (int16_t)((b >> hi & 1) * 32767 - (b >> lo & 1) * 32767); }; p.left_x = axis(16, 17); p.left_y = axis(19, 18); return p;
}
}
