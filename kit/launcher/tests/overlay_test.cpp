// The menu over the game and the performance overlay: the checks of our other ports, our own of the glue (a window off the screen that gets posted messages), and pictures of every page.
//   overlay_test PICTURES_FOLDER
#include "pause/host.h"
#include "overlay/overlay.h"
#include "overlay/style.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <rex/ui/fonts_inter.h>
using namespace tmx; using namespace tmx::ui; namespace ov = tmx::ui::overlay; using rex::ui::PauseMenuPad;
Host::Host() { ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; ImFontConfig c; c.OversampleH = c.OversampleV = 1; normal = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 18, &c); strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 18, &c); }
Host::~Host() { drop_textures(); ImGui::DestroyContext(); }
int Host::Frame(rex::ui::pause_menu::State& s, rex::ui::pause_menu::Painter& p, int w, int h, double now, Picture* onto) {
    auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = 1 / 60.0f; ImGui::NewFrame(); p.SetPlainFonts(normal, strong); p.Prepare(&drawer); s.UpdateLayout((float)w, (float)h, p); auto* l = ImGui::GetBackgroundDrawList(); p.Draw(l, s, s.Presence(now)); int n = l->VtxBuffer.Size; ImGui::Render(); serve_textures(ImGui::GetDrawData()); if (onto) draw(ImGui::GetDrawData(), *onto); return n;
}
#if TMX_INPUT_LAYER
static const char *const KEY = "key_forward", *const LEFT_BUTTON = "Left mouse button";
#else
static const char *const KEY = "key_square", *const LEFT_BUTTON = "Mouse1";
#endif
static int checks, failed; static void check(bool ok, const char* what, int line) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s\n", line, what); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
// The drawing itself: edges to the pixel, mixing of colours, the clip rectangle, a slanted edge's area
static void drawing(Host& host) {
    auto& io = ImGui::GetIO(); io.DisplaySize = { 100, 60 }; io.DeltaTime = 1 / 60.0f; ImGui::NewFrame(); auto* l = ImGui::GetBackgroundDrawList(); l->Flags = 0; l->AddRectFilled({ 10, 10 }, { 20, 15 }, IM_COL32(255, 0, 0, 255)); l->AddRectFilled({ 30, 10 }, { 40, 15 }, IM_COL32(255, 255, 255, 128)); l->PushClipRect({ 50, 10 }, { 55, 15 }); l->AddRectFilled({ 40, 0 }, { 80, 40 }, IM_COL32(0, 255, 0, 255)); l->PopClipRect(); l->AddTriangleFilled({ 60, 10 }, { 90, 10 }, { 60, 40 }, IM_COL32(0, 0, 255, 255)); ImGui::Render(); serve_textures(ImGui::GetDrawData()); Picture p(100, 60, 0xFF000000); draw(ImGui::GetDrawData(), p);
    int red = 0, half = 0, green = 0, blue = 0, other = 0; for (u32 c : p.px) { c &= 0xFFFFFF; if (c == 0xFF0000) red++; else if (c == 0x0000FF) blue++; else if (c == 0x00FF00) green++; else if (std::abs((int)(c & 255) - 128) < 2 && (c & 255) == (c >> 8 & 255) && (c & 255) == (c >> 16)) half++; else if (c) other++; }
    CHECK(red == 50 && half == 50 && green == 25); CHECK(std::abs(blue + other / 2 - 450) < 20); CHECK((p.row(10)[10] & 0xFFFFFF) == 0xFF0000 && !(p.row(10)[9] & 0xFFFFFF) && !(p.row(9)[10] & 0xFFFFFF) && (p.row(14)[19] & 0xFFFFFF) == 0xFF0000 && !(p.row(15)[19] & 0xFFFFFF) && !(p.row(14)[20] & 0xFFFFFF)); (void)host;
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) { LRESULT r; if (ov::message(h, m, a, b, r)) return r; return DefWindowProcW(h, m, a, b); }
static std::string pictures; static Picture back;
struct Calls { std::mutex m; std::string log; void add(const std::string& s) { std::lock_guard l(m); log += s + " "; } std::string take() { std::lock_guard l(m); return std::exchange(log, ""); } } calls;
static std::atomic<int> family; static std::atomic<u32> held; static std::atomic<bool> covered, pad_there;
static void pump(double seconds) { auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds); do { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(2); } while (std::chrono::steady_clock::now() < end); }
static Picture shot(int w, int h, const char* name) {                 // what the graphics card would show: the game's picture, darkened, and the overlay on it
    ov::View v; bool any = ov::cover((u32)w, (u32)h, v); Picture p = back.px.empty() ? Picture(w, h, 0xFF606870) : scaled(back, w, h); if (any) for (u32 y = 0; y + 1 < v.height; y++) for (u32 x = 0; x < v.width; x++) { u32 s = v.pixels[(size_t)(y + 1) * v.width + x], &d = p.row(v.y + (int)y)[v.x + (int)x]; u32 a = 255 - (s >> 24), q = 0; for (int b = 0; b < 32; b += 8) q |= std::min(255u, (s >> b & 255) + ((d >> b & 255) * a + 127) / 255) << b; d = q; } if (name) save_png(widen(pictures + "/" + name + ".png"), p); return p;
}
static bool same(const Picture& a, const Picture& b) { return a.px == b.px; }
static void press(HWND h, int k) { PostMessageW(h, WM_KEYDOWN, (WPARAM)k, 1); PostMessageW(h, WM_KEYUP, (WPARAM)k, 1 | 3u << 30); pump(0.06); }
int main(int n, char** a) {
    pictures = n > 1 ? a[1] : "."; CreateDirectoryA(pictures.c_str(), nullptr); if (n > 2) load_picture(widen(a[2]), back); { Host h; failed += RunChecks(h); drawing(h); }
    // the adapter between our table and the menu
    std::wstring file = widen(pictures + "/settings.ini"); DeleteFileW(file.c_str()); { Settings s(file); s.save(); auto m = ov::make_settings(s); size_t count = m->Rows().size(); CHECK(count == s.rows().size() && count > 20); auto value = [&](const char* k) { for (auto& r : s.rows()) if (r.option->key == k) return s.value(*r.option); return std::string("?"); };
        m->Hold(true); m->Choose("vsync", 0); CHECK(m->HasPendingChanges() && value("vsync") == "0"); { Settings other(file); std::string v; other.ini.find("picture", "vsync", v); CHECK(v == "1"); } m->Revert(); CHECK(!m->HasPendingChanges() && value("vsync") == "1"); m->ChooseKey(KEY, "LMB"); CHECK(value(KEY) == LEFT_BUTTON); m->ChooseKey(KEY, "WheelUp"); CHECK(value(KEY) == (TMX_INPUT_LAYER ? "Wheel up" : LEFT_BUTTON)); m->ChooseKey(KEY, "LMB"); m->Apply(); m->Hold(false); { Settings other(file); std::string v; other.ini.find("keys", KEY + 4, v); CHECK(v == LEFT_BUTTON); } m->RestoreDefaults(); CHECK(value(KEY) == "W"); s.save(); }
    auto p = ov::pad_from_bits(1u << 14 | 1u << 4 | 1u << 16 | 1u << 18); CHECK(p.buttons == (0x1000 | 1) && p.left_x < -30000 && p.left_y > 30000); p = ov::pad_from_bits(1u << 3 | 1u << 13 | 1u << 10 | 1u << 19); CHECK(p.buttons == (0x10 | 0x2000 | 0x100) && p.left_y < -30000);
    // the real thing: thread, window messages, finished pictures
    ov::Host h; h.settings_file = file; h.pads = [](PauseMenuPad& p) { p = ov::pad_from_bits(held); return pad_there.load(); }; h.family = [](bool&) { return (Family)family.load(); }; h.opened = [](bool b) { calls.add(b ? "opened" : "closed"); }; h.covered = [] { return covered.load(); }; h.quit = [] { calls.add("quit"); }; h.changed = [](const Option& o, const std::string& v) { calls.add(o.key + "=" + v); }; h.refresh = [] { return 60.0; };
    ov::View v; CHECK(!ov::cover(1280, 720, v)); ov::open(); ov::start(h); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"overlay_test"; RegisterClassW(&c); HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, -20000, 0, 1280, 720, nullptr, nullptr, c.hInstance, nullptr);
    CHECK(!ov::cover(1280, 720, v)); pump(0.2); CHECK(!ov::cover(1280, 720, v) && !ov::is_open()); Picture nothing = shot(1280, 720, nullptr);
    press(w, VK_F1); pump(0.4); CHECK(ov::is_open() && calls.take() == "opened "); Picture menu = shot(1280, 720, "menu_keys"); CHECK(!same(menu, nothing)); u64 number = (ov::cover(1280, 720, v), v.number); pump(0.3); ov::cover(1280, 720, v); CHECK(v.number == number);      // nothing moves: nothing is drawn or sent again
    press(w, VK_DOWN); Picture second = shot(1280, 720, "menu_settings_focus"); CHECK(!same(second, menu)); press(w, VK_RETURN); for (int i = 0; i < 6; i++) { char name[32]; snprintf(name, 32, "settings_%d", i); shot(1280, 720, name); press(w, 'E'); }
    press(w, VK_HOME); press(w, VK_ESCAPE); CHECK(ov::is_open()); press(w, VK_DOWN); press(w, VK_RETURN); shot(1280, 720, "quit_question"); press(w, VK_ESCAPE); CHECK(ov::is_open() && calls.take().empty()); press(w, VK_ESCAPE); pump(0.4); CHECK(!ov::is_open() && calls.take() == "closed " && !ov::cover(1280, 720, v));
    // a controller: what is held when it opens does nothing, cross chooses
    pad_there = true; family = 1; held = 1u << 14; ov::open(); pump(0.4); CHECK(ov::is_open()); held = 0; pump(0.05); shot(1280, 720, "menu_playstation"); family = 2; pump(0.05); shot(1280, 720, "menu_xbox"); family = 3; pump(0.05); shot(1280, 720, "menu_switch"); held = 1u << 14; pump(0.05); held = 0; pump(0.4); CHECK(!ov::is_open() && calls.take() == "opened closed "); family = 0; pad_there = false;
    // a setting changed in the menu is saved after the question
    ov::open(); pump(0.3); press(w, VK_DOWN); press(w, VK_RETURN); press(w, VK_LEFT); press(w, VK_RIGHT); press(w, VK_DOWN); press(w, VK_DOWN); press(w, VK_LEFT); shot(1280, 720, "setting_changed"); press(w, VK_ESCAPE); shot(1280, 720, "apply_question"); press(w, VK_RETURN); pump(0.1); { std::string log = calls.take(); CHECK(log.find("=") != log.npos); printf("changed: %s\n", log.c_str()); } ov::close(); pump(0.4); calls.take();
    // the mouse, and a question of the system in front
    ov::open(); pump(0.3); auto lp = [](int x, int y) { return (LPARAM)(y << 16 | x); }; Picture before = shot(1280, 720, nullptr); PostMessageW(w, WM_MOUSEMOVE, 0, lp(200, 300)); pump(0.05); PostMessageW(w, WM_MOUSEMOVE, 0, lp(200, 302)); pump(0.08); CHECK(!same(before, shot(1280, 720, "mouse_over"))); covered = true; pump(0.1); Picture still = shot(1280, 720, nullptr); held = 1u << 6; pad_there = true; pump(0.2); CHECK(same(still, shot(1280, 720, nullptr))); held = 0; covered = false; pad_there = false; press(w, VK_ESCAPE); pump(0.3); CHECK(!ov::is_open()); covered = true; ov::open(); pump(0.2); CHECK(!ov::is_open()); covered = false; calls.take();
    // numbers in the corner
    for (int mode : { 1, 2 }) { ov::performance(mode); for (int i = 0; i < 90; i++) { ov::picture_shown(); pump(i % 30 == 7 ? 0.045 : 0.014); ov::cover(1920, 1080, v); } pump(0.3); shot(1920, 1080, mode == 1 ? "numbers_basic" : "numbers_advanced"); CHECK(ov::cover(1920, 1080, v) && v.width < 500 && v.height < 260); }
    // both at once: the numbers and a message of the console's system
    { std::vector<u32> px(100 * 41, 0xFF20C020); px[0] = 0x80000000; ov::View theirs{ px.data(), 100, 41, 10, 20, 7 }, both; ov::cover(1920, 1080, both); u32 w0 = both.width; CHECK(ov::over(theirs, both) && both.x == 10 && both.width > w0 && both.pixels[0] == 0x80000000 && both.pixels[(size_t)(20 - both.y + 1) * both.width] == 0xFF20C020); u64 k = both.number; ov::cover(1920, 1080, both); ov::over(theirs, both); CHECK(both.number == k); }
    ov::performance(0); pump(0.2); CHECK(!ov::cover(1920, 1080, v)); int sizes[][2] = { { 1280, 800 }, { 1920, 1080 }, { 3440, 1440 }, { 3840, 2160 } }; for (auto& z : sizes) { ov::cover((u32)z[0], (u32)z[1], v); ov::open(); pump(0.7); press(w, VK_DOWN); press(w, VK_RETURN); pump(0.2); char name[32]; snprintf(name, 32, "size_%d", z[0]); shot(z[0], z[1], name); ov::close(); pump(0.4); }
    // it can be ended in the middle of anything, again and again
    ov::open(); pump(0.05); ov::stop(); CHECK(!ov::cover(1280, 720, v)); for (int i = 0; i < 20; i++) { ov::start(h); ov::cover(1280, 720, v); ov::open(); Sleep(i); ov::stop(); } CHECK(!ov::is_open()); DestroyWindow(w); printf("%d checks of the glue, %d failures in all\n", checks, failed); return failed != 0;
}
