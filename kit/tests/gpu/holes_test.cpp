// Places where the CPU's or an SPU's newer bytes could get lost. Each case says what a console's memory would hold and compares. Uses the renderer as gcm.cpp does.
#include "recording.h"
#include "rsx.h"
#include <cstdarg>
#include <string>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); printf("    log: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
[[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("    STOPPED: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); abort(); } }
using namespace tmx::rt; using namespace tmx::rt::gpu;
static RecordedMemory mem; static State s{}; static u32 W = 1280, H = 720, P = 5120; static int failed;
static void m(u32 a, u32 v) { chip_method(s, a, v); }
static void target(Space sp, u32 off) { m(0x194, sp ? 0xFEED0001 : 0xFEED0000); m(0x210, off); m(0x20C, P); m(0x220, 1); m(0x208, 8 | 1 << 8 | 2 << 5); m(0x198, 0xFEED0000); m(0x214, 0x8000000); m(0x22C, P); m(0x200, W << 16); m(0x204, H << 16); m(0x8C0, W << 16); m(0x8C4, H << 16); m(0x324, 0x01010101); }
static void clear(u32 argb) { m(0x1D90, argb); m(0x1D94, 0xF0); }
static void copy_to_main(Space sp, u32 from, u32 to) { m(0x2184, sp ? 0xFEED0001 : 0xFEED0000); m(0x2188, 0xFEED0001); m(0x230C, from); m(0x2310, to); m(0x2314, P); m(0x2318, P); m(0x231C, W * 4); m(0x2320, H); m(0x2324, 0x101); m(0x2328, 0); }
static void label() { chip_before_label(s); }
static void flip() { chip_flip(s, { LOCAL, 0xC000000, P, W, H }); }
static u32 at(Space sp, u32 off, u32 x, u32 y) { u32 v; memcpy(&v, mem.base[sp] + off + y * P + x * 4, 4); return _byteswap_ulong(v); }
static void put(Space sp, u32 off, u32 x, u32 y, u32 v) { v = _byteswap_ulong(v); memcpy(mem.base[sp] + off + y * P + x * 4, &v, 4); }
static void report(const char* what, u32 wrong, u32 all) { printf("%s %s: %u of %u pixels are not what the console's memory holds\n", wrong ? "HOLE " : "right", what, wrong, all); failed += wrong != 0; }
static u32 compare(Space sp, u32 a, u32 b, u32 y0 = 0, u32 y1 = ~0u) { u32 n = 0; for (u32 y = y0; y < std::min(y1, H); y++) for (u32 x = 0; x < W; x++) n += at(sp, a, x, y) != at(MAIN, b, x, y); return n; }
int main(int, char**) {
    Settings set; set.window = false; set.vsync = false; set.check = true; s.memory = &mem; chip_start(s, set); if (!device.device) return 2; const u32 A = 0x1000000, B = 0x2000000, C = 0x4000000, RESULT = 0x10000000;
    // 1. An old picture in graphics memory; later (another level) the CPU loads new data there: a black picture with a white box, as a sign or a decal has
    target(LOCAL, A); clear(0xFFFF0000); m(0x204, 16 << 16); target(LOCAL, B); clear(0xFF00FF00); for (int i = 0; i < 5; i++) flip();
    for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(LOCAL, A, x, y, x > 300 && x < 700 && y % 22 < 9 ? 0xFFFFFFFF : 0);   // rows of text on nothing
    for (int i = 0; i < 70; i++) flip(); copy_to_main(LOCAL, A, RESULT); label(); report("1 the CPU puts text on black where a picture was, 70 frames ago", compare(LOCAL, A, RESULT), W * H);
    { u32 red = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) red += at(MAIN, RESULT, x, y) == 0xFFFF0000; printf("      %u pixels show the old red picture\n", red); }
    // 1b. the same with noise everywhere
    target(LOCAL, C); clear(0xFFFF0000); target(LOCAL, B); clear(0xFF00FF00); flip(); for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(LOCAL, C, x, y, x * 2654435761u ^ y * 40503u); flip(); copy_to_main(LOCAL, C, RESULT); label(); report("1b the CPU puts noise there", compare(LOCAL, C, RESULT), W * H);
    // 2. The chip waits for a label (0x68) and an SPU writes into graphics memory meanwhile
    for (Space sp : { LOCAL, MAIN }) { u32 a = 0x5000000 + sp * 0x1000000; target(sp, a); clear(0xFF0000FF); label(); target(LOCAL, B); clear(0xFF00FF00); m(0x68, 1); for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(sp, a, x, y, x * 2654435761u ^ y * 40503u | 1); chip_waited(s); copy_to_main(sp, a, RESULT); label(); report(sp ? "2b an SPU writes main memory while the chip waits for its label" : "2 an SPU writes graphics memory while the chip waits for its label", compare(sp, a, RESULT), W * H); }
    // 3. The chip draws into rows 0..99 of a picture in main memory, an SPU writes rows 400..499 of it at the same time
    { u32 a = 0x7000000; target(MAIN, a); clear(0xFF101010); label(); m(0x8C4, 100 << 16); clear(0xFF00FFFF); for (u32 y = 400; y < 500; y++) for (u32 x = 0; x < W; x++) put(MAIN, a, x, y, 0xABCD0000 | x); label(); u32 n = 0; for (u32 y = 400; y < 500; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, a, x, y) != (0xABCD0000 | x); report("3 an SPU writes rows the chip did not draw on", n, W * 100); m(0x8C4, H << 16); }
    // 4. A flip without a label: what was drawn into main memory
    { u32 a = 0x7800000; target(MAIN, a); clear(0xFF123456); flip(); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, a, x, y) != 0xFF123456; report("4 main memory after a flip was reported, without a label", n, W * H); label(); n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, a, x, y) != 0xFF123456; report("4b after the next label", n, W * H); }
    // 5. A small change in a texture that never changed before: frames until it is seen
    for (u32 size : { 128u, 512u, 1024u }) {
        TextureInfo t{}; t.space = LOCAL; t.offset = 0x9000000; t.width = t.height = size; t.depth = t.levels = t.faces = 1; t.pitch = size * 4; t.bytes = size * size * 4; t.linear = true; t.chip_format = 0x85; t.format = VK_FORMAT_B8G8R8A8_UNORM; t.type = VK_IMAGE_TYPE_2D; t.view = VK_IMAGE_VIEW_TYPE_2D; t.offset += size * 4096;
        VkDescriptorImageInfo o; u32 worst = 0, sum = 0, tries = 0; for (u32 k = 0; k < 6; k++) { TextureInfo q = t; q.offset += k * 0x500080 % 0x3000000 & ~127u; for (u32 i = 0; i < 60 + k * 7; i++) { bind_texture(s, 0, false, q, o); flip(); } u64 up = statistics.uploads; for (u32 y = 40; y < 60; y++) for (u32 x = 40; x < 56; x++) ((u32*)(mem.base[0] + q.offset))[y * size + x] = 0x12345678; u32 f = 0; for (; f < 400; f++) { bind_texture(s, 0, false, q, o); if (statistics.uploads != up) break; flip(); } worst = std::max(worst, f); sum += f; tries++; }
        printf("%s 5 a letter of 16x20 pixels written into a %ux%u texture is seen after %.1f frames on average, %u at worst\n", worst > 1 ? "HOLE " : "right", size, size, (double)sum / tries, worst); failed += worst > 1;
    }
    // 6. A picture that is newer than memory begins in the middle of a page: somebody writes in front of it, in the same page, and it must stay
    { u32 a = 0xA000800; target(LOCAL, a); clear(0xFF654321); for (u32 i = 0; i < 0x800; i += 4) memset(mem.base[0] + a - 0x800 + i, (int)i | 1, 4); memset(mem.base[0] + a + (u64)P * H, 7, 256); flip(); copy_to_main(LOCAL, a, RESULT); label(); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != 0xFF654321; report("6 a neighbour in the same page was written", n, W * H); }
    // 7. The CPU loads a picture, the chip draws a box on it in the same frame: both must be there, although memory was written before the look at it
    { u32 a = 0xB000000; target(LOCAL, a); clear(0xFF111111); target(LOCAL, B); clear(0xFF00FF00); flip(); for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(LOCAL, a, x, y, 0xFF000000 | x * 7 + y); target(LOCAL, a); m(0x8C0, 100 << 16 | 50); m(0x8C4, 60 << 16 | 40); clear(0xFFABCDEF); m(0x8C0, W << 16); m(0x8C4, H << 16); flip(); copy_to_main(LOCAL, a, RESULT); label();
        u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != (x >= 50 && x < 150 && y >= 40 && y < 100 ? 0xFFABCDEF : (0xFF000000 | x * 7 + y)); report("7 the CPU loads a picture and the chip draws on it", n, W * H); }
    // 8. Pictures that begin in the middle of a page, and what lies in front of them: the sums of the shared page must always be those of the last look
    auto beside = [&](u32 a) { static u32 k; k++; memset(mem.base[0] + a - 0x800, (int)k, 64); }; auto wrong = [&](u32 a, u32 v, u32 but = 0) { copy_to_main(LOCAL, a, RESULT); label(); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != v && !(y == 0 && x < but); return n; };
    { u32 a = 0xC800800; target(LOCAL, a); clear(0xFF111111); write_back(LOCAL, 0, ~0u); clear(0xFF222222); beside(a); flip(); report("8 drawn, given to memory, drawn again, then the neighbour writes", wrong(a, 0xFF222222), W * H); }
    { u32 a = 0xD000800; target(LOCAL, a); clear(0xFF111111); write_back(LOCAL, 0, ~0u); clear(0xFF222222); for (u32 k = 1; k < 3; k++) { for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(LOCAL, a, x, y, 0xFF000000 | x * k + y); flip(); } target(LOCAL, a); clear(0xFF333333); beside(a); flip(); report("8b the CPU loads it twice, the chip draws, then the neighbour writes", wrong(a, 0xFF333333), W * H); }
    { u32 a = 0xD800800; target(LOCAL, a); clear(0xFF444444); flip(); cpu_will_change(LOCAL, a, 64); for (u32 x = 0; x < 16; x++) put(LOCAL, a, x, 0, 0xFF555555); changed_by_cpu(LOCAL, a, 64); beside(a); flip(); u32 n = wrong(a, 0xFF444444, 16); for (u32 x = 0; x < 16; x++) n += at(MAIN, RESULT, x, 0) != 0xFF555555; report("8c 16 pixels written by hand into a drawn picture, then the neighbour writes", n, W * H); }
    { u32 a = 0xE800800; target(LOCAL, a); clear(0xFF444444); u32 w = W, h = H; W = 64; H = 1; target(LOCAL, a + 256); clear(0xFF555555); write_back(LOCAL, a + 256, 256); W = w; H = h; beside(a); flip(); copy_to_main(LOCAL, a, RESULT); label(); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != (y == 0 && x >= 64 && x < 128 ? 0xFF555555 : 0xFF444444); report("8d a small picture inside a drawn one goes to memory, then the neighbour writes", n, W * H); }
    // 9. The CPU writes after the last look, and we write into the same page by hand: its bytes must not be taken for ours
    { u32 a = 0xE000000; target(LOCAL, a); clear(0xFF666666); write_back(LOCAL, 0, ~0u); m(0x8C4, 50 << 16 | 300); clear(0xFF888888); m(0x8C4, H << 16); flip(); for (u32 x = 0; x < 1000; x++) put(LOCAL, a, x, 2, 0xFF000000 | x); cpu_will_change(LOCAL, a + 2 * P, 64); for (u32 x = 0; x < 16; x++) put(LOCAL, a, x, 2, 0xFF777777); changed_by_cpu(LOCAL, a + 2 * P, 64); flip(); copy_to_main(LOCAL, a, RESULT); label(); report("9 the CPU and we write into one page", compare(LOCAL, a, RESULT, 0, 100), W * 100); }
    // 10. As 3, but beside it: columns the chip did not draw on
    { u32 a = 0x8800000; target(MAIN, a); clear(0xFF101010); label(); m(0x8C0, 100 << 16); clear(0xFF00FFFF); for (u32 y = 0; y < H; y++) for (u32 x = 400; x < 500; x++) put(MAIN, a, x, y, 0xABCD0000 | x); label(); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 400; x < 500; x++) n += at(MAIN, a, x, y) != (0xABCD0000 | x); report("10 an SPU writes columns the chip did not draw on", n, H * 100); m(0x8C0, W << 16); }
    // 11. Depth in floats (0x3B0): the console's bytes, 8 bits of exponent, 16 of mantissa and the stencil, come and go as they are, also beyond 1
    if (!device.free_depth) printf("11 is left out: this card keeps depth between 0 and 1\n"); else {
        const u32 z = 0x8000000; auto bits = [](u32 x, u32 y) { u32 v = x * 2654435761u ^ y * 40503u; return (1 + (v >> 24) % 254) << 24 | (v & 0xFFFFFF); }; m(0x3B0, 0x101000); target(LOCAL, A); m(0x32C, 0xFF); m(0x1D8C, 0x8F00005A); m(0x1D94, 3); copy_to_main(LOCAL, z, RESULT); label();
        u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != 0x8F00005A; report("11 depth in floats is cleared to 65536", n, W * H); flip();
        for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(LOCAL, z, x, y, bits(x, y)); flip(); target(LOCAL, A); m(0x8C0, 100 << 16 | 50); m(0x8C4, 60 << 16 | 40); m(0x1D94, 3); m(0x8C0, W << 16); m(0x8C4, H << 16);
        // 11c. a texture of that format (91) is the picture on the card itself: nothing goes over memory for it
        { TextureInfo t{}; t.space = LOCAL; t.offset = z; t.width = W; t.height = H; t.depth = t.levels = t.faces = 1; t.pitch = P; t.bytes = P * H; t.linear = true; t.chip_format = 0x91; t.format = VK_FORMAT_D32_SFLOAT; t.type = VK_IMAGE_TYPE_2D; t.view = VK_IMAGE_VIEW_TYPE_2D; target(LOCAL, B); clear(0xFF00FF00); render_end();
          const u64 before = statistics.uploads + statistics.forced_stores; VkDescriptorImageInfo o; const bool got = bind_texture(s, 0, false, t, o); report("11c depth in floats is read as a texture", !got || statistics.uploads + statistics.forced_stores != before ? W * H : 0, W * H); }
        copy_to_main(LOCAL, z, RESULT); write_back(LOCAL, 0, ~0u); label();
        n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) { const u32 v = x >= 50 && x < 150 && y >= 40 && y < 100 ? 0x8F00005A : bits(x, y); n += at(MAIN, RESULT, x, y) != v || at(LOCAL, z, x, y) != v; } report("11b the CPU loads depth in floats and the chip clears a part", n, W * H); m(0x3B0, 0);
    }
    printf("%d holes, %u validation messages\n", failed, validation_messages); if (validation_messages) failed++; chip_stop(); device_stop(); return failed;
}
