// The effect passes in split screen, against what the game's SPU programs wrote for two, three and four players (split_stages.py), view by view.
//   split_test [--passes] [--chain] [--apart] [--scales] [--time] [--pictures=NAME] A.stages...  [--check] (validation layer). Without a choice: all but time
#include "bench.h"
#include <map>
using namespace tmx::rt::gpu; using post::Pic;
struct Diff { u64 n = 0, step[4] = {}; double sum = 0, most = 0, bias = 0; int x = 0, y = 0; };
struct Limit { double more, mean; }; static int bad;                      // at most that share (%) of numbers more than 2 steps away, that mean distance in steps
static void add(Diff& d, double e, int x, int y) { d.bias += e; e = std::abs(e); d.n++; d.sum += e; if (!(e <= d.most)) d.most = e, d.x = x, d.y = y; d.step[e <= .5 ? 0 : e <= 1.5 ? 1 : e <= 2.5 ? 2 : 3]++; }
// distance in steps of the recorded four bytes: a colour step is M / 256. border: pixels at the edge that do not count
static Diff light_diff(const Plane& a, const Plane& r, int border = 0) { Diff d; for (int y = border; y < (int)r.h - border; y++) for (int x = border; x < (int)r.w - border; x++) { const Float4 &p = a.at(x, y), &q = r.at(x, y); float unit = (std::floor(std::max({ q.v[0], q.v[1], q.v[2] })) + 1) / 256; for (int k = 0; k < 3; k++) add(d, (p.v[k] - q.v[k]) / unit, x, y); } return d; }
static Diff plain_diff(const Plane& a, const Plane& r, int border, float unit, int from, int to) { Diff d; for (int y = border; y < (int)r.h - border; y++) for (int x = border; x < (int)r.w - border; x++) for (int k = from; k < to; k++) add(d, (a.at(x, y).v[k] - r.at(x, y).v[k]) / unit, x, y); return d; }
static void say(const std::string& what, const Diff& d, Limit l) { double s = 100. / std::max<u64>(d.n, 1), more = d.step[3] * s, mean = d.sum / std::max<u64>(d.n, 1); bool ok = d.n && more <= l.more && mean <= l.mean; bad += !ok; printf("%s %-34s equal %6.2f %%, 1 step %5.2f, 2 %5.3f, more %6.4f %% | mean %.4f bias %+.4f largest %.1f at %d,%d\n", ok ? "right" : "WRONG", what.c_str(), d.step[0] * s, d.step[1] * s, d.step[2] * s, more, mean, d.bias / std::max<u64>(d.n, 1), d.most, d.x, d.y); }
static void wrong(const char* t) { bad++; printf("WRONG %s\n", t); }
static int leave(int r) { fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); return r; }     // the driver sometimes takes long to unload
static Plane cut(const Plane& a, post::Rect r) { Plane o{ r.w, r.h, std::vector<Float4>((size_t)r.w * r.h) }; for (u32 y = 0; y < r.h; y++) for (u32 x = 0; x < r.w; x++) o.p[(size_t)y * r.w + x] = a.at((int)(r.x + x), (int)(r.y + y)); return o; }
static void paste(Plane& to, const Plane& a, post::Rect r) { for (u32 y = 0; y < r.h && r.y + y < to.h; y++) for (u32 x = 0; x < r.w && r.x + x < to.w; x++) to.at((int)(r.x + x), (int)(r.y + y)) = a.at((int)x, (int)y); }
static Plane fit(const Plane& a, u32 w, u32 h) {                          // to w x h; a wider shape has the view in its middle, the colours of its edge go on beside it
    u32 full = std::max(a.w, (u32)std::lround((double)a.h * w / h)), off = (full - a.w) / 2; Plane r{ full, a.h, std::vector<Float4>((size_t)full * a.h) }; for (u32 y = 0; y < a.h; y++) for (u32 x = 0; x < full; x++) r.p[(size_t)y * full + x] = a.at((int)x - (int)off, (int)y); return enlarge(r, w, h, false);
}
static Plane back_to(const Plane& a, u32 w, u32 h) { Plane r = reduce(a, std::max(w, (u32)std::lround((double)a.w * h / a.h)), h); return cut(r, { (r.w - w) / 2, 0, w, h }); }
static Plane rgb(const Stages& s, const char* n) { return s.plane(n, [](const u8* p) { return Float4{ { p[1] / 255.f, p[2] / 255.f, p[3] / 255.f, 0 } }; }); }
// ---- a recorded picture of split screen
struct Split {
    Gpu& g; const Stages& s; post::Cut c{}; u32 w = 0, h = 0; post::Rect at[4]{}; post::Block numbers[4]{}; post::Frame f{}; std::map<int, Plane> in;
    static post::Rect halved(post::Rect r) { return { r.x / 2, r.y / 2, r.w / 2, r.h / 2 }; }
    Split(Gpu& g_, const Stages& s_) : g(g_), s(s_) {
        const char* why = nullptr; if (!post::read_cut(s.memory(), c, &why)) { printf("no split screen: %s\n", why); leave(2); } auto z = [](const u8* p) { return Float4{ { (float)((Stages::word(p) >> 8) / 16777215.0) } }; };
        in[post::COLOUR] = s.bytes("14 colour"); in[post::SUN] = s.bytes("14 sun"); in[post::DEPTH] = s.plane("14 depth", z); in[post::NUMBERS] = s.plane("14 depth", [](const u8* p) { return Float4{ { (float)p[3] } }; }); in[post::SMOKE] = s.halves("14 smoke");
    }
    bool size(u32 w_, u32 h_) {                                           // of the whole picture
        vkDeviceWaitIdle(g.device); w = w_; h = h_; for (u32 i = 0; i < c.views; i++) { at[i] = post::part_of(c, i, w, h); const char* why = nullptr; if (at[i].w != at[0].w || at[i].h != at[0].h || at[i].x + at[i].w > w || at[i].y + at[i].h > h) { wrong("views of different sizes or outside the picture"); return false; } if (!post::read_block(s.memory(), w, h, numbers[i], &why, i)) { printf("%s\n", why); wrong("no numbers for a view"); return false; } }
        if (!post::resize(at[0].w, at[0].h, c.view[0].h, w, h)) { wrong("no memory"); return false; } f = {}; f.block = numbers[0]; one(0, [] {}); return true;
    }
    void give(int noise = -1) {                                           // the pictures of the game at this size. noise: only that view has them, the others have something else entirely
        static const VkFormat formats[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R8_UINT, VK_FORMAT_R16G16B16A16_SFLOAT }; u32 seed = 7;
        for (auto& [p, a] : in) {
            const bool half = p == post::SMOKE; const u32 W = half ? (w + 1) / 2 : w, H = half ? (h + 1) / 2 : h; Plane to{ W, H, std::vector<Float4>((size_t)W * H) };
            for (int pass = 0; pass < 2; pass++) for (u32 i = 0; i < c.views; i++) { const bool other = noise >= 0 && (int)i != noise; if (other == (pass == 1)) continue; Plane v = fit(cut(a, half ? halved(c.view[i]) : c.view[i]), half ? (at[i].w + 1) / 2 : at[i].w, half ? (at[i].h + 1) / 2 : at[i].h); if (other) for (auto& q : v.p) for (float& x : q.v) { seed = seed * 1664525 + 1013904223; x = (seed >> 8) / 16777216.f; if (p == post::NUMBERS) x = 0; } paste(to, v, half ? post::part_of(c, i, W, H) : at[i]); }      /* the others first: with an odd size the pixels in the middle belong to two views */
            g.give((Pic)p, formats[p], to);
        }
    }
    template <class F> void one(u32 view, F pass) { f.view = 0; f.views = 1; f.block = numbers[view]; g.begin(); g.ready(f); post::begin(f); pass(); post::end(f); g.end(); }                            // a pass alone, for one view
    Pic all() { Pic p{}; g.begin(); g.ready(f); f.views = c.views; for (u32 i = 0; i < c.views; i++) { f.view = i; f.block = numbers[i]; post::begin(f); p = post::all(f); post::place(f, p); post::end(f); } g.end(); return p; }     // as the driver does it
};
static bool whole_same(const Plane& a, const Plane& b, post::Rect r) { for (u32 y = 0; y < r.h; y++) for (u32 x = 0; x < r.w; x++) if (memcmp(a.at((int)(r.x + x), (int)(r.y + y)).v, b.at((int)(r.x + x), (int)(r.y + y)).v, 12)) return false; return true; }
// ---- every pass alone at the console's size, each with what the console's program read
static void passes(Split& t) {
    Gpu& g = t.g; const Stages& s = t.s; post::Frame& f = t.f; if (!t.size(t.c.w, t.c.h)) return; t.give(); f.options.strict = true;
    for (u32 i = 0; i < t.c.views; i++) {
        const post::Rect r = t.c.view[i], q = Split::halved(r); auto name = [&](const char* n) { return "view " + std::to_string(i + 1) + ": " + n; }; auto big = [&](const Plane& a) { return cut(a, r); }; auto small_ = [&](const Plane& a) { return cut(a, q); };
        t.one(i, [&] { post::half_depth(f); }); say(name("22 half depth"), plain_diff(g.get(post::HALF_Z), small_(s.number("half")), 0, 1 / 255.f, 0, 1), { 0, .001 });
        t.one(i, [&] { post::occlusion(f); }); say(name("33, 32 occlusion"), plain_diff(g.get(post::OCCLUSION), small_(s.number("soft")), 8, 1 / 255.f, 0, 1), { .05, .15 });      /* at the edge the console's sees a little of the view beside it */
        g.set(post::OCCLUSION, small_(s.number("14 shade"))); t.one(i, [&] { post::light_and_smoke(f); }); say(name("14 light"), light_diff(g.get(post::LIGHT), big(s.light("14 lit"))), { .02, .05 }); Plane h = g.get(post::HAZE); say(name("14 smoke colour"), light_diff(h, big(s.light("14 haze"))), { .16, .05 });
        Plane alpha = big(s.plane("14 alpha", [](const u8* p) { return Float4{ { 0, 0, 0, p[0] / 255.f } }; })); say(name("14 smoke alpha"), plain_diff(h, alpha, 0, 1 / 255.f, 3, 4), { .16, .02 });      /* `strict` puts nothing beside every view, the console only beside the whole picture: a view's last column, .16 % of it. The game runs without it */
        t.one(i, [&] { post::velocity(f); }); { Plane v = g.get(post::VELOCITY), w = big(s.speed("velocity")); for (auto& x : v.p) { for (int k = 0; k < 2; k++) x.v[k] = std::floor(std::clamp(x.v[k] * 4, -128.f, 127.f)) / 4; x.v[2] = std::floor(std::min(x.v[2] * 8, 255.f)) / 8; x.v[3] = std::floor(std::min(x.v[3] * 256, 255.f)) / 256; }     // 1 step in many places: 0 or just below it
          say(name("23 velocity x, y"), plain_diff(v, w, 0, .25f, 0, 2), { .001, .65 }); say(name("23 length"), plain_diff(v, w, 0, .125f, 2, 3), { .001, .25 });      /* in motion every fourth or fifth is rounded to the eighth beside it, none further, as x and y */
          say(name("23 distance blur"), plain_diff(v, w, 0, 1 / 256.f, 3, 4), { .001, .04 }); }
        g.set(post::VELOCITY, big(s.speed("speed"))); g.set(post::LIGHT, big(s.light("14 lit"))); t.one(i, [&] { post::distance_blur(f); }); { Plane p = g.get(post::SOFT), w = big(s.light("17 soft")), v = big(s.speed("speed")); for (size_t k = 0; k < p.p.size(); k++) if (v.p[k].v[3] == 0) w.p[k] = p.p[k]; say(name("17 distance blur"), light_diff(p, w, 9), { .001, .003 }); }
        g.set(post::SOFT, big(s.light("17 soft"))); t.one(i, [&] { post::motion_blur(f); }); say(name("24 motion blur"), light_diff(g.get(post::MOVED), big(s.light("24 moved"))), { .001, .001 });
        { Plane m = big(s.light("14 haze")); for (size_t k = 0; k < m.p.size(); k++) m.p[k].v[3] = alpha.p[k].v[3]; g.set(post::HAZE, m); } g.set(post::MOVED, big(s.light("24 moved"))); t.one(i, [&] { post::tone(f); });
        say(name("13 exposure"), light_diff(g.get(post::TONED), big(s.light("13 toned"))), { .02, .05 }); say(name("13 bright part"), light_diff(g.get(post::BRIGHT), small_(s.light("13 bright"))), { .05, .1 });
        g.set(post::BRIGHT, small_(s.light("13 bright"))); t.one(i, [&] { post::glow(f); }); say(name("11, 18, 35, 20 glow, lens"), light_diff(g.get(post::GLOW0), small_(s.light("glow"))), { .1, .06 });      /* 0 without bright lights. With them 20, the lens, differs by a step here and there, with one view too; the rest of the glow is exact */
        g.set(post::TONED, big(s.light("13 toned"))); g.set(post::GLOW0, small_(s.light("glow"))); t.one(i, [&] { post::final_colours(f); }); say(name("34 final colours"), plain_diff(g.get(post::FINAL), big(rgb(s, "final")), 0, 1 / 255.f, 0, 3), { .01, .09 });
        g.set(post::FINAL, big(rgb(s, "final"))); t.one(i, [&] { post::edges(f); }); say(name("00 edges"), plain_diff(g.get(post::SMOOTH), big(rgb(s, "00 after")), 0, 1 / 255.f, 0, 3), { .5, .11 });
    }
}
// ---- everything at once, as the game shows it
static void chain(Split& t) {
    Gpu& g = t.g; const Stages& s = t.s; if (!t.size(t.c.w, t.c.h)) return; t.give(); t.f.options.strict = true; t.f.options.edges = 0; t.all(); Plane a = g.get(post::WHOLE), r = rgb(s, "final"); float l[64]; const bool measured = post::sums(t.f.turn, l); t.f.options.edges = 1; t.all(); Plane e = g.get(post::WHOLE), q = rgb(s, "00 after");
    for (u32 i = 0; i < t.c.views; i++) { std::string n = "view " + std::to_string(i + 1); say(n + ", all: final colours", plain_diff(cut(a, t.c.view[i]), cut(r, t.c.view[i]), 0, 1 / 255.f, 0, 3), { .35, .2 });      /* in fast motion single pixels on hard edges, where the way is rounded to the next quarter of a pixel; more than .14 only in a dark view that turns fast: the SPU programs cut their numbers to 8 bits several times, the passes do not */ say(n + ", all: with edges", plain_diff(cut(e, t.c.view[i]), cut(q, t.c.view[i]), 9, 1 / 255.f, 0, 3), { .5, .22 }); }
    if (const char* to = getenv("SAVE")) { std::string n = to + std::to_string(t.c.views) + (t.c.w == 1024 ? "" : "_"); bmp(n + "final.bmp", a, 1); bmp(n + "edges.bmp", e, 1); FILE* o = fopen((n + "mid.bin").c_str(), "wb"); for (u32 i = 0; i < t.c.views; i++) { t.f.options.edges = 0; t.one(i, [&] { post::all(t.f); }); for (Pic p : { post::OCCLUSION, post::LENS, post::GLOW0 }) { Plane q = g.get(p); for (auto& v : q.p) fwrite(v.v, 4, 4, o); } } fclose(o); }
    Diff before, after; const int near_ = 4; for (int y = 0; y < (int)t.h; y++) for (int x = 0; x < (int)t.w; x++) { bool rim = std::abs(y * 2 + 1 - (int)t.h) < 2 * near_ || (t.c.views == 4 && std::abs(x * 2 + 1 - (int)t.w) < 2 * near_); if (rim) for (int k = 0; k < 3; k++) add(before, (a.at(x, y).v[k] - r.at(x, y).v[k]) * 255, x, y), add(after, (e.at(x, y).v[k] - q.at(x, y).v[k]) * 255, x, y); }
    { t.f.options.strict = false; t.f.options.edges = 0; const u32 turn = t.f.turn; t.all(); Plane u = g.get(post::WHOLE); Diff game; for (int y = 0; y < (int)t.h; y++) for (int x = 0; x < (int)t.w; x++) if (std::abs(y * 2 + 1 - (int)t.h) < 2 * near_ || (t.c.views == 4 && std::abs(x * 2 + 1 - (int)t.w) < 2 * near_)) for (int k = 0; k < 3; k++) add(game, (u.at(x, y).v[k] - r.at(x, y).v[k]) * 255, x, y);
      const double n = 100. / game.n; printf("      as the game runs it, without `strict`: mean %.4f bias %+.4f, more than 2 steps %.4f %%\n", game.sum / game.n, game.bias / game.n, game.step[3] * n); t.f.options.strict = true; t.f.options.edges = 1; t.f.turn = turn; }
    say("4 pixels along the borders", before, { .9, .25 }); { double s = 100. / after.n; printf("      with edges %.2f %% of them more than 2 steps away: the game's smoothing sees all views as one picture and mixes them there, ours does not\n", after.step[3] * s); }
    if (!measured) wrong("no sums"); else { Plane m{ 64, 1, std::vector<Float4>(64) }; for (int k = 0; k < 64; k++) m.p[k].v[0] = l[k]; say("64 brightnesses (0.001)", plain_diff(m, s.number("13 logs"), 0, .001f, 0, 1), { 12, 1 }); }
    static u8* to = (u8*)VirtualAlloc(nullptr, 0x2000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); const float exposure[4] = { .5f, 1.5f, 2.5f, 3.5f }; if (post::brightness_to_game(to, t.f.turn, exposure, t.c.views, false)) wrong("brightnesses that should not have been used");       // held still: every view at its own exposure
    for (u32 i = 0; i < 64; i++) { u32 x = Stages::word(to + 0x00F5A640 + 4 * i); float v; memcpy(&v, &x, 4); if (std::abs(std::log2(1 + .8f / (std::exp2(v) - 1)) - exposure[i * t.c.views / 64]) > 1e-3f) { wrong("the exposure of a view does not stand still without a measurement"); break; } }
}
// ---- no view gets anything of another one: whatever the others show, not one bit changes; and each has the picture it has alone
static const struct Shape { const char* name; double s, wide; int more; } kShapes[] = { { "1", 1, 1, 0 }, { "1.5", 1.5, 1, 0 }, { "2560x1440", 1440 / 704., 1, 0 }, { "odd", 1.5, 1, 1 }, { "21:9 1440", 1440 / 704., 1.3125, 0 }, { "32:9 1440", 1440 / 704., 2, 0 }, { "21:9 2", 2, 1.3125, 0 }, { "32:9 2", 2, 2, 0 } };
static bool shaped(Split& t, const Shape& z) {                            // at scale 2 the sides are whole steps of every grid (glow, tiles, the 4x4 pattern), so that the middle can be compared
    if (z.s == 2) { const u32 one = t.c.view[0].w * 2, n = t.c.w / t.c.view[0].w; return t.size((one + (u32)std::lround(one * (z.wide - 1) / 64) * 64) * n, t.c.h * 2); }
    return t.size((u32)std::lround(t.c.w * z.s * z.wide / 2) * 2 + z.more, (u32)std::lround(t.c.h * z.s / 2) * 2 + z.more);
}
static void apart(Split& t) {
    for (const Shape& z : kShapes) for (int edges = 1; edges < 3; edges++) {
        if ((edges == 2 && z.s != 1 && !z.more) || (z.s == 2 && z.wide > 1)) continue; if (!shaped(t, z)) return; t.f.options.edges = edges; t.give(); t.all(); Plane a = t.g.get(post::WHOLE); int same = 0; float l[2][64]; post::sums(t.f.turn, l[0]); bool light = true; const u32 each = 64 / t.c.views;
        for (u32 i = 0; i < t.c.views; i++) { t.give((int)i); t.all(); Plane b = t.g.get(post::WHOLE); post::sums(t.f.turn, l[1]); post::Rect r = t.at[i]; if (z.more) { if (t.c.views == 4) { r.w--; r.x += r.x != 0; } r.h--; r.y += r.y != 0; } same += whole_same(a, b, r); light &= !memcmp(l[0] + i * each, l[1] + i * each, 4 * each); int k = i ? 0 : 1; if (whole_same(a, b, t.at[k])) wrong("the others have not changed: this test sees nothing"); }      /* odd: without the shared row and column */
        const bool ok = same == (int)t.c.views && light; bad += !ok; printf("%s %-10s %4ux%-4u edges %d: %d of %u views do not see the others, their brightnesses %s\n", ok ? "right" : "WRONG", z.name, t.w, t.h, edges, same, t.c.views, light ? "neither" : "DO");
    }
}
// ---- larger and wider: made small again it must be the console's picture, about as close as with one view
static void scales(Split& t) {
    for (const Shape& z : kShapes) {
        if ((z.s == 1 && z.wide == 1) || (z.wide > 1 && z.s != 2)) continue; if (!shaped(t, z)) return; t.give(); t.f.options.edges = 0; t.all(); Plane a = t.g.get(post::WHOLE); std::vector<Plane> toned; for (u32 i = 0; i < t.c.views; i++) { t.one(i, [&] { post::all(t.f); }); toned.push_back(t.g.get(post::TONED)); } post::Rect r[4]; memcpy(r, t.at, sizeof r);
        if (z.wide == 1) for (u32 i = 0; i < t.c.views; i++) say(std::string(z.name) + ", view " + std::to_string(i + 1) + ": final colours", plain_diff(back_to(cut(a, r[i]), t.c.view[i].w, t.c.view[i].h), back_to(fit(cut(rgb(t.s, "final"), t.c.view[i]), r[i].w, r[i].h), t.c.view[i].w, t.c.view[i].h), 9, 1 / 255.f, 0, 3), { 25, 2.2 });
        else { Shape n = z; n.wide = 1; if (!shaped(t, n)) return; t.give(); for (u32 i = 0; i < t.c.views; i++) { t.one(i, [&] { post::all(t.f); }); Plane p = t.g.get(post::TONED); say(std::string(z.name) + ", view " + std::to_string(i + 1) + ": its middle", light_diff(cut(toned[i], { (toned[i].w - p.w) / 2, 0, p.w, p.h }), p, 80), { 2, .5 }); } }
    }
}
static void time_all(Split& t) {
    post::measure(true); for (double s : { 1., 1440 / 704., 2160 / 704. }) { if (!shaped(t, { "", s, 1, 0 })) return; t.give(); std::vector<double> v; for (int k = 0; k < 140; k++) { t.all(); double sum = 0; for (auto& x : post::times(t.f.turn)) sum += x.ms; if (k >= 40) v.push_back(sum); } std::sort(v.begin(), v.end()); printf("%4ux%-4u %u views, middle of 100 pictures: %.3f ms\n", t.w, t.h, t.c.views, v[v.size() / 2]); } post::measure(false);
}
int main(int n, char** a) {
    setvbuf(stdout, nullptr, _IONBF, 0); std::vector<std::string> files, modes; bool check = false; for (int i = 1; i < n; i++) if (!strcmp(a[i], "--check")) check = true; else if (a[i][0] == '-') modes.push_back(a[i]); else files.push_back(a[i]);
    Gpu g; g.open(check); post::Gear gear{ g.physical, g.device, {}, Gpu::upload_room, [](const char* t) { printf("%s\n", t); } }; post::one_by_one = true; if (!post::start(gear)) return leave(2);
    auto want = [&](const char* m, bool usual = true) { for (auto& q : modes) if (q == m) return true; return modes.empty() && usual; };
    for (auto& name : files) {
        Stages s; s.load(name); Split t(g, s); printf("---- %s: %u views of %ux%u\n", name.c_str(), t.c.views, t.c.view[0].w, t.c.view[0].h); if (want("--passes")) passes(t); if (want("--chain")) for (bool way : { false, true }) { post::one_by_one = way; printf("  %s\n", way ? "every pass on its own" : "the short way of the console's size"); chain(t); } if (want("--apart")) apart(t); if (want("--scales")) scales(t); if (want("--time", false)) time_all(t);
        for (auto& q : modes) if (!q.rfind("--pictures=", 0)) for (const Shape& z : kShapes) { if (!shaped(t, z)) break; t.give(); t.all(); std::string x = z.name; for (char& c : x) if (c == ':' || c == ' ') c = '_'; bmp(q.substr(11) + "_" + x + ".bmp", g.get(post::WHOLE), 1); }
    }
    post::stop(); if (Headless::messages) { printf("WRONG %d messages of the validation layer\n", Headless::messages); bad++; } printf("%d wrong\n", bad); return leave(bad != 0);
}
