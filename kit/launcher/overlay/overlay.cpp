#include "overlay.h"
#include "panel.h"
#include "style.h"
#include "world.h"
#include "../src/pointer.h"
#include "../src/resources.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <ui/overlay/fps_overlay.h>
namespace tmx::ui::overlay {
static double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Numbers : World {
    std::string title = resource(ID_FONT_TITLE); std::unique_ptr<rex::ui::PerfOverlay> numbers;
    Numbers() { rex::ui::perf_overlay::SetTheme(make_perf_theme()); rex::ui::perf_overlay::SetFontCallback([t = title](rex::ui::perf_overlay::Font& o) { o.name = "Anton"; o.ttf.assign(t.begin(), t.end()); return !t.empty(); }); }
    ~Numbers() { numbers.reset(); panel_let_go(); }
};
// The counter: where and how, in parts of a picture of 16:9 and in pixels of one that is 720 high. A game that wants it otherwise says so in its look.h: #define TMX_LOOK_COUNTER and inline Counter counter_look()
#ifndef TMX_LOOK_COUNTER
struct Counter { float right, base, size; uint32_t colour, shadow; }; inline Counter counter_look() { return { 0.975f, 0.058f, 20, 0xF2F2F0, 0x000000 }; }
#endif
static void draw_counter(Numbers& w, ImFont* f, float W, float H, double fps) {
    if (fps <= 0) return; const Counter c = counter_look(); const float h = std::min(H, W * 9 / 16), u = h / 720, size = std::max(c.size * u, 12.f), x1 = W * c.right, y1 = (H - h) / 2 + h * c.base; char t[24]; snprintf(t, sizeof t, "%.0f FPS", fps); if (!f) f = w.strong;
    const auto box = f->CalcTextSizeA(size, FLT_MAX, 0, t); const ImVec2 at(std::round(x1 - box.x), std::round(y1 - size * 0.8f)); auto col = [](uint32_t rgb, int a) { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, a); }; auto* d = ImGui::GetForegroundDrawList(); const float s = std::max(1.f, std::round(1.5f * u));
    d->AddText(f, size, { at.x + s, at.y + s }, col(c.shadow, 200), t); d->AddText(f, size, at, col(c.colour, 255), t);
}
// A small word in the other upper corner, as long as something is on that the player should not forget (tricks.h)
static std::string signed_; static std::atomic<unsigned> sign_news;     // under Running::m
static void draw_sign(Numbers& w, ImFont* f, const std::string& t, float W, float H) {
    const Counter c = counter_look(); const float h = std::min(H, W * 9 / 16), u = h / 720, size = std::max(c.size * 0.7f * u, 11.f), x = (W - std::min(W, H * 16 / 9)) / 2 + std::min(W, H * 16 / 9) * (1 - c.right), y = (H - h) / 2 + h * c.base; if (!f) f = w.strong; const float s = std::max(1.f, std::round(u));
    const ImVec2 at(std::round(x), std::round(y - size * 0.8f)); auto* d = ImGui::GetForegroundDrawList(); d->AddText(f, size, { at.x + s, at.y + s }, IM_COL32(c.shadow >> 16 & 255, c.shadow >> 8 & 255, c.shadow & 255, 130), t.c_str()); d->AddText(f, size, at, IM_COL32(c.colour >> 16 & 255, c.colour >> 8 & 255, c.colour & 255, 170), t.c_str());
}
struct Finished { Picture px; Box at; u64 number = 0; bool any = false; };
static struct Running {
    Host host; std::thread thread; std::condition_variable wake; std::mutex m; bool stop = false;
    std::mutex swap; Finished front, ready; bool fresh = false;       // finished pictures: held only to exchange two pointers
}* run; static std::atomic<int> numbers; static std::atomic<u32> width, height; static std::atomic<u64> shown; static std::atomic<s64> shown_at;
static s64 ticks() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
void picture_shown() { shown_at = ticks(); shown++; if (numbers && run) run->wake.notify_one(); }
static void publish(Running& r, Numbers& w, const Box& b, u64& number) {
    static thread_local Finished back; back.any = !b.empty(); back.at = b; back.number = ++number; if (back.any) { int bw = b.x1 - b.x0, bh = b.y1 - b.y0; if (back.px.width != bw || back.px.height != bh + 1) back.px = Picture(bw, bh + 1); std::fill(back.px.row(0), back.px.row(0) + bw, 0u); for (int y = 0; y < bh; y++) memcpy(back.px.row(y + 1), w.pic.row(b.y0 + y) + b.x0, (size_t)bw * 4); } std::lock_guard l(r.swap); std::swap(back, r.ready); r.fresh = true;
}
static void work(Running& r) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); std::unique_ptr<Numbers> w; u64 number = 0; u32 lw = 0, lh = 0; int last_numbers = 0; LARGE_INTEGER f; QueryPerformanceFrequency(&f); std::vector<std::pair<s64, u64>> rate; u64 drawn_for = 0; double next = 0, hz = 60; ImFont* game_type = nullptr; std::string game_letters; Numbers* asked = nullptr; rex::ui::FrameStats stats; auto panel_news = [] { return tmx::ui::overlay::panel_news() + sign_news.load(); }; unsigned drawn_panel = panel_news(); bool had = false; panel_wake = [] { if (run) { { std::lock_guard l(run->m); } run->wake.notify_one(); } };
    for (std::unique_lock l(r.m);;) {
        int n = numbers; auto due = [&] { return r.stop || numbers != n || (width && height && (width != lw || height != lh || panel_news() != drawn_panel)); };      /* without a size nothing can be drawn, so nothing is due: a wait that comes back at once never lets go of the lock, and cover() needs it to say the size (black for ever at the start, 29 December 2026) */ if (n) r.wake.wait_for(l, std::chrono::milliseconds(n == 2 ? 33 : 250), due); else r.wake.wait(l, [&] { return r.stop || (width && (numbers != n || n != last_numbers || panel_news() != drawn_panel || (had && (width != lw || height != lh)))); });
        if (r.stop) return; n = numbers; const unsigned news = panel_news(); bool draw_it = width != lw || height != lh || n != last_numbers || news != drawn_panel;
        if (n) {                                                      // the frame rate: pictures in the last second
            u64 have = shown; s64 at = shown_at; if (rate.empty() || rate.back().second != have) rate.push_back({ at, have }); while (rate.size() > 2 && rate.back().first - rate[1].first > f.QuadPart) rate.erase(rate.begin()); double span = rate.size() > 1 ? (double)(rate.back().first - rate.front().first) / f.QuadPart : 0; stats.frame_count = have; stats.fps = span > 0 && ticks() - at < 2 * f.QuadPart ? (rate.back().second - rate.front().second) / span : 0;
            stats.frame_time_ms = stats.fps > 0 ? 1000 / stats.fps : 0; if (r.host.refresh && width && (have & 63) == 0) { l.unlock(); hz = r.host.refresh(); l.lock(); }      /* asks Windows: never with the lock, the graphics thread may want it */ stats.refresh_hz = hz; if (n == 2 && have != drawn_for) draw_it = true; else if (n != 2) if (double t = clock_now(); t >= next) { next = t + 0.25; draw_it = true; }
        }
        if (!draw_it || !width || !height) continue; lw = width; lh = height; last_numbers = n; drawn_for = shown; drawn_panel = news; const std::string sign = signed_; const bool side = panel_there(), with_sign = !sign.empty(); had = side || with_sign; l.unlock();
        if (!n && !side && !with_sign) { if (w) { publish(r, *w, {}, number); w->numbers.reset(); } } else { if (!w) w = std::make_unique<Numbers>(); if ((n == 3 || with_sign) && (asked != w.get() || !game_type)) { asked = w.get(); game_type = nullptr; game_letters = r.host.letters ? r.host.letters() : ""; if (!game_letters.empty()) { ImGui::SetCurrentContext(w->c); ImFontConfig own; own.FontDataOwnedByAtlas = false; own.OversampleH = 2; game_type = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(game_letters.data(), (int)game_letters.size(), 20, &own); } }
            if (n == 3) w->numbers.reset(); else if (n && !w->numbers) w->numbers = std::make_unique<rex::ui::PerfOverlay>(); w->begin((int)lw, (int)lh); if (with_sign) draw_sign(*w, game_type, sign, (float)lw, (float)lh); if (side) panel_draw(*w, (float)lw, (float)lh); if (n == 3) draw_counter(*w, game_type, (float)lw, (float)lh, stats.fps); else if (n) w->numbers->Draw(ImGui::GetForegroundDrawList(), stats, &w->drawer, w->strong, (float)lw, (float)lh, n == 2); publish(r, *w, w->finish(), number); } l.lock();
    }
}
void start(Host h) { if (run) return; auto* r = new Running; r->host = std::move(h); run = r; r->thread = std::thread([r] { work(*r); }); }
void stop() { Running* r = run; if (!r) return; { std::lock_guard l(r->m); r->stop = true; } r->wake.notify_all(); r->thread.join(); run = nullptr; delete r; }
void performance(int n) { { std::unique_lock<std::mutex> l; if (run) l = std::unique_lock(run->m); numbers = std::clamp(n, 0, 3); } if (run) run->wake.notify_one(); } int performance() { return numbers; }
void sign(const std::string& t) { if (!run) return; { std::lock_guard l(run->m); signed_ = t; sign_news++; } run->wake.notify_one(); }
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
bool message(HWND, UINT m, WPARAM a, LPARAM b, LRESULT& out) { if (!run || m != WM_KEYDOWN || a != VK_F2 || (b & 1 << 30)) return false; out = 0; static constexpr int then[4] = { 3, 2, 0, 1 }; performance(then[numbers & 3]); return true; }      // the window's messages
}
