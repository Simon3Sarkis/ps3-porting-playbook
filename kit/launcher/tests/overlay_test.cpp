// The performance overlay, with a window off the screen that gets posted messages: F2, the numbers, a message of the console's system over them, and that no other key does anything (F1 opened a menu until 25 December 2026).
//   overlay_test PICTURES_FOLDER [PICTURE OF THE GAME [LETTERING OF THE GAME, .ttf]]
#include "overlay/overlay.h"
#include "overlay/panel.h"
#include "src/options.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <rex/ui/virtual_key.h>
using namespace tmx; using namespace tmx::ui; namespace ov = tmx::ui::overlay;
static int checks, failed; static void check(bool ok, const char* what, int line) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s\n", line, what); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) { LRESULT r; if (ov::message(h, m, a, b, r)) return r; return DefWindowProcW(h, m, a, b); }
static std::string pictures; static Picture back;
static void pump(double seconds) { auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds); do { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(2); } while (std::chrono::steady_clock::now() < end); }
static Picture shot(int w, int h, const char* name) {                 // what the graphics card would show: the game's picture, darkened, and the overlay on it
    ov::View v; bool any = ov::cover((u32)w, (u32)h, v); Picture p = back.px.empty() ? Picture(w, h, 0xFF606870) : scaled(back, w, h); if (any) for (u32 y = 0; y + 1 < v.height; y++) for (u32 x = 0; x < v.width; x++) { u32 s = v.pixels[(size_t)(y + 1) * v.width + x], &d = p.row(v.y + (int)y)[v.x + (int)x]; u32 a = 255 - (s >> 24), q = 0; for (int b = 0; b < 32; b += 8) q |= std::min(255u, (s >> b & 255) + ((d >> b & 255) * a + 127) / 255) << b; d = q; } if (name) save_png(widen(pictures + "/" + name + ".png"), p); return p;
}
static bool same(const Picture& a, const Picture& b) { return a.px == b.px; }
static void press(HWND h, int k) { PostMessageW(h, WM_KEYDOWN, (WPARAM)k, 1); PostMessageW(h, WM_KEYUP, (WPARAM)k, 1 | 3u << 30); pump(0.06); }
int main(int n, char** a) {
    pictures = n > 1 ? a[1] : "."; CreateDirectoryA(pictures.c_str(), nullptr); if (n > 2) load_picture(widen(a[2]), back); static std::string lettering; static std::atomic<bool> letters_there; ov::Host h{ [] { return 60.0; }, [] { return letters_there ? lettering : std::string(); } };
    // first of all, while no size of the window is known yet: the numbers are on from the start and the panel has news before the first picture: the first picture must never have to wait for that (issue 1 of the second game.0.1, a black screen for ever), nor for a slow answer about the display
    { for (int mode : { 3, 1, 2 }) { static std::atomic<int> done; done = 0; ov::performance(mode); ov::start({ [] { Sleep(400); return 60.0; }, {} }); Sleep(20); ov::panel(nullptr); Sleep(320); const auto t = std::chrono::steady_clock::now(); CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { ov::View x; ov::cover(1280, 720, x); done = 1; for (int i = 0; i < 40; i++) { ov::picture_shown(); ov::cover(1280 + (i & 1) * 2, 720, x); Sleep(10); } done = 2; return 0; }, nullptr, 0, nullptr));
        while (!done && std::chrono::steady_clock::now() - t < std::chrono::seconds(5)) Sleep(1); const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); CHECK(done && s < 0.1); if (!done) { printf("the first picture waits for ever, mode %d\n%d checks of the overlay, %d failures\n", mode, checks, failed); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); }
        while (done != 2) Sleep(1); const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); CHECK(all < 0.9); pump(0.8); { ov::View x; CHECK(ov::cover(1280, 720, x)); } ov::stop(); } ov::performance(0); }
    ov::View v; CHECK(!ov::cover(1280, 720, v)); ov::start(h); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"overlay_test"; RegisterClassW(&c); HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, -20000, 0, 1280, 720, nullptr, nullptr, c.hInstance, nullptr);
    CHECK(!ov::cover(1280, 720, v)); pump(0.2); CHECK(!ov::cover(1280, 720, v)); Picture nothing = shot(1280, 720, nullptr);
    // every key but F2 goes on to the game and changes nothing
    for (int k = 1; k < 255; k++) if (k != VK_F2) for (UINT m : { WM_KEYDOWN, WM_KEYUP, WM_SYSKEYDOWN, WM_SYSKEYUP }) { LRESULT r; CHECK(!ov::message(w, m, (WPARAM)k, 1, r)); } for (UINT m : { WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_MOUSEWHEEL, WM_SETCURSOR, WM_CHAR }) { LRESULT r; CHECK(!ov::message(w, m, 0, 0, r)); }
    press(w, VK_F1); pump(0.4); CHECK(!ov::cover(1280, 720, v) && ov::performance() == 0 && same(nothing, shot(1280, 720, nullptr)));
    // F2 goes round; held down it does it once
    press(w, VK_F2); pump(0.3); CHECK(ov::performance() == 3); PostMessageW(w, WM_KEYDOWN, VK_F2, 1 | 1u << 30); pump(0.05); CHECK(ov::performance() == 3); press(w, VK_F2); pump(0.3); CHECK(ov::performance() == 1 && ov::cover(1280, 720, v)); press(w, VK_F2); CHECK(ov::performance() == 2); press(w, VK_F2); pump(0.3); CHECK(ov::performance() == 0 && !ov::cover(1280, 720, v));
    // numbers in the corner
    for (int mode : { 1, 2 }) { ov::performance(mode); for (int i = 0; i < 90; i++) { ov::picture_shown(); pump(i % 30 == 7 ? 0.045 : 0.014); ov::cover(1920, 1080, v); } pump(0.3); shot(1920, 1080, mode == 1 ? "numbers_basic" : "numbers_advanced"); CHECK(ov::cover(1920, 1080, v) && v.width < 500 && v.height < 260); }
    // the counter: one line without a box, at the right above, inside the picture of 16:9 also in a window that is higher; the game's letters come later than the counter, as in the game
    if (n > 3) { FILE* f = _wfopen(widen(a[3]).c_str(), L"rb"); CHECK(f); if (f) { char b[65536]; for (size_t k; (k = fread(b, 1, sizeof b, f)) > 0;) lettering.append(b, k); fclose(f); } }
    ov::performance(3); struct Size { u32 w, h; const char* name; }; bool lettered = false; Picture ours;
    for (auto [W, H, name] : { Size{ 1920, 1080, "counter" }, Size{ 1280, 800, "counter_deck" }, Size{ 3440, 1440, "counter_wide" }, Size{ 3840, 2160, "counter_4k" }, Size{ 1280, 720, "counter_small" } }) {
        for (int i = 0; i < 45; i++) { ov::picture_shown(); pump(0.0145); ov::cover(W, H, v); } pump(0.3); Picture p = shot((int)W, (int)H, name); CHECK(ov::cover(W, H, v)); const s32 h16 = std::min<s32>(H, W * 9 / 16), top = ((s32)H - h16) / 2; CHECK(v.y >= top && v.y + (s32)v.height - 1 <= top + h16 / 10 && v.height < h16 / 20u && v.x > (s32)W * 3 / 4 && v.x + (s32)v.width <= (s32)W); int clear = 0, solid = 0; for (u32 i = v.width; i < v.width * v.height; i++) { clear += !(v.pixels[i] >> 24); solid += v.pixels[i] >> 24 == 255; } CHECK(clear > solid && solid > 20);
        if (!lettered) { ours = p; lettered = true; letters_there = true; pump(0.4); for (int i = 0; i < 25; i++) { ov::picture_shown(); pump(0.0145); } pump(0.3); Picture q = shot((int)W, (int)H, "counter_game"); if (!lettering.empty()) CHECK(!same(ours, q)); } }
    { ov::cover(1280, 720, v); pump(2.6); ov::cover(1280, 720, v); }      // no picture for two seconds: no number is made up
    CHECK(!ov::cover(1280, 720, v)); ov::performance(2); ov::cover(1920, 1080, v); for (int i = 0; i < 30; i++) { ov::picture_shown(); pump(0.0145); ov::cover(1920, 1080, v); } pump(0.3); ov::cover(1920, 1080, v);
    // both at once: the numbers and a message of the console's system
    { std::vector<u32> px(100 * 41, 0xFF20C020); px[0] = 0x80000000; ov::View theirs{ px.data(), 100, 41, 10, 20, 7 }, both; ov::cover(1920, 1080, both); u32 w0 = both.width; CHECK(ov::over(theirs, both) && both.x == 10 && both.width > w0 && both.pixels[0] == 0x80000000 && both.pixels[(size_t)(20 - both.y + 1) * both.width] == 0xFF20C020); u64 k = both.number; ov::cover(1920, 1080, both); ov::over(theirs, both); CHECK(both.number == k); }
    ov::performance(0); pump(0.3); CHECK(!ov::cover(1920, 1080, v)); ov::performance(1); for (int size : { 1280, 3440, 3840 }) { ov::cover((u32)size, 1440, v); pump(0.4); CHECK(ov::cover((u32)size, 1440, v) && v.x + (s32)v.width <= size); }
    // it can be ended in the middle of anything, again and again
    ov::stop(); CHECK(ov::cover(1280, 720, v) == false); for (int i = 0; i < 20; i++) { ov::performance(i % 4); ov::start(h); ov::cover(1280, 720, v); ov::performance(2); Sleep((DWORD)i); ov::stop(); } DestroyWindow(w); printf("%d checks of the overlay, %d failures\n", checks, failed); return failed != 0;
}
