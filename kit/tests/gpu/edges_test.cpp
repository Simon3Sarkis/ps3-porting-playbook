// The smoothing of edges on the card (edges_scene.inc), called as a game's own part calls it (gpu::smooth_edges). Always with Vulkan's validation layer.
//   edges_test                        pictures made here: what has no edge stays, a slanted border gets steps in between, alpha stays, a picture that was the second target too, twice the size
//   edges_test BEFORE AFTER LEAST SHARE    1280x720 pixels A R G B as a game had them before and after its SPUs worked: counts other pixels. At most 3 % of those the game changed may be other: at the picture's border the SPUs read what lies beyond it, and where two of their tiles meet they leave seams; we do neither. The files belong to a game and to nobody else
#include "recording.h"
#include "rsx.h"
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
int main(int n, char** v) {
    const bool real = n >= 5; Settings set; set.window = false; set.vsync = false; set.check = true; if (n == 2) set.scale = (float)atof(v[1]); s.memory = &mem; chip_start(s, set); if (!device.device) return 2;
    if (real) {
        std::vector<u32> want(W * H); for (int k = 0; k < 2; k++) { FILE* f = fopen(v[1 + k], "rb"); if (!f || fread((k ? want : was).data(), 4, W * H, f) != W * H) { printf("no file %s\n", v[1 + k]); return 2; } fclose(f); } for (auto* x : { &was, &want }) for (u32& p : *x) p = _byteswap_ulong(p);
        CHECK(smooth(false, A, (u32)atoi(v[3]), (u32)atoi(v[4]))); u32 other = 0, changed = 0, most = 0, seen = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) { const u32 a = now(x, y), b = want[y * W + x]; changed += b != was[y * W + x]; if (a == b) continue; other++; for (u32 k = 0; k < 32; k += 8) most = std::max<u32>(most, (u32)std::abs((int)(a >> k & 255) - (int)(b >> k & 255))); if (seen++ < 6) printf("   at %u, %u: %08X, the game has %08X, before %08X\n", x, y, a, b, was[y * W + x]); }
        printf("the game changed %u pixels; %u are other here, at most by %u\n", changed, other, most); CHECK(changed && other * 100 <= changed * 3);
    } else {
        for (bool second : { false, true }) {
            const u32 off = second ? A + 0x800000 : A; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) was[y * W + x] = (x * 7 + y) << 24 | (x < 640 ? 0x404040 + (x / 40) * 0x010101 : (x - 640) * 4 > y + 300 ? 0xE0C0A0 : 0x202830);      // left: soft shading; right: a steep border, a step to the side every four lines
            CHECK(smooth(second, off, 16, 2)); u32 left = 0, alpha = 0, between = 0, far_ = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) { const u32 a = now(x, y), b = was[y * W + x]; alpha += a >> 24 != b >> 24; if (x < 639) left += a != b; else if (a != b) { between++; const int d = (int)(x - 640) * 4 - (int)(y + 300); far_ += d < -8 || d > 12; } }
            printf("%s target: %u pixels of soft shading changed, %u of alpha, %u at the border, %u far from it\n", second ? "second" : "first", left, alpha, between, far_); CHECK(!left && !alpha && !far_); CHECK(between > 600 && between < 1500);
        }
        CHECK(!smooth_edges(LOCAL, 0x6000000, P, W, H, 16, 2));      // no picture there: said, and nothing happens
    }
    chip_stop(); device_stop(); CHECK(validation_messages == 0); printf(wrong ? "%d wrong\n" : "right\n", wrong); fflush(stdout); return wrong != 0;
}
