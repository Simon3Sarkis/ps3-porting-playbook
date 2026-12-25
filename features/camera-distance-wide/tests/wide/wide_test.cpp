// runtime/src/wide.cpp without the game: made up functions of the game write down what they are given. wide_test CASE   (every case is a process of its own, because wide_start works once)
//   What is looked at is where a thing ends up on the finished picture, in points of a 720 high one (or 1280 wide, if it is higher than 16:9).
#include "wide.cpp"
#if __has_include("input.h")                                       // the input layer: settings.cpp asks it for its part of the file
#include "input.h"
#else
#include "pads.h"
#endif
#include <array>
#include <cstdarg>
namespace tmx { Fn** g_code; u32 g_code_begin = 0x10000, g_code_words = 0x9BB000 / 4; }
namespace tmx::rt {
u8* g; Paths paths; std::atomic<float> picture_shape{ 0 }, window_shape{ 0 }; static double now_ = 1; double seconds() { return now_; }
void log(const char*, ...) {} [[noreturn]] void stop(const char* f, ...) { puts(f); exit(3); } void settings_wrong(const std::string&) {}
std::vector<std::string> settings_apply(const std::string& text, bool to_environment); std::string settings_defaults();
}
#if __has_include("input.h")
namespace tmx::input { std::vector<Option> options() { return {}; } bool set(const std::string&, const std::string&) { return true; } const char* target_name(Target) { return "cross"; } }
#else
namespace tmx::rt { std::vector<KeyBinding> key_bindings; int pad_input_named(const std::string&) { return 0; } const char* pad_input_name(PadInput) { return "cross"; } }
#endif
#include "hooks_case.inc"                                             // how the translator begins a function that may be taken over: static void f_case(Ppu&, u8*)
using namespace tmx; using namespace tmx::rt; static u32 failed;
#define CHECK(x, ...) do { if (!(x)) { failed++; printf("WRONG (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
struct Call { double f[8]; float rect[4]; u32 colour; u8 pad; }; static std::vector<Call> calls; static float A = 0.5625f;      // A: height / width of the finished picture
static void rec(Ppu& c, u8* m) { Call k; for (int i = 0; i < 8; i++) k.f[i] = c.f[i]; for (int i = 0; i < 4; i++) k.rect[i] = lf(m + kRect + 4 * i); k.colour = (u32)ld32(m + 0x1A27750); k.pad = c.pad0; calls.push_back(k); c.pad0 = 0; }
static void nothing(Ppu& c, u8*) { c.pad0 = 0; }
static Fn*& at(u32 a) { return g_code[(a - g_code_begin) / 4]; }
static void set(const char* n, const char* v) { _putenv_s(n, v); }
static Ppu& cpu() { static Ppu* c = new Ppu{}; *c = Ppu{}; return *c; }
static void plane(float x = 0, float y = 0, float w = 1280, float h = 720) { float v[] = { x, y, w, h }; for (int i = 0; i < 4; i++) sf(g + kRect + 4 * i, kBig + v[i]); }
static void go(const char* aspect, const char* hud = "centre", const char* fov = "1") { set("TMX_ASPECT", aspect); set("TMX_HUD", hud); set("TMX_FOV", fov); wide_start(); A = shape; }
// where a point of the plane is seen: `y` direction or not; in points
static double seen(const Call& k, double v, bool y = false) { double from = k.rect[y] - kBig, size = k.rect[2 + y] - kBig, all = y ? (up ? 1280 * A : 720) : (up ? 1280 : 720 / A); return (v - from) / size * all; }
static bool near_(double a, double b, double e = 0.9) { return fabs(a - b) < e; }     // the plane's numbers are kept in halves (2^23 + n)
static void box(u32 f, double x, double y, double w, double h, u32 lr = 0x12345678) { Ppu& c = cpu(); c.lr = lr; c.f[1] = x; c.f[2] = y; c.f[3] = w; c.f[4] = h; calls.clear(); at(f)(c, g); }
static const double W() { return 720 / A; }

