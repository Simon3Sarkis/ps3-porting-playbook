// runtime/src/border.cpp without the game: border_test CASE, one case each because border_start counts once
#include "rt.h"
#include "border.h"
#include <cstdio>
namespace tmx { Fn** g_code; u32 g_code_begin = 0x10000, g_code_words = 0x200000; } namespace tmx::rt { u8* g; }
using namespace tmx; using namespace tmx::rt; static int wrong; static const u32 W = 0xF812A4, O = 0x11F71F0, PAGE = 0x1500000;
#define CHECK(x) do { if (!(x)) { wrong++; printf("WRONG line %d: %s\n", __LINE__, #x); } } while (0)
static bool is(u32 l, u32 r, u32 t, u32 b) { return (u32)ld32(g + W) == l && (u32)ld32(g + W + 4) == r && (u32)ld32(g + W + 8) == t && (u32)ld32(g + W + 12) == b; }
static void set(u32 l, u32 r, u32 t, u32 b) { u32 v[] = { l, r, t, b }; for (int i = 0; i < 4; i++) st32(g + W + 4 * i, v[i]); }
static bool console; static TM_FUNC(game_title) { CHECK(console || c.pad0); u8* o = m + O; set(o[0], o[2], o[1], o[3]); }        // as 4CE410 does
static TM_FUNC(game_reset) { set(39, 39, 24, 24); for (u32 i = 0; i < 4; i++) { float f = i & 1 ? 24.f : 39.f; u32 v; memcpy(&v, &f, 4); st32(m + (u32)c.r[3] + 0x11C + 4 * i, v); } st32(m + (u32)c.r[3] + 0x12C, 7); c.r[3] = 5; }
int main(int argc, char** argv) {
    console = argc > 1 && !strcmp(argv[1], "console"); if (console) _putenv_s("TMX_BORDER", "1"); g = (u8*)VirtualAlloc(nullptr, 0x1800000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); g_code = new Fn*[g_code_words](); auto& title = g_code[(0x4CE410 - g_code_begin) / 4]; auto& reset = g_code[(0x49ADD0 - g_code_begin) / 4]; title = game_title; reset = game_reset; border_start();
    static Ppu c; auto player = [&](int l, int t, int r, int b) { u8 v[] = { (u8)l, (u8)t, (u8)r, (u8)b }; memcpy(g + O, v, 4); title(c, g); };
    if (console) { set(40, 40, 24, 24); border_boot(g); CHECK(is(40, 40, 24, 24)); player(39, 24, 39, 24); CHECK(title == game_title && is(39, 39, 24, 24) && g[O] == 39); }
    else {
        set(40, 40, 24, 24); border_boot(g); CHECK(is(0, 0, 0, 0)); set(22, 22, 16, 16); border_boot(g); CHECK(is(22, 22, 16, 16));                             // 480 lines: not ours to change
        player(39, 24, 39, 24); CHECK(is(0, 0, 0, 0) && !ld32(g + O)); player(0, 0, 0, 0); CHECK(is(0, 0, 0, 0)); player(10, 12, 14, 16); CHECK(is(10, 14, 12, 16) && g[O] == 10 && g[O + 1] == 12 && g[O + 2] == 14 && g[O + 3] == 16); player(39, 24, 39, 23); CHECK(is(39, 39, 24, 23) && g[O] == 39 && g[O + 3] == 23);
        c.r[3] = PAGE; reset(c, g); CHECK(is(0, 0, 0, 0) && c.r[3] == 5 && (u32)ld32(g + PAGE + 0x12C) == 7); for (u32 i = 0; i < 4; i++) CHECK(!ld32(g + PAGE + 0x11C + 4 * i));
    }
    printf("%s: %s\n", argc > 1 ? argv[1] : "none", wrong ? "WRONG" : "right"); return wrong != 0;
}
