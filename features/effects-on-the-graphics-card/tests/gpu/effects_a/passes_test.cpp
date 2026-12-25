// The effect passes against what the game's SPU programs wrote, pass by pass, on recorded pictures.
//   passes_test [--passes] [--chain] [--scales] [--lines] [--larger] [--time] [--pictures=NAME] A.stages[+B.stages]...  [--check] (validation layer). Without a choice: passes, chain, scales, lines
#include "bench.h"
using namespace tmx::rt::gpu; using post::Pic;
struct Diff { u64 n = 0, step[4] = {}; double sum = 0, most = 0, bias = 0; int x = 0, y = 0; };
// distance in steps of the recorded four bytes: a colour step is M / 256. border: pixels at the picture's edge that do not count
static Diff light_diff(const Plane& a, const Plane& r, int border) { Diff d; for (int y = border; y < (int)r.h - border; y++) for (int x = border; x < (int)r.w - border; x++) { const Float4 &p = a.at(x, y), &q = r.at(x, y); float m = std::max({ q.v[0], q.v[1], q.v[2] }), unit = (std::floor(m) + 1) / 256; for (int k = 0; k < 3; k++) { double e = (p.v[k] - q.v[k]) / unit; d.bias += e; e = std::abs(e); d.n++; d.sum += e; if (e > d.most) d.most = e, d.x = x, d.y = y; d.step[e <= .5 ? 0 : e <= 1.5 ? 1 : e <= 2.5 ? 2 : 3]++; } } return d; }
static Diff plain_diff(const Plane& a, const Plane& r, int border, float unit, int parts, int first = 0) { Diff d; for (int y = border; y < (int)r.h - border; y++) for (int x = border; x < (int)r.w - border; x++) for (int k = first; k < parts; k++) { double e = (a.at(x, y).v[k] - r.at(x, y).v[k]) / unit; d.bias += e; e = std::abs(e); d.n++; d.sum += e; if (e > d.most) d.most = e, d.x = x, d.y = y; d.step[e <= .5 ? 0 : e <= 1.5 ? 1 : e <= 2.5 ? 2 : 3]++; } return d; }
static int bad; struct Limit { double more, mean; };                      // at most that share (%) of numbers more than 2 steps away, that mean distance in steps
static void say(const char* what, const Diff& d, Limit l) { double s = 100. / d.n, more = d.step[3] * s, mean = d.sum / d.n; bool ok = more <= l.more && mean <= l.mean; bad += !ok; printf("%s %-28s equal %6.2f %%, 1 step %5.2f, 2 %5.3f, more %6.4f %% | mean %.4f bias %+.4f largest %.1f at %d,%d\n", ok ? "right" : "WRONG", what, d.step[0] * s, d.step[1] * s, d.step[2] * s, more, mean, d.bias / d.n, d.most, d.x, d.y); }
static int leave(int r) { fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); return r; }     // the driver sometimes takes long to unload
#include "whole.h"
bool native_motion(unsigned char* m, unsigned from, unsigned to, unsigned speed);
// Motion no recording has: every number of steps (0 1 2 4 6 8), every direction, the fastest pixel also where the program does not look (the first 16 columns). Judge: the native version of 24
static void strong_motion(Gpu& g, const Stages& s) {
    constexpr u32 FROM = 0x1000000, TO = 0x2000000, SPEED = 0x3000000, N = 1280 * 704; static u8* m = (u8*)VirtualAlloc(nullptr, 0x4000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); memcpy(m + FROM, s["14 lit"].d.data(), N * 4); static const int fast[] = { 4, 12, 20, 28, 36, 44, 52, 60, 90, 120 }; u32 seed = 1; auto dice = [&] { seed = seed * 1664525 + 1013904223; return (seed >> 8) / 16777216.f; };
    for (u32 ty = 0; ty < 8; ty++) for (u32 tx = 0; tx < 20; tx++) { int top = fast[(tx + 3 * ty) % 10]; for (u32 by = 0; by < 88; by += 8) for (u32 bx = 0; bx < 64; bx += 8) {
        float w = dice() < .2f ? 0 : dice() * top, t = dice() * 6.2831853f; if (by == 40 && bx == 32) w = (float)top; if (!tx && bx < 16 && ty & 1) w = 124; if (w < 1) w = 0;
        for (u32 y = 0; y < 8; y++) for (u32 x = 0; x < 8; x++) { u8* q = m + SPEED + (((size_t)ty * 88 + by + y) * 1280 + tx * 64 + bx + x) * 4; q[0] = (u8)(signed char)std::lround(std::cos(t) * w * .5f); q[1] = (u8)(signed char)std::lround(std::sin(t) * w * .5f); q[2] = (u8)w; q[3] = 0; } } }
    if (!native_motion(m, FROM, TO, SPEED)) { bad++; printf("WRONG the native version of 24 refuses the made-up motion\n"); return; }
    Plane in{ 1280, 704, std::vector<Float4>(N) }, v = in, r = in; auto light = [&](const u8* p) { float x = p[0] / 256.f; return Float4{ { p[1] * x, p[2] * x, p[3] * x, 0 } }; }; for (u32 k = 0; k < N; k++) { const u8* q = m + SPEED + k * 4; in.p[k] = light(m + FROM + k * 4); r.p[k] = light(m + TO + k * 4); v.p[k] = { { (signed char)q[0] / 4.f, (signed char)q[1] / 4.f, q[2] / 8.f, 0 } }; }
    static post::Frame f; f = {}; const char* why = nullptr; post::read_block(s.memory(), 1280, 704, f.block, &why); f.options.strict = true; g.set(post::VELOCITY, v); g.set(post::SOFT, in); once(g, f, [&] { post::motion_blur(f); }); say("24 strong motion, made up", light_diff(g.get(post::MOVED), r, 0), { .001, .003 });
}
int main(int n, char** a) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<std::string> files, modes; bool check = false; for (int i = 1; i < n; i++) if (!strcmp(a[i], "--check")) check = true; else if (a[i][0] == '-') modes.push_back(a[i]); else files.push_back(a[i]);
    Gpu g; g.open(check); post::Gear gear{ g.physical, g.device, {}, Gpu::upload_room, [](const char* t) { printf("%s\n", t); } }; post::one_by_one = true; if (!post::start(gear) || !post::resize(1280, 704)) return 2;      // the single passes at the console's size too; the short way has only the whole chain
    auto want = [&](const char* m, bool usual = true) { for (auto& q : modes) if (q == m) return true; return modes.empty() && usual; };
    for (auto& name : files) {
        Stages s; for (std::string r = name; !r.empty(); r = r.find('+') == r.npos ? "" : r.substr(r.find('+') + 1)) s.load(r.substr(0, r.find('+'))); printf("---- %s\n", name.c_str()); if (want("--chain") && s.has("00 before")) for (bool way : { false, true }) { post::one_by_one = way; printf("  %s\n", way ? "every pass on its own" : "the short way of the console's size"); chain(g, s); } if (want("--scales") && s.has("00 before")) scales(g, s); if (want("--lines") && name == files[0]) lines(g, s); if (want("--larger") && name == files[0]) larger(g, s); if (want("--time", false)) time_all(g, s);
        for (auto& q : modes) if (!q.rfind("--pictures=", 0)) pictures(g, s, q.substr(11)); if (!want("--passes")) continue; vkDeviceWaitIdle(g.device); post::resize(1280, 704); static post::Frame f; f = {}; const char* why = nullptr;
        if (!post::read_block(s.memory(), 1280, 704, f.block, &why)) { printf("no parameters: %s\n", why); return leave(2); } f.options.strict = true;
        auto once = [&](auto pass) { g.begin(); g.ready(f); post::begin(f); pass(); post::end(f); g.end(); };
        // 14
        g.give(post::COLOUR, VK_FORMAT_B8G8R8A8_UNORM, s.bytes("14 colour")); g.give(post::SUN, VK_FORMAT_B8G8R8A8_UNORM, s.bytes("14 sun")); g.give(post::DEPTH, VK_FORMAT_R32_SFLOAT, s.plane("14 depth", [](const u8* p) { return Float4{ { (Stages::word(p) >> 8) * 0x1p-24f } }; })); g.give(post::NUMBERS, VK_FORMAT_R8_UINT, s.plane("14 depth", [](const u8* p) { return Float4{ { (float)p[3] } }; })); g.give(post::SMOKE, VK_FORMAT_R16G16B16A16_SFLOAT, s.halves("14 smoke"));
        once([] {}); g.set(post::OCCLUSION, s.number("14 shade")); once([&] { post::light_and_smoke(f); }); say("14 light", light_diff(g.get(post::LIGHT), s.light("14 lit"), 0), { .02, .05 }); Plane h = g.get(post::HAZE); say("14 smoke colour", light_diff(h, s.light("14 haze"), 0), { .02, .05 });
        { Plane q = s.plane("14 alpha", [](const u8* p) { return Float4{ { 0, 0, 0, (float)p[0] } }; }); for (auto& v : h.p) v.v[3] *= 255; say("14 smoke alpha", plain_diff(h, q, 0, 1, 4, 3), { .01, .02 }); }
        // 17
        g.set(post::VELOCITY, s.speed("speed")); g.set(post::LIGHT, s.light("14 lit")); once([&] { post::distance_blur(f); }); {   // blended pixels against the console's; the others have to stay as they were (the SPU program packs them anew when its tile has a blurred pixel, which takes a step off: a slip, not copied)
            Plane p = g.get(post::SOFT), r = s.light("17 soft"), in = s.light("14 lit"), v = s.speed("speed"); u64 touched = 0, mixed = 0; for (size_t k = 0; k < p.p.size(); k++) if (v.p[k].v[3] == 0) { for (int i = 0; i < 3; i++) touched += p.p[k].v[i] != in.p[k].v[i]; r.p[k] = p.p[k]; } else mixed++;
            printf("      %.1f %% of the pixels are blended, %llu values of the others have changed\n", mixed * 100. / p.p.size(), touched); bad += touched != 0 || !mixed; if (touched) printf("WRONG 17: pixels without blur have changed\n"); say("17 distance blur", light_diff(p, r, 9), { .001, .003 }); }
        // 24
        g.set(post::SOFT, s.light("17 soft")); once([&] { post::motion_blur(f); }); say("24 motion blur", light_diff(g.get(post::MOVED), s.light("24 moved"), 0), { .001, .001 });
        // 13
        { Plane m = s.light("14 haze"), q = s.plane("14 alpha", [](const u8* p) { return Float4{ { 0, 0, 0, p[0] / 255.f } }; }); for (size_t k = 0; k < m.p.size(); k++) m.p[k].v[3] = q.p[k].v[3]; g.set(post::HAZE, m); } g.set(post::MOVED, s.light("24 moved")); once([&] { post::tone(f); });
        say("13 exposure", light_diff(g.get(post::TONED), s.light("13 toned"), 0), { .02, .05 }); say("13 bright part", light_diff(g.get(post::BRIGHT), s.light("13 bright"), 0), { .05, .1 });
        { float l[64]; Plane q = s.number("13 logs"), m{ 64, 1, std::vector<Float4>(64) }; if (!post::sums(f.turn, l)) { printf("WRONG no sums\n"); bad++; } else { for (int k = 0; k < 64; k++) m.p[k].v[0] = l[k]; say("13 brightness (0.001)", plain_diff(m, q, 0, .001f, 1), { 0, .5 }); } }
        // task 00. Not the same: rows and columns beside the seams between the pieces of the SPUs (every 213th column, every 117th row), the last column and row, where the program reads what lies behind the picture
        strong_motion(g, s);
        if (s.has("00 after")) {
            auto rgb = [](const u8* p) { return Float4{ { p[1] / 255.f, p[2] / 255.f, p[3] / 255.f, 0 } }; }; Plane b = s.plane("00 before", rgb), r = s.plane("00 after", rgb); g.set(post::FINAL, b); once([&] { post::edges(f); }); Plane e = g.get(post::SMOOTH); if (const char* to = getenv("SAVE")) { FILE* o = fopen(to, "wb"); Plane between = g.get(post::A4); for (auto* q : { &between, &e }) for (auto& v : q->p) for (int k = 0; k < 3; k++) fputc((int)(v.v[k] * 255 + .5f), o); fclose(o); } say("00 edges", plain_diff(e, r, 0, 1 / 255.f, 3), { .2, .05 });
            Diff was = plain_diff(b, r, 0, 1 / 255.f, 3); printf("      (without it %.4f %% more than 2 steps away, mean %.4f)\n", was.step[3] * 100. / was.n, was.sum / was.n);
        }
    }
    post::stop(); if (Headless::messages) { printf("WRONG %d messages of the validation layer\n", Headless::messages); bad++; } printf("%d wrong\n", bad); return leave(bad != 0);
}
