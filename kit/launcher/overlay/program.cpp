// See program.h. The window belongs to the renderer (runtime/src/surfaces.cpp); until its first picture is there, what is painted here lies in it (window_paint).
// Pictures of it for tests: TMX_STAGE_SHOT=FOLDER writes one whenever another step begins, and one a second while it runs. TMX_STAGE_WAIT=1: after an error a hidden window too waits for Enter or Esc.
#include "window.h"
#include "dialogs.h"
#include "../src/stage.h"
#include "program.h"
#include <condition_variable>
#include <mutex>
#include <thread>
int tmx_game_main(int argc, char** argv);                             // runtime/src/main.cpp
namespace tmx::rt { bool card_unused(); extern void (*program_ends)(int); extern bool (*program_stopped)(const char*); extern std::atomic<bool> tell_player; }
namespace tmx::one {
using namespace tmx::rt; namespace setup = rex::ui::setup;
double since_start() { FILETIME a, b, c, d, n; GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d); GetSystemTimePreciseAsFileTime(&n); auto v = [](FILETIME t) { return (u64)t.dwHighDateTime << 32 | t.dwLowDateTime; }; return (double)(v(n) - v(a)) / 1e7; }
void log(const std::string& s) { rt::log("%s", s.c_str()); }
static std::mutex m; static std::condition_variable wake; static ui::Scene scene; static ui::Picture front; static u64 wanted = 1; static std::atomic<bool> playing; static bool let_go, gone; static std::atomic<int> key; static std::thread painter; static void (*drawn)();      // m: all of these; wanted grows when there is something new to paint
static void changed() { wanted++; wake.notify_all(); }
static void put(HWND h, HDC d, int w, int t) {                        // the window's thread
    std::unique_lock l(m); if (front.width != w || front.height != t) { changed(); if (front.px.empty()) { RECT r{ 0, 0, w, t }; FillRect(d, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return; } } (void)h;
    BITMAPINFO i{}; i.bmiHeader = { sizeof(BITMAPINFOHEADER), front.width, -front.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }; if (front.width == w && front.height == t) SetDIBitsToDevice(d, 0, 0, (DWORD)w, (DWORD)t, 0, 0, 0, (UINT)t, front.px.data(), &i, DIB_RGB_COLORS); else StretchDIBits(d, 0, 0, w, t, 0, 0, front.width, front.height, front.px.data(), &i, DIB_RGB_COLORS, SRCCOPY);
}
static bool early(HWND h, UINT msg, WPARAM a, LPARAM b, LRESULT& r) {       // the window's thread, until the game listens to it (player.cpp)
    r = 0; if (msg == WM_CREATE) { for (int big : { 0, 1 }) if (HANDLE i = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON), GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_SHARED)) PostMessageW(h, WM_SETICON, big, (LPARAM)i); return false; }
    if (msg == WM_KEYDOWN && !(b & 1 << 30)) { if (a == VK_F11) { SendMessageW(h, WM_SYSKEYDOWN, VK_RETURN, 1 << 29); return true; } if (a == VK_ESCAPE || a == VK_RETURN || a == VK_SPACE) key = a == VK_ESCAPE ? VK_ESCAPE : VK_RETURN; } return false;
}
static void paint_all() {
    ui::StagePainter* p = new ui::StagePainter; u64 done = 0; RECT was{}; int shot = 0; double shot_at = -9; std::string shot_step; const char* folder = getenv("TMX_STAGE_SHOT"); for (;;) {
        HWND h = gpu::window(); RECT r{}; if (h) GetClientRect(h, &r); ui::Scene s; bool go; { std::unique_lock l(m); wake.wait_for(l, std::chrono::milliseconds(50), [&] { return wanted != done || let_go; }); if (let_go) { delete p; p = new ui::StagePainter; let_go = false; gone = true; wake.notify_all(); } go = wanted != done || r.right != was.right || r.bottom != was.bottom; done = wanted; s = scene; }
        if (gpu::window_drawn()) { delete p; { std::lock_guard l(m); front = {}; } rt::log("the game's first picture came %.0f ms after the start of the program", since_start() * 1000); if (drawn) drawn(); return; }
        if (playing && gpu::window_asked() && !saves_running() && card_unused()) finish(0, "the window was closed before the game had begun"); if (!go || r.right < 1 || r.bottom < 1) continue;
        was = r; ui::Picture x = p->paint(s, r.right, r.bottom); if (folder && (s.step + s.title + s.error != shot_step || since_start() - shot_at > 1)) { shot_at = since_start(); shot_step = s.step + s.title + s.error; char n[32]; snprintf(n, sizeof n, "/stage_%03d.png", shot++); std::string f = folder; f += n; std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, f.data(), (int)f.size(), w.data(), (int)w.size()); ui::save_png(w, x); }
        { std::lock_guard l(m); front.px.swap(x.px); front.width = x.width; front.height = x.height; } if (h) InvalidateRect(h, nullptr, FALSE);
    }
}
void open(bool full, int w, int h) {
    if (const char* x = getenv("TMX_WINDOW"); x && *x && !atoi(x)) return; if (painter.joinable()) return; if (const char* x = getenv("TMX_NULL_GPU"); x && atoi(x)) return; gpu::window_hooks.message = early; gpu::window_paint = put; if (!gpu::window_open(full, (u32)w, (u32)h)) return; rt::log("the window is there %.0f ms after the start of the program", since_start() * 1000); painter = std::thread(paint_all);
}
void name_window(const wchar_t* n) { if (HWND h = gpu::window()) SetPropW(h, n, (HANDLE)1); }
struct Context : setup::StepContext { std::atomic<bool> stop = false; std::mutex lock; double from = 0, share = 1, all = 0; std::string detail; void Progress(double f) override { std::lock_guard l(lock); all = from + std::clamp(f, 0.0, 1.0) * share; } void Detail(std::string s) override { std::lock_guard l(lock); detail = std::move(s); } bool Cancelled() const override { return stop; } };
End work(Work& w) {
    bool window = painter.joinable(); auto tell = [&](ui::Scene s) { std::lock_guard l(m); scene = std::move(s); changed(); }; End end = End::done; double sum = 0; for (auto& s : w.steps) sum += s.weight; key = 0;
    for (bool again = true; again;) {
        again = false; w.error.clear(); Context c; std::atomic<int> at = 0; std::atomic<bool> over = false; std::string error; std::thread t([&] { (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED); double before = 0; for (size_t i = 0; i < w.steps.size() && error.empty(); i++) { { std::lock_guard l(c.lock); c.from = before / sum; c.share = w.steps[i].weight / sum; c.all = c.from; c.detail.clear(); } at = (int)i; error = c.Cancelled() ? "Stopped." : w.steps[i].run(c); before += w.steps[i].weight; } CoUninitialize(); over = true; });
        ui::LeftClock clock; int left = -1; double looked = 0; bool skip = false; while (!over) {
            ui::Scene s; { std::lock_guard l(c.lock); s.done = c.all; s.detail = c.detail; } double now = since_start(); if (now - looked > 1) { looked = now; left = clock.look(now, s.done); } s.left = left; s.title = w.title; s.step = w.steps[(size_t)at.load()].label; s.hint = c.stop ? "Stopping ..." : w.may_skip ? "Esc: play now, the rest is made while you play" : "It can be stopped: it goes on from there next time"; tell(s);
            if (window && gpu::window_asked()) { c.stop = true; end = End::closed; } if (w.may_skip && key.exchange(0) == VK_ESCAPE) { c.stop = true; skip = true; } Sleep(100);
        } t.join(); if (end == End::closed) break; if (error.empty()) { end = End::done; break; } if (skip) { end = End::skipped; break; } w.error = error; rt::log("%s: %s", w.title.c_str(), error.c_str()); end = End::failed; if (w.may_skip || !window || (getenv("TMX_HIDDEN_WINDOW") && !getenv("TMX_STAGE_WAIT"))) { if (window) { ui::Scene s; s.title = w.title; s.error = error; s.hint = "Enter: try again     Esc: close"; tell(s); Sleep(300); } break; }
        ui::Scene s; s.title = "That did not work"; s.error = error; s.hint = "Enter: try again     Esc: close"; tell(s); for (key = 0;;) { Sleep(30); int k = key.exchange(0); if (gpu::window_asked() || k == VK_ESCAPE) { end = End::closed; break; } if (k == VK_RETURN) { again = true; break; } }
    }
    if (window) { std::unique_lock l(m); if (end == End::done || end == End::skipped || w.may_skip) scene = {}; let_go = true; gone = false; changed(); wake.wait_for(l, std::chrono::seconds(5), [] { return gone; }); } return end;       // the painter's fonts are given back before the performance overlay makes its own: both use one ImGui
}
int engine(int argc, char** argv) { return tmx_game_main(argc, argv); }
void listen(Calls c) { program_ends = c.ends; program_stopped = c.stopped; drawn = c.drawn; }
void failed(const char* why) { rt::stop("%s", why); }
void play() {
    playing = true; if (painter.joinable() && !getenv("TMX_SECONDS") && !getenv("TMX_HIDDEN_WINDOW")) tell_player = true;       // the renderer says the same, but much later: a game that fails while it loads would just be gone
    if (painter.joinable()) painter.detach(); static char name[] = "tmx"; static char* a[] = { name, nullptr }; tmx_game_main(1, a); finish(0, "the game has ended");
}
}