static void t_plain() {                                               // 16:9: nothing at all is taken over
    std::vector<Fn*> old(g_code, g_code + g_code_words); std::vector<u8> mem(g + 0x10000, g + 0x1B00000); go("16:9"); CHECK(!memcmp(old.data(), g_code, old.size() * 8), "a function was taken over"); CHECK(!memcmp(mem.data(), g + 0x10000, mem.size()), "the game's memory was changed"); CHECK(picture_shape == 0, "the shape");
    set("TMX_WINDOW", "0"); go("auto"); CHECK(!memcmp(old.data(), g_code, old.size() * 8), "without a window"); go("1.78:1"); CHECK(!memcmp(old.data(), g_code, old.size() * 8), "nearly 16:9");
}
static void t_still() {                                               // aspect = auto and a 16:9 window: the functions are taken over, but each of the game's gets exactly what it was given, and leaves exactly what it left
    static std::vector<std::pair<Ppu, std::vector<u8>>> got; static const u32 kMem = 0x1B00000; auto old = std::vector<Fn*>(g_code, g_code + g_code_words); Fn* all = [](Ppu& c, u8* m) { c.pad0 = 0; got.push_back({ c, std::vector<u8>(m + 0x10000, m + kMem) }); for (int i = 0; i < 40; i++) m[0x70000 + i]++; c.f[1] = 0.25; c.r[3] = 0x77; };
    go("auto"); for (auto& h : hooks()) *h.before = all; window_shape = 16 / 9.f; u32 seed = 1, n = 0; auto next = [&] { return seed = seed * 1664525 + 1013904223, seed >> 8; };
    for (auto& h : hooks()) for (int round = 0; round < 3; round++) {
        Ppu& c = cpu(); for (int i = 3; i < 13; i++) c.r[i] = 0x80000 + (next() & 0xFFFC); for (int i = 0; i < 32; i++) c.f[i] = (float)(next() % 100000) / 64; c.lr = std::array<u32, 6>{ 0x3DFC2C, 0x5C3A78, 0x137C5C, 0xA9534, 0x6BFB64, 0x1234 }[next() % 6]; if (round == 1) c.f[1] = c.f[2] = 0, c.f[3] = 1280, c.f[4] = 720; if (h.at == 0x6C04B8) c.f[1] = 0.5625;
        for (u32 i = 0; i < 0x10000; i += 4) st32(g + 0x80000 + i, next() << 8 | next() & 255); Ppu before = c; auto mem = std::vector<u8>(g + 0x10000, g + kMem); got.clear(); at(h.at)(c, g); CHECK(got.size() == 1, "%06X: called %d times", h.at, (int)got.size()); if (got.size() != 1) continue; auto& [k, seen_] = got[0]; now_ += 0.2; n++;
        CHECK(!memcmp(k.r, before.r, sizeof k.r) && !memcmp(k.f, before.f, sizeof k.f) && k.lr == before.lr, "%06X gets other registers", h.at); CHECK(seen_ == mem, "%06X gets other memory", h.at); for (int i = 0; i < 40; i++) mem[0x60000 + i]++; CHECK(!memcmp(mem.data(), g + 0x10000, mem.size()), "%06X: other memory afterwards", h.at); CHECK(c.f[1] == 0.25 && c.r[3] == 0x77, "%06X: another result", h.at);
    } CHECK(n > 150 && picture_shape == 0, "%u calls", n);
}
static void t_numbers() {
    CHECK(height_by_width(16 / 9.f) == 0.5625f && height_by_width(1.77f) == 0.5625f && height_by_width(1366 / 768.f) == 0.5625f, "near 16:9"); CHECK(near_(height_by_width(1.6f), 0.625, 1e-6) && height_by_width(4 / 3.f) != 0.75f && height_by_width(4 / 3.f) < 0.75f && height_by_width(1) < 0.75f, "4:3 must not become the layout for old sets"); CHECK(height_by_width(9) == 0.2f, "the widest");
    go("21:9"); CHECK(near_(1 / shape, 7 / 3., 1e-5) && picture_shape == 0, "told before the game asked"); Ppu& c = cpu(); calls.clear(); c.f[1] = 0.5625; at(0x6C04B8)(c, g); CHECK(near_(calls[0].f[1], 3 / 7., 1e-6) && near_(picture_shape, 7 / 3., 1e-5), "the start"); c.f[1] = 0.75; calls.clear(); at(0x6C04B8)(c, g); CHECK(calls[0].f[1] == 0.75, "4:3 of the console");
}
static void things(bool edge) {
    const double w = W(), mid = (w - 1280) / 2; const u32 boxes[] = { 0x6A6830, 0x6A6EC0, 0x6A92E8, 0x6A9A58, 0x6AA160, 0x6AA980 };
    for (u32 f : boxes) for (double x : { 20., 300., 540., 1000., 1180. }) { double wide = 80; box(f, x, 50, wide, 40); CHECK(calls.size() == 1 && calls[0].pad == 1, "%X called", f); auto& k = calls[0]; double want = !edge ? mid : x < 280 ? 0 : x > 920 ? w - 1280 : mid; CHECK(near_(seen(k, x), x + want), "%X at %g is seen at %g, not %g", f, x, seen(k, x), x + want); CHECK(near_(seen(k, x + wide) - seen(k, x), wide, 0.1), "%X: the width", f); CHECK(near_(seen(k, 50, true), 50, 0.01), "%X: the height", f); }
    CHECK(lf(g + kRect) == kBig && lf(g + kRect + 8) == kBig + 1280, "the plane was not put back");
    box(0x6A6830, 0, 0, 1280, 720); CHECK(calls.size() == 1 && seen(calls[0], 0) == 0 && near_(seen(calls[0], 1280), w, 0.01), "a fade covers all");
    for (u32 lr : { 0x3DFC2Cu, 0x1DCBA4u, 0x3E6BD8u, 0x3EBDA8u }) { st32(g + 0x1A27750, 0x11223344); box(0x6A92E8, 0, 0, 1280, 720, lr); CHECK(calls.size() == 2 && calls[0].colour == 0xFF && near_(seen(calls[0], 0), 0, 0.01) && near_(seen(calls[0], calls[0].f[3]), w, 0.01), "black behind the video %X", lr); CHECK(calls.size() == 2 && calls[1].colour == 0x11223344 && near_(seen(calls[1], 0), mid) && near_(seen(calls[1], 1280), mid + 1280), "the video %X keeps its shape", lr); }
    for (u32 lr : { 0x6BFB64u, 0x359828u }) { box(0x6A92E8, 0, 0, 1280, 720, lr); CHECK(calls.size() == 1 && near_(seen(calls[0], 0), mid), "the picture while loading"); }
    { Ppu& c = cpu(); c.f[1] = 30; c.f[3] = 50; c.f[5] = 90; calls.clear(); at(0x6A76E0)(c, g); CHECK(near_(seen(calls[0], 90) - seen(calls[0], 30), 60, 0.1) && near_(seen(calls[0], 30), 30 + (edge ? 0 : mid)), "a triangle"); }
    { Ppu& c = cpu(); calls.clear(); at(0x583F78)(c, g); CHECK(near_(seen(calls[0], 0), mid), "583F78 stays in the middle"); }
    pictures = pictures + 9; box(0x6A92E8, 20, 50, 80, 40, 0x5F640C); CHECK(near_(seen(calls[0], 20), 20 + mid), "the pause menu stays together"); pictures = pictures + 9;
    plane(0, 0, 640, 720); { box(0x6A92E8, 200, 50, 80, 40); auto& k = calls[0]; double s = (k.rect[2] - kBig) / 640; CHECK(near_(1 / s, squeeze, 1e-3), "half a screen"); box(0x6A92E8, 0, 0, 640, 720); CHECK(calls[0].rect[2] == kBig + 640, "a fade over half a screen"); } plane();
}
static void t_centre() { go("21:9"); wide_start(); for (auto& h : hooks()) CHECK(*h.before != h.f, "%X: asked for twice, it would call itself", h.at); things(false); } static void t_edges() { go("32:9", "edges"); things(true); }
static void t_high() {                                                // 16:10: more above and below, so y
    go("16:10"); double mid = (1280 * A - 720) / 2; box(0x6A92E8, 100, 50, 200, 40); CHECK(near_(seen(calls[0], 50, true), 50 + mid) && near_(seen(calls[0], 90, true), 90 + mid) && near_(seen(calls[0], 100), 100, 0.01), "a box in a higher picture"); box(0x6A92E8, 0, 0, 1280, 720, 0x3DFC2C); CHECK(calls.size() == 2 && near_(seen(calls[1], 0, true), mid), "a video in a higher picture");
}
static void letters() { st32(g + 0x196AFA0, 0); g[0x196AFA4] |= 1; sf(g + 0xF6BBEC, 1); sf(g + 0x196AF34, 1); u32 p = 0x1970000 - 20506 - 2 + 10 * 65; st16(g + p + 6, 10); st16(g + p + 8, 0); st16(g + p + 10, 0); for (u32 i = 0; i < 40; i++) st16(g + 0x20000 + 2 * i, 65); }      // "AAAA...", each 10 wide
static Call text_at(double x, u32 n, u32 how) { letters(); st32(g + 0x196AFA4, (u32)ld32(g + 0x196AFA4) & ~(3u << 28) | how << 28); Ppu& c = cpu(); c.f[1] = x; c.f[2] = 100; c.r[5] = 0x20000; c.r[6] = n; calls.clear(); at(0x685B50)(c, g); return calls[0]; }
static void t_texts() {
    go("21:9", "edges"); double w = W(), mid = (w - 1280) / 2, right = w - 1280; Call k = text_at(1230, 20, 1); CHECK(near_(seen(k, 1230), 1230 + right), "to the left of 1230"); k = text_at(640, 40, 2); CHECK(near_(seen(k, 640), 640 + mid), "a long line in the middle"); k = text_at(20, 40, 0); CHECK(near_(seen(k, 20), 20), "from the left edge on");
    k = text_at(700, 36, 1); CHECK(near_(seen(k, 700), 700 + mid), "ends in the middle"); k = text_at(900, 30, 1); CHECK(near_(seen(k, 900), 900 + mid), "600 to 900 is the middle too"); letters(); st16(g + 0x20000 + 10, 10); CHECK(text_width(g, 0x20000, 40) == 340, "the longest line"); CHECK(text_width(g, 0x20000, 5) == 50, "five letters");
}
static void t_level() {                                               // the parts of one sign over a car: all are moved with the place of the first, so they stay together, and the place is that of the car
    go("21:9", "edges"); static double xs[3] = { 100, 130, 900 }; Fn* f = [](Ppu& c, u8* m) { c.pad0 = 0; for (double x : xs) { c.f[1] = x; c.f[2] = 9; c.f[3] = 20; c.f[4] = 10; c.lr = 1; at(0x6A92E8)(c, m); } }; for (auto& h : hooks()) if (h.at == 0x9B8D0 || h.at == 0xD6778 || h.at == 0xD76E0) *h.before = f;
    for (u32 a : { 0x9B8D0u, 0xD6778u, 0xD76E0u }) { calls.clear(); at(a)(cpu(), g); CHECK(calls.size() == 3, "drawn"); double s = W() / 1280; CHECK(near_(seen(calls[0], 110), 110 * s, 1.2), "%X stands at %g, the car is at %g", a, seen(calls[0], 110), 110 * s); CHECK(near_(seen(calls[1], 130) - seen(calls[0], 100), 30, 1.2), "%X falls apart", a); CHECK(near_(seen(calls[2], 910), 910 * s, 1.2), "%X: the next car", a); }
}
static void t_names() {                                               // the name of a car stands over the car, a message stays where the others are
    for (const char* hud : { "centre", "edges" }) {
        go("21:9", hud); for (auto& h : hooks()) if (h.at == 0x687008) *h.before = [](Ppu& c, u8* m) { c.pad0 = 0; c.lr = 0x687088; at(0x6A92E8)(c, m); }; double s = W() / 1280;
        auto name = [&](u32 f, u32 lr) { Ppu& c = cpu(); c.lr = lr; c.f[1] = 1000; c.f[2] = 200; c.f[3] = 60; c.f[4] = 10; calls.clear(); at(f)(c, g); CHECK(calls.size() == 1, "once"); return seen(calls[0], 1030); };
        for (u32 lr : { 0xB58C0u, 0xB607Cu, 0xB6120u }) CHECK(near_(name(0x687008, lr), 1030 * s, 1.2), "a name (%s), %X: seen at %g", hud, lr, name(0x687008, lr)); for (u32 lr : { 0xB57CCu, 0xB6284u }) CHECK(near_(name(0x6A92E8, lr), 1030 * s, 1.2), "a mark (%s), %X", hud, lr);
        double other = name(0x6A92E8, 1); CHECK(!near_(other, 1030 * s, 9), "a sign elsewhere"); for (u32 lr : { 0xB6AA0u, 0xB4C90u, 0xD0000u }) CHECK(near_(name(0x687008, lr), other) && near_(name(0x6A92E8, lr), other), "a message (%s), %X", hud, lr);
    }
}
static void views(std::vector<std::array<float, 4>> v) { st32(g + 0x1A41514, v.size()); for (u32 i = 0; i < v.size(); i++) for (u32 k = 0; k < 4; k++) sf(g + 0x1A41520 + 16 * i + 4 * k, kBig + v[i][k]); }
static void t_split() {                                               // more players: every thing stays where it was in its own piece of the screen
    go("21:9"); double w = W(); auto look = [&](double x, double y, double wide, double high, double middle, const char* what, u32 lr = 1) { box(0x6A92E8, x, y, wide, high, lr); CHECK(near_(seen(calls[0], x), middle * w / 1280 + x - middle), "%s: at %g, not %g", what, seen(calls[0], x), middle * w / 1280 + x - middle); };
    pictures = 10; views({ { 0, 0, 1024, 360 }, { 256, 360, 1024, 360 } }); look(100, 300, 60, 30, 512, "the first player's sign"); look(400, 600, 60, 30, 768, "the second player's sign"); look(1030, 10, 200, 120, 1152, "the first radar"); look(1023, 7, 4, 120, 1152, "its frame, a point over the border"); look(1016, 125, 12, 12, 1152, "a corner, half over the border"); look(1024, -1.5, 8, 12, 1152, "a corner of it"); look(10, 370, 200, 120, 128, "the second radar"); look(12, 358.5, 12, 12, 128, "a corner of it"); look(591, 345, 96, 30, 640, "the clock on the border");
    { Ppu& c = cpu(); c.f[1] = 1024; c.f[2] = 4; c.f[3] = 1032; c.f[4] = 10; c.f[5] = 1032; c.f[6] = -1; calls.clear(); at(0x6A76E0)(c, g); CHECK(near_(seen(calls[0], 1024), 1152 * w / 1280 - 128), "a triangle of the first radar"); } CHECK(near_(seen(text_at(1041, 9, 0), 1041), 1152 * w / 1280 - 111), "the score");
    plane(256, 360, 1024, 360); box(0x6A92E8, 700, 400, 60, 30); CHECK(near_(calls[0].rect[0] - kBig + (calls[0].rect[2] - kBig) / 2, 768, 1), "drawn into one player's piece only"); plane(); look(300, 202, 600, 24, 640, "the pause menu", 0x5F640C); look(100, 300, 60, 30, 640, "and what else is there then"); pictures = 14; look(100, 300, 60, 30, 512, "after the pause menu");
    views({ { 0, 0, 640, 360 }, { 640, 0, 640, 360 }, { 0, 360, 640, 360 }, { 640, 360, 640, 360 } }); look(700, 50, 60, 30, 960, "the second of four"); look(100, 500, 60, 30, 320, "the third of four"); look(600, 100, 80, 30, 640, "over the border"); views({ { 0, 0, 1280, 720 } }); look(100, 300, 60, 30, 640, "one player");
}
static void t_split_high() { go("16:10"); pictures = 10; views({ { 0, 0, 1024, 360 }, { 256, 360, 1024, 360 } }); double h = 1280 * A; box(0x6A92E8, 100, 300, 60, 30); CHECK(near_(seen(calls[0], 300, true), h / 4 + 120), "the first player's sign"); box(0x6A92E8, 10, 400, 60, 30); CHECK(near_(seen(calls[0], 400, true), h * 3 / 4 - 140), "the second radar"); box(0x6A92E8, 591, 345, 96, 30); CHECK(near_(seen(calls[0], 345, true), h / 2 - 15), "the clock"); }
static void solid(float* got, u32 from, u32 lr, float ax, float ay);
static void t_four_high() {                                           // four players at 16:10: the game draws into each view by itself; the four sides of the radar's frame stay together
    go("16:10", "edges"); pictures = 10; views({ { 0, 0, 640, 360 }, { 640, 0, 640, 360 }, { 0, 360, 640, 360 }, { 640, 360, 640, 360 } }); plane(0, 0, 640, 360); auto side = [&](float x, float y, float wide, float high) { box(0x6A92E8, x, y, wide, high); return calls[0]; };
    Call top = side(8.7f, 17.7f, 113.4f, 4), low = side(8.7f, 127.1f, 113.4f, 4), left = side(8.7f, 21.7f, 4, 105.4f); plane(); for (int k = 0; k < 4; k++) CHECK(near_(top.rect[k], low.rect[k], 1e-3) && near_(top.rect[k], left.rect[k], 1e-3), "number %d of the plane: %g %g %g", k, top.rect[k] - kBig, low.rect[k] - kBig, left.rect[k] - kBig);
    float p[2]; sf(g + 0x1A41584, shape); st32(g + 0x1A41574, 0x51000); sf(g + 0x51000 + 804, 65); solid(p, 0xC3284, 0x137C5C, 0.5f, 1.2f); CHECK(near_(p[1], 1, 1e-4), "a solid sign near the lower edge: %g", p[1]);
}
static void t_split_edges() { go("21:9", "edges"); double w = W(), s = w / 1280; pictures = 10; views({ { 0, 0, 1024, 360 }, { 256, 360, 1024, 360 } }); box(0x6A92E8, 1023, 7, 4, 120); double a = seen(calls[0], 1023); box(0x6A92E8, 1273, 7, 4, 120); CHECK(near_(seen(calls[0], 1273) - a, 250), "the two sides of the radar's frame: %g", seen(calls[0], 1273) - a); box(0x6A92E8, 280, 600, 60, 30); CHECK(near_(seen(calls[0], 280), 256 * s + 24), "at the left edge of the second view"); }
static u8* camera(float view, float angle) { u8* p = g + 0x30000; memset(p, 0, 900); sf(p + 800, view); sf(p + 804, angle); p[824] = 1; return p; }
static float angle(u32 f, float view, float a) { u8* p = camera(view, a); Ppu& c = cpu(); c.r[3] = 0x30000; at(f)(c, g); CHECK(p[825] || view == 0.5625f, "%X: the matrices", f); return lf(p + 812); }
static void t_camera() {
    go("21:9", "centre", "1.2"); for (u32 f : { 0x680978u, 0x680B48u, 0x680A20u, 0x6808B8u }) CHECK(near_(angle(f, shape, 90), 0.5625 * 1.2, 1e-4), "%X: as high as in 16:9, times 1.2, but %g", f, lf(g + 0x30000 + 812)); CHECK(near_(lf(g + 0x137AF4), 1 / 1.2, 1e-6) && near_(lf(g + 0xD6D30), 1 / 1.2, 1e-6), "the solid signs come nearer");
    u8* p = camera(shape, 90); p[824] = 0; Ppu& c = cpu(); c.r[3] = 0x30000; at(0x6808B8)(c, g); CHECK(!p[825] && !lf(p + 812), "a camera with its own height");
}
static void t_lights() {                                               // cameras that do not draw to the screen: a light with its shadow, a missile. A light that sees more would light more than on the console
    go("21:9", "centre", "1.3"); for (float own : { 1.f, 0.5f, 0.75f }) for (u32 f : { 0x680978u, 0x680B48u, 0x680A20u, 0x6808B8u }) { u8* p = camera(own, 90); sf(p + 812, own); Ppu& c = cpu(); c.r[3] = 0x30000; at(f)(c, g); CHECK(lf(p + 800) == own && lf(p + 812) == own && !p[825], "%X: a camera of the shape %g was changed", f, own); }
    float part = shape * 0.625f; sf(g + 0x1A41584, part); CHECK(near_(angle(0x6808B8, part, 90), 0.5625 * 0.625 * 1.3, 1e-4), "one player's part of the screen: %g", lf(g + 0x30000 + 812));
}
static void t_menu() {                                                // the settings are changed while the game runs
    at(0x6C02C0) = nothing; std::vector<Fn*> old(g_code, g_code + g_code_words); go("16:9"); CHECK(!memcmp(old.data(), g_code, old.size() * 8), "nothing yet"); for (const char* v : { "wide", "", "16:0", "16:9x" }) CHECK(!wide_set("aspect", v), "aspect %s", v); CHECK(!wide_set("fov", "3") && !wide_set("fov", "x") && !wide_set("hud", "left") && !wide_set("vsync", "1"), "not understood");
    CHECK(wide_set("hud", "centre") && wide_set("fov", "1") && wide_set("aspect", "16:9") && !memcmp(old.data(), g_code, old.size() * 8), "the same as before: nothing is taken over"); auto picture = [&] { Ppu& c = cpu(); at(0x65E838)(c, g); }; auto camera_ = [&](float s) { u8* p = camera(s, 90); sf(p + 812, s); Ppu& c = cpu(); c.r[3] = 0x30000; at(0x6808B8)(c, g); return lf(p + 812); };
    CHECK(wide_set("fov", "1.3") && camera_(0.5625f) == 0.5625f, "not in the middle of a picture"); picture(); CHECK(near_(camera_(0.5625f), 0.5625 * 1.3, 1e-4) && near_(lf(g + 0x137AF4), 1 / 1.3, 1e-6) && near_(lf(g + 0xD6D30), 1 / 1.3, 1e-6), "the field of view"); wide_set("fov", "1"); picture(); { Ppu& c = cpu(); c.r[3] = 0x30000; at(0x6808B8)(c, g); } CHECK(near_(lf(g + 0x30000 + 812), 0.5625, 1e-6) && lf(g + 0x137AF4) == 1, "and back");
    CHECK(wide_set("aspect", "21:9"), "21:9"); picture(); now_ += 0.3; picture(); CHECK(near_(1 / shape, 7 / 3., 1e-5) && near_(picture_shape, 7 / 3., 1e-5), "another shape"); A = shape; box(0x6A92E8, 20, 50, 80, 40); CHECK(near_(seen(calls[0], 20), 20 + (W() - 1280) / 2), "in the middle"); wide_set("hud", "edges"); picture(); box(0x6A92E8, 20, 50, 80, 40); CHECK(near_(seen(calls[0], 20), 20), "at the edge");
    window_shape = 1.6f; wide_set("aspect", "auto"); picture(); now_ += 0.3; picture(); CHECK(near_(1 / shape, 1.6, 1e-5), "auto"); wide_set("aspect", "16:9"); picture(); now_ += 0.3; picture(); CHECK(shape == 0.5625f && picture_shape == 0, "back to 16:9"); A = shape; box(0x6A92E8, 20, 50, 80, 40); CHECK(calls[0].rect[0] == kBig && calls[0].rect[2] == kBig + 1280, "as it was");
}
static void t_camera_high() { go("16:10"); CHECK(near_(angle(0x6808B8, shape, 90), 0.625, 1e-4), "as wide as in 16:9"); }
static void t_window() {                                              // auto: the window changes its shape while the game runs
    static int divided; divided = 0; at(0x6C02C0) = [](Ppu& c, u8*) { divided++; c.r[3] = 99; }; go("auto"); CHECK(shape == 0.5625f, "at first"); Ppu& c = cpu(); auto picture = [&] { c.r[3] = 5; calls.clear(); at(0x65E838)(c, g); CHECK(c.r[3] == 5 && calls.size() == 1, "the game goes on as if nothing had been"); }; picture(); CHECK(shape == 0.5625f && !divided, "no window yet");
    window_shape = 2.4f; picture(); now_ += 0.1; picture(); window_shape = 2.5f; picture(); now_ += 0.2; picture(); CHECK(shape == 0.5625f && !divided, "while the window is being pulled"); now_ += 0.1; picture(); CHECK(near_(1 / shape, 2.5, 1e-5) && divided == 1 && near_(picture_shape, 2.5, 1e-5) && lf(g + 0x1A41580) == shape, "it stands still"); picture(); CHECK(divided == 1, "once");
    u8* p = camera(0.5625f, 90); c.r[3] = 0x30000; at(0x6808B8)(c, g); CHECK(lf(p + 800) == shape && p[825], "a camera from before"); window_shape = 16 / 9.f; picture(); now_ += 1; picture(); CHECK(shape == 0.5625f && picture_shape == 0 && divided == 2, "back to 16:9"); p = camera(0.4f, 90); c.r[3] = 0x30000; at(0x6808B8)(c, g); CHECK(lf(p + 800) == 0.5625f && near_(lf(p + 812), 0.5625, 1e-4), "a camera from the wide picture");
}
static void t_radar() {
    for (int i = 0; i < 1; i++) { go("21:9", "edges"); float r[] = { kBig + 20, kBig + 26, kBig + 150, kBig + 150 }; for (int k = 0; k < 4; k++) sf(g + 0x40000 + 4 * k, r[k]); static float got[4]; for (auto& h : hooks()) if (h.at == 0x6C10B4) *h.before = [](Ppu& c, u8* m) { for (int k = 0; k < 4; k++) got[k] = lf(m + (u32)c.r[3] + 4 * k) - kBig; }; Ppu& c = cpu(); c.r[3] = 0x40000; at(0x6C10B4)(c, g);
      CHECK(near_(got[0] / 1280 * W(), 20, 2) && got[2] / 1280 * W() >= 150 && got[2] / 1280 * W() < 154 && got[1] == 26 && got[3] == 150, "the radar's window %g %g", got[0], got[2]); CHECK(lf(g + 0x40000) == r[0], "the game's numbers"); }
    float x = 0.5625f; Ppu& c = cpu(); for (auto& h : hooks()) if (h.at == 0x6C0694) *h.before = [](Ppu& c, u8*) { c.f[1] = 0.42; }; c.lr = 0xA9534; at(0x6C0694)(c, g); CHECK(c.f[1] == x, "the radar's own correction"); c.lr = 0x1234; at(0x6C0694)(c, g); CHECK(c.f[1] == 0.42, "others get the truth");
}
static void solid(float* got, u32 from, u32 lr, float ax, float ay) { static u32 lr_, F; static float a, b; lr_ = lr; a = ax; b = ay; F = from; for (auto& h : hooks()) { if (h.at == 0x1381D0) *h.before = [](Ppu& c, u8* m) { c.pad0 = 0; c.lr = lr_; c.r[3] = 1; c.r[5] = 0x50000; c.r[6] = 0x50004; c.f[30] = a; c.f[31] = b; at(0x6C08B8)(c, m); }; if (h.at == 0x6C08B8) *h.before = [](Ppu&, u8* m) { sf(m + 0x50000, 1); sf(m + 0x50004, 1); }; } Ppu& c = cpu(); c.lr = from; at(0x1381D0)(c, g); got[0] = lf(g + 0x50000); got[1] = lf(g + 0x50004); }
static void t_solid() { go("32:9", "edges"); float p[2]; solid(p, 0xC3284, 0x137C5C, 0.2f, 0.5f); CHECK(near_(p[0], squeeze, 1e-5) && p[1] == 1, "a sign near the middle"); solid(p, 0xC3284, 0x137C5C, 1.7854f * 0.9f, 0.5f); CHECK(near_(p[0] * 0.9, 1 - 0.1 * squeeze, 1e-5), "a sign near the edge stays as far from it"); sf(g + 0x1A41584, shape * 0.625f); st32(g + 0x1A41514, 2); st32(g + 0x1A41574, 0x51000); sf(g + 0x51000 + 804, 90); solid(p, 0xC3284, 0x137C5C, 1.7854f * 0.625f / 0.91633f * 0.9f, 0.5f); CHECK(near_(p[0] * 0.9, 1 - 0.1 * squeeze, 1e-5), "the same in one of two views"); solid(p, 0xAC000, 0x137C5C, 1.5f, 0.5f); CHECK(p[0] == 1, "a sign over a car"); }
// ---- Flash
static const u32 O = 0x60000, Q = 0x61000, DOTS = 0x62000, CORNERS = 0x63000, ROOM = 0x64000;
static u32 triangles(std::vector<std::array<float, 4>> r, u32 kind, u32 picture, bool with_video = false) { // rectangles (left, bottom, right, top; the film is -1 to 1); returns how many commands were written
    memset(g + O, 0, 0x5000); st32(g + O + 308, kind); st32(g + O + 376, picture); st32(g + O + 12, Q); st32(g + Q + 4, ROOM + 0x1000); st32(g + Q + 8, ROOM); for (u32 a : { 28u, 48u, 164u, 180u }) sf(g + O + a, 1); sf(g + O + 188, 1e-4f); sf(g + O + 188 + 16, 1e-4f); u32 step = kind == 1 ? 4 : kind == 3 ? 8 : 12, n = 0, e = 0;
    for (auto& a : r) { float v[4][2] = { { a[0], a[1] }, { a[2], a[1] }, { a[2], a[3] }, { a[0], a[3] } }; for (int i : { 0, 1, 2, 0, 2, 3 }) st16(g + CORNERS + 2 * e++, n + i); for (auto& p : v) { st16(g + DOTS + n * step, (u16)(s16)lroundf(p[0] * 1e4f)); st16(g + DOTS + n++ * step + 2, (u16)(s16)lroundf(p[1] * 1e4f)); } }
    u32 view[] = { 1280, 720, (u32)(1280 - 1280 * squeeze) / 2, 0, (u32)(1280 * squeeze), 720 }; for (int i = 0; i < 6; i++) st32(g + 0x65000 + 4 * i, view[i]); Ppu& c = cpu(); video_shown = with_video; c.r[3] = O; c.r[5] = 0x65000; at(0x9B9290)(c, g); c.r[4] = DOTS; c.r[5] = n; at(0x9BA180)(c, g); c.r[4] = CORNERS; c.r[5] = e; at(0x9BA268)(c, g); c.r[4] = 0; c.r[7] = 0; c.r[8] = e / 3; calls.clear(); at(0x9BAC00)(c, g); CHECK(calls.size() == 1, "drawn once"); return ((u32)ld32(g + Q + 8) - ROOM) / 4;
}
static void t_film() {
    go("21:9"); u32 v[] = { 1280, 720, 0, 0, 1280, 720 }; for (int i = 0; i < 6; i++) st32(g + 0x66000 + 4 * i, v[i]); Ppu& c = cpu(); c.r[4] = 0x66000; c.lr = 0x5C3A78; at(0x7E4C10)(c, g); u32 l = (u32)ld32(g + 0x66008), w = (u32)ld32(g + 0x66010); CHECK(near_(w / 1280. * W(), 1280, 2) && near_(l + w / 2., 640, 1), "a film's place: %u, %u wide", l, w);
    CHECK(triangles({ { -1, -1, 1, 1 } }, 3, 0) == 16, "a black ground covers the whole picture"); u32 all = (u32)ld32(g + ROOM + 4), back = (u32)ld32(g + ROOM + 36); CHECK(all == 1280u << 16 && back == ((u32)(1280 * squeeze) << 16 | (u32)(1280 - 1280 * squeeze) / 2), "and what follows does not: %08X %08X", all, back); float half, mid; u32 q = (u32)ld32(g + ROOM + 20); memcpy(&mid, &q, 4); q = (u32)ld32(g + ROOM + 28); memcpy(&half, &q, 4); CHECK(mid == 640 && half == 640 && ld32(g + ROOM) == 0x40A00 && ld32(g + ROOM + 8) == 0x408C0, "the commands");
    CHECK(triangles({ { -1, -1, 0, 1 }, { 0, -1, 1, 1 } }, 1, 0) == 16, "a ground in two halves"); CHECK(triangles({ { -1, -1, 0.5f, 1 } }, 3, 0) == 0 && triangles({ { -1, -0.6f, 1, 0.6f } }, 3, 0) == 0 && triangles({ { -1, -1, 0.3f, 1 }, { 0.6f, -1, 1, 1 } }, 3, 0) == 0, "what does not cover all stays in the film"); CHECK(triangles({ { -0.5f, 0.9f, -0.5f, 0.9f } }, 3, 0) == 0 && triangles({ { -0.5f, 0.8f, -0.3f, 0.9f }, { -0.4f, 0.8f, -0.4f, 0.8f } }, 3, 0) == 0, "triangles without area cover nothing");
    for (auto s : { std::array<float, 4>{ -1, -0.65f, -0.8f, 1 }, { 0.8f, -0.65f, 1, 1 }, { -1, -1, 1, -0.65f }, { -0.8f, 0.65f, 0.8f, 1 } }) { CHECK(triangles({ s }, 4, 7) == 16, "a side of the menus' frame"); CHECK(!triangles({ s }, 4, 7, true), "the frame of a picture that keeps its shape stays around it"); CHECK(!triangles({ s }, 3, 0), "a plain strip"); }
    CHECK(!triangles({ { -0.9f, 0.3f, 0.9f, 0.6f } }, 4, 7) && !triangles({ { -1, 0.6f, 0, 1 } }, 4, 7), "other pictures"); static u32 asked; asked = 0; at(0x7905EC) = [](Ppu& c, u8* m) { asked++; st32(m + (u32)c.r[3] + 8, ROOM); st32(m + (u32)c.r[3] + 4, ROOM + 0x1000); }; Ppu& d = cpu(); st32(g + Q + 8, ROOM + 0xFF8); place_film(d, g, O, 0, 1280); CHECK(asked == 1 && (u32)ld32(g + Q + 8) == ROOM + 32, "no room for commands");
}
static void t_settings() {
    for (const char* v : { "auto", "16:9", "16:10", "21:9", "32:9", "3440:1440", "4:3", "2.39:1", "AUTO" }) CHECK(settings_apply(std::string("[picture]\naspect = ") + v + "\n", false).empty(), "aspect = %s is refused", v); for (const char* v : { "wide", "16", "16:", "1:1", "6:1", "16:0", "16:9x", "nan:1" }) CHECK(settings_apply(std::string("[picture]\naspect = ") + v + "\n", false).size() == 1, "aspect = %s is taken", v);
    CHECK(settings_apply("[picture]\nfov = 1.2\nhud = edges\nhud = centre\nfov = 0.5\n", false).empty() && settings_apply("[picture]\nfov = 3\nhud = left\nfov = x\n", false).size() == 3, "fov and hud"); std::string d = settings_defaults(); CHECK(d.find("\naspect = 16:9") != d.npos && d.find("\nfov = 1 ") != d.npos && d.find("\nhud = centre") != d.npos && settings_apply(d, false).empty(), "the file made at the start");
    set("TMX_ASPECT", ""); set("TMX_FOV", ""); set("TMX_HUD", "edges"); settings_apply("[picture]\naspect = 21:9\nfov = 1.2\nhud = centre\n", true); wide_start(); CHECK(near_(1 / shape, 7 / 3., 1e-5) && more == 1.2f && edges, "from the file, but the environment wins");
}
static void t_translator() {                                          // a function of the game that asks first
    static int taken, body; Ppu& c = cpu(); at(kCase) = f_case; case_body = [] { body++; }; f_case(c, g); CHECK(body == 1, "not taken over"); at(kCase) = [](Ppu& c, u8* m) { taken++; c.pad0 = 1; f_case(c, m); }; f_case(c, g); CHECK(taken == 1 && body == 2 && !c.pad0, "a direct call goes to the new one, and that calls the old one: %d %d", taken, body);
}
int main(int argc, char** argv) {
    static const struct { const char* name; void (*f)(); } all[] = { { "plain", t_plain }, { "still", t_still }, { "numbers", t_numbers }, { "centre", t_centre }, { "edges", t_edges }, { "high", t_high }, { "texts", t_texts }, { "level", t_level }, { "names", t_names }, { "split", t_split }, { "split_high", t_split_high }, { "four_high", t_four_high }, { "split_edges", t_split_edges }, { "camera", t_camera }, { "camera_high", t_camera_high }, { "lights", t_lights }, { "menu", t_menu }, { "window", t_window }, { "radar", t_radar }, { "solid", t_solid }, { "film", t_film }, { "settings", t_settings }, { "translator", t_translator } };
    if (argc < 2) { for (auto& t : all) printf("%s\n", t.name); return 0; }
    g = (u8*)VirtualAlloc(nullptr, 0x2000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); g_code = new Fn*[g_code_words]; for (u32 i = 0; i < g_code_words; i++) g_code[i] = rec; for (u32 a : { 0x9B9290u, 0x9BA180u, 0x9BA268u, 0x7E4C10u, 0x680978u, 0x680B48u, 0x680A20u, 0x6808B8u }) at(a) = nothing; plane(); sf(g + 0x137AF4, 1); sf(g + 0xD6D30, 1); for (const char* n : { "TMX_WINDOW", "TMX_NULL_GPU", "TMX_HUD_LIST", "TMX_ASPECT_TOUR" }) set(n, "");
    for (auto& t : all) if (!strcmp(t.name, argv[1])) { t.f(); printf("%s: %s\n", t.name, failed ? "WRONG" : "right"); return failed != 0; } return 2;
}
