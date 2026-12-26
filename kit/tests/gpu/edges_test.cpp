// The smoothing of edges and the blur along a small picture on the card (edges_scene.inc), called as a game's own part calls it (gpu::smooth_edges). Always with Vulkan's validation layer.
//   edges_test                        pictures made here: what has no edge stays, a slanted border gets steps in between, alpha stays, a picture that was the second target too, twice the size
//   edges_test blur BEFORE SMALL AFTER    the blur: SMALL is 640x360 pixels strength, across, down, nothing. Half a level on the average may be other (1.5 with noise as the picture)
//   edges_test BEFORE AFTER LEAST SHARE    1280x720 pixels A R G B as a game had them before and after its SPUs worked: counts other pixels. At most 3 % of those the game changed may be other: at the picture's border the SPUs read what lies beyond it, and where two of their tiles meet they leave seams; we do neither. The files belong to a game and to nobody else
#include "recording.h"
#include "rsx.h"
#include "colour.h"
#include <cstdarg>
#include <string>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); printf("    log: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
[[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("    STOPPED: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); abort(); } }
using namespace tmx::rt; using namespace tmx::rt::gpu; constexpr u32 W = 1280, H = 720, P = 5120, A = 0x1000000, RESULT = 0x10000000;
static RecordedMemory mem; static State s{}; static int wrong; static std::vector<u32> was(W * H);
#define CHECK(x) do { if (!(x)) { wrong++; printf("WRONG line %d: %s\n", __LINE__, #x); } } while (0)
static void m(u32 a, u32 v) { chip_method(s, a, v); }
static void target(bool second, u32 off) { m(second ? 0x18C : 0x194, 0xFEED0000); m(second ? 0x218 : 0x210, off); m(second ? 0x21C : 0x20C, P); m(0x220, second ? 2 : 1); m(0x208, 8 | 1 << 8 | 2 << 5); m(0x198, 0xFEED0000); m(0x214, 0x8000000); m(0x22C, P); m(0x200, W << 16); m(0x204, H << 16); m(0x8C0, W << 16); m(0x8C4, H << 16); m(0x324, 0x01010101); }
static u32 now(u32 x, u32 y) { u32 v; memcpy(&v, mem.base[MAIN] + RESULT + y * P + x * 4, 4); return _byteswap_ulong(v); }
static bool smooth(bool second, u32 off, u32 least, u32 share) {      // the picture `was` goes in as the chip's own (the CPU wrote it, the chip has a target there), then back into main memory
    target(second, off); m(0x1D90, 0xFF123456); m(0x1D94, 0xF0); for (int i = 0; i < 3; i++) chip_flip(s, { LOCAL, 0xC000000, P, W, H }); for (u32 i = 0; i < W * H; i++) { const u32 v = _byteswap_ulong(was[i]); memcpy(mem.base[LOCAL] + off + i * 4, &v, 4); } for (int i = 0; i < 3; i++) chip_flip(s, { LOCAL, 0xC000000, P, W, H }); target(second, off); const bool ok = smooth_edges(LOCAL, off, P, W, H, least, share);
    m(0x2184, 0xFEED0000); m(0x2188, 0xFEED0001); m(0x230C, off); m(0x2310, RESULT); m(0x2314, P); m(0x2318, P); m(0x231C, W * 4); m(0x2320, H); m(0x2324, 0x101); m(0x2328, 0); chip_before_label(s); return ok;
}
static std::vector<u32> pixels(const char* name, u32 count) { std::vector<u32> d(count); FILE* f = fopen(name, "rb"); if (!f || fread(d.data(), 4, count, f) != count) { printf("no file %s\n", name); exit(2); } fclose(f); for (u32& p : d) p = _byteswap_ulong(p); return d; }
static bool blur(const std::vector<u32>& small_) {                     // `was` along `small_`; the result in main memory, as smooth() leaves it
    constexpr u32 SMALL = 0x2000000; for (int i = 0; i < 2; i++) { m(0x18C, 0xFEED0001); m(0x218, SMALL); m(0x21C, 0xA00); m(0x220, 2); m(0x208, 8 | 1 << 8 | 2 << 5); m(0x200, 640 << 16); m(0x204, 360 << 16); m(0x8C0, 640 << 16); m(0x8C4, 360 << 16); m(0x324, 0x01010101); m(0x1D90, 0); m(0x1D94, 0xF0); chip_before_label(s); }
    target(false, A); m(0x1D90, 0xFF123456); m(0x1D94, 0xF0); for (int i = 0; i < 3; i++) chip_flip(s, { LOCAL, 0xC000000, P, W, H }); for (u32 i = 0; i < W * H; i++) { const u32 v = _byteswap_ulong(was[i]); memcpy(mem.base[LOCAL] + A + i * 4, &v, 4); } for (u32 i = 0; i < 640 * 360; i++) { const u32 v = _byteswap_ulong(small_[i]); memcpy(mem.base[MAIN] + SMALL + i * 4, &v, 4); }
    for (int i = 0; i < 3; i++) chip_flip(s, { LOCAL, 0xC000000, P, W, H }); const bool ok = blur_along(LOCAL, A, P, W, H, MAIN, SMALL, 0xA00);
    m(0x2184, 0xFEED0000); m(0x2188, 0xFEED0001); m(0x230C, A); m(0x2310, RESULT); m(0x2314, P); m(0x2318, P); m(0x231C, W * 4); m(0x2320, H); m(0x2324, 0x101); m(0x2328, 0); chip_before_label(s); return ok;
}
static double apart(const std::vector<u32>& want, u32& most) { double sum = 0; most = 0; for (u32 y = 8; y < H - 8; y++) for (u32 x = 8; x < W - 8; x++) for (u32 k = 0; k < 24; k += 8) { const u32 d = (u32)std::abs((int)(now(x, y) >> k & 255) - (int)(want[y * W + x] >> k & 255)); sum += d; most = std::max(most, d); } return sum / (3. * (W - 16) * (H - 16)); }
int main(int n, char** v) {
    const bool blurs = n >= 5 && !strcmp(v[1], "blur"), real = n >= 5 && !blurs; Settings set; set.window = false; set.vsync = false; set.check = true; if (n == 2) set.scale = (float)atof(v[1]); s.memory = &mem; chip_start(s, set); if (!device.device) return 2;
    if (blurs) { was = pixels(v[2], W * H); const auto small_ = pixels(v[3], 640 * 360), want = pixels(v[4], W * H); CHECK(blur(small_)); u32 most; const double e = apart(want, most); printf("%.3f levels apart on the average, at most %u\n", e, most); CHECK(e < (n > 5 ? atof(v[5]) : 0.6)); }
    else if (real) {
        std::vector<u32> want(W * H); for (int k = 0; k < 2; k++) { FILE* f = fopen(v[1 + k], "rb"); if (!f || fread((k ? want : was).data(), 4, W * H, f) != W * H) { printf("no file %s\n", v[1 + k]); return 2; } fclose(f); } for (auto* x : { &was, &want }) for (u32& p : *x) p = _byteswap_ulong(p);
        CHECK(smooth(false, A, (u32)atoi(v[3]), (u32)atoi(v[4]))); u32 other = 0, changed = 0, most = 0, seen = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) { const u32 a = now(x, y), b = want[y * W + x]; changed += b != was[y * W + x]; if (a == b) continue; other++; for (u32 k = 0; k < 32; k += 8) most = std::max<u32>(most, (u32)std::abs((int)(a >> k & 255) - (int)(b >> k & 255))); if (seen++ < 6) printf("   at %u, %u: %08X, the game has %08X, before %08X\n", x, y, a, b, was[y * W + x]); }
        printf("the game changed %u pixels; %u are other here, at most by %u\n", changed, other, most); CHECK(changed && other * 100 <= changed * 3);
    } else {
        for (bool second : { false, true }) {
            const u32 off = second ? A + 0x800000 : A; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) was[y * W + x] = (x * 7 + y) << 24 | (x < 640 ? 0x404040 + (x / 40) * 0x010101 : (x - 640) * 4 > y + 300 ? 0xE0C0A0 : 0x202830);      // left: soft shading; right: a steep border, a step to the side every four lines
            CHECK(smooth(second, off, 16, 2)); u32 left = 0, alpha = 0, between = 0, far_ = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) { const u32 a = now(x, y), b = was[y * W + x]; alpha += a >> 24 != b >> 24; if (x < 639) left += a != b; else if (a != b) { between++; const int d = (int)(x - 640) * 4 - (int)(y + 300); far_ += d < -8 || d > 12; } }
            printf("%s target: %u pixels of soft shading changed, %u of alpha, %u at the border, %u far from it\n", second ? "second" : "first", left, alpha, between, far_); CHECK(!left && !alpha && !far_); CHECK(between > 600 && between < 1500);
        }
        std::vector<u32> small_(640 * 360, 0x007F7F00); for (u32 i = 0; i < W * H; i++) was[i] = i * 2654435761u; u32 most; CHECK(blur(small_)); CHECK(apart(was, most) < (set.scale == 1 ? 0.0001 : 0.6)); printf("strength 0: at most %u apart\n", most);
        for (u32& p : was) p = 0xFF6496C8; for (u32& p : small_) p = 0x507F7F00; CHECK(blur(small_)); CHECK(apart(was, most) <= 1); printf("one colour, strength 80: at most %u apart\n", most); CHECK(most <= 1);
        for (u32 i = 0; i < W * H; i++) was[i] = i % W < 640 ? 0xFF000000 : 0xFFFFFFFF; for (u32& p : small_) p = 0xFFBF7F00; CHECK(blur(small_)); const u32 l = now(641, 300) & 255; printf("a border, full strength, 64 across: %u in the middle of the two samples\n", l); CHECK(l > 110 && l < 145); CHECK((now(600, 300) & 255) == 0 && (now(700, 300) & 255) >= 254);
        // A game that says when its scene is complete (scene_marked), and a player who wants it without colour: the scene goes into a picture with floats, its edges are smoothed there too, and the game's picture gets the result. Behind that comes a sign: it keeps its colour
        const auto marked = [&](u32 pictures) { scene_marked = true; const u32 at = A + 0x1000000; for (u32 k = 0; k < pictures; k++) { target(false, at); m(0x1D90, 0xFF203060); m(0x1D94, 0xF0); for (u32 y = 0; y < H; y += 4) { const u32 x = 640 + (y + 300) / 4; m(0x8C0, (W - x) << 16 | x); m(0x8C4, 4 << 16 | y); m(0x1D90, 0xFFE0A060); m(0x1D94, 0xF0); } m(0x8C0, W << 16); m(0x8C4, H << 16);
            CHECK(!chip_scene_finished(LOCAL, at, P, W, H)); CHECK(smooth_edges(LOCAL, at, P, W, H, 16, 2)); chip_flip(s, { LOCAL, at, P, W, H }); } target(false, at);
            m(0x2184, 0xFEED0000); m(0x2188, 0xFEED0001); m(0x230C, at); m(0x2310, RESULT); m(0x2314, P); m(0x2318, P); m(0x231C, W * 4); m(0x2320, H); m(0x2324, 0x101); m(0x2328, 0); chip_before_label(s); scene_marked = false; chip_flip(s, { LOCAL, at, P, W, H }); };
        const auto look = [&](u32& coloured, u32& border) { coloured = border = 0; const u32 l = now(100, 300), r = now(1200, 300); for (u32 y = 8; y < H - 8; y++) for (u32 x = 0; x < W; x++) { const u32 c = now(x, y); const int a = c & 255, b = c >> 8 & 255, d = c >> 16 & 255; coloured += std::max({ a, b, d }) - std::min({ a, b, d }) > 1; const auto near_ = [&](u32 o) { return std::abs(a - (int)(o & 255)) <= 2 && std::abs(b - (int)(o >> 8 & 255)) <= 2; }; border += !near_(l) && !near_(r); /* 2: the noise against steps in soft shading */ } printf("   left %08X right %08X\n", l, r); };
        u32 coloured, border, plain; marked(3); look(coloured, plain); printf("a marked scene: %u pixels with colour, %u at the border\n", coloured, plain); CHECK((now(100, 300) & 0xFFFFFF) == 0x203060 && (now(1200, 300) & 0xFFFFFF) == 0xE0A060 && plain > 300);
        colour::set("saturation", "-100"); marked(4); look(coloured, border); printf("without colour: %u pixels with colour, %u at the border\n", coloured, border); CHECK(!coloured && border + border / 4 > plain && border < plain * 3 && (now(1200, 300) & 255) > (now(100, 300) & 255) + 60); colour::set("saturation", "0");
        CHECK(!smooth_edges(LOCAL, 0x6000000, P, W, H, 16, 2));      // no picture there: said, and nothing happens
    }
    chip_stop(); device_stop(); CHECK(validation_messages == 0); printf(wrong ? "%d wrong\n" : "right\n", wrong); fflush(stdout); return wrong != 0;
}
