// What Sony's font libraries need from the runtime (fonts_support.cpp). The libraries themselves have a test of their own: tests/fonts/run.py
#include "test.h"
static std::atomic<int> compared{ 0 };
static u64 by_key(Ppu& c, u8* m) { compared++; u32 a = (u32)ld32(m + A(0)), b = (u32)ld32(m + A(1)); return a < b ? (u64)-5 : a > b ? 7 : 0; }
static u64 upside_down(Ppu& c, u8* m) { u64 a = ld16(m + A(0)), b = ld16(m + A(1)); return (u32)(s32)((s64)b - (s64)a); }   // like the compiler's code: only the low 32 bits count
static void strings(Ppu& c) {
    u32 s = str("/dev_flash/data/font/x.ttf"), b = mem(16); CHECK(L(_sys_strrchr, s, '/') == s + 20); CHECK(L(_sys_strrchr, s, '.') == s + 22); CHECK(L(_sys_strrchr, s, '#') == 0); CHECK(L(_sys_strrchr, s, 0) == s + 26); CHECK(L(_sys_strrchr, s, 0xFFFFFF00u | 'v') == s + 3);
    for (u32 i = 0; i < 16; i++) g[b + i] = (u8)(i * 40); CHECK(L(_sys_memchr, b, 80, 16) == b + 2); CHECK(L(_sys_memchr, b, 0x150, 16) == b + 2); CHECK(L(_sys_memchr, b, 80, 2) == 0); CHECK(L(_sys_memchr, b, 80, 3) == b + 2); CHECK(L(_sys_memchr, b, 1, 16) == 0); CHECK(L(_sys_memchr, b, 0, 0) == 0); CHECK(L(_sys_memchr, 0, 0, 5) == 0); CHECK(L(_sys_memchr, b, 240, 16) == b + 6);
}
static void kinds(Ppu& c) {
    for (int k = -3; k < 300; k++) {
        u64 r = L(__sys_look_ctype_table, (u64)(s64)k); bool in = k >= 0 && k < 128; CHECK(!!(r & 1) == (in && isupper(k))); CHECK(!!(r & 2) == (in && islower(k))); CHECK(!!(r & 4) == (in && isdigit(k))); CHECK(!!(r & 7) == (in && isalnum(k))); CHECK(!!(r & 0x44) == (in && isxdigit(k)));
        CHECK(!!(r & 8) == (in && isspace(k))); CHECK(!!(r & 0x10) == (in && ispunct(k))); CHECK(!!(r & 0x20) == (in && iscntrl(k))); CHECK(!!(r & 0x97) == (in && isprint(k)));
    }
}
static void sorting(Ppu& c) {
    u32 f = native_descriptor(by_key), d = native_descriptor(upside_down); size_t pieces = library_memory.used.size(); u32 rnd = 12345;
    for (u32 size : { 4u, 8u, 12u, 16u, 40u }) for (u32 n : { 0u, 1u, 2u, 3u, 17u, 1000u }) {
        u32 a = mem(n * size + 32); memset(g + a, 0xEE, n * size + 32); std::vector<std::pair<u32, u32>> want; for (u32 i = 0; i < n; i++) { rnd = rnd * 1103515245 + 12345; u32 k = rnd >> 24; st32(g + a + i * size, k); if (size > 4) st32(g + a + i * size + size - 4, i); want.push_back({ k, i }); } std::sort(want.begin(), want.end());
        u64 sp = c.r[1], toc = c.r[2]; L(_sys_qsort, a, n, size, f); CHECK(c.r[1] == sp && c.r[2] == toc); int wrong = 0; for (u32 i = 0; i < n; i++) if (rd(a + i * size) != want[i].first || (size > 4 && rd(a + i * size + size - 4) != want[i].second)) wrong++; CHECK(!wrong); for (u32 i = 0; i < 32; i++) CHECK(g[a + n * size + i] == 0xEE); library_memory.give(a);
    }
    CHECK(compared > 1000); u32 a = mem(20); for (u32 i = 0; i < 10; i++) st16(g + a + 2 * i, i * 7 % 10); L(_sys_qsort, a, 10, 2, d); for (u32 i = 0; i < 10; i++) CHECK(ld16(g + a + 2 * i) == 9 - i); library_memory.give(a); CHECK(library_memory.used.size() == pieces);
    go(c, 6, [&](Ppu& c, int k) { for (int n = 0; n < 20; n++) { u32 a = mem(400); for (u32 i = 0; i < 100; i++) st32(g + a + 4 * i, (i * 37 + (u32)k) % 100); L(_sys_qsort, a, 100, 4, f); for (u32 i = 0; i < 100; i++) CHECK(rd(a + 4 * i) == i); library_memory.give(a); } });
}
static void gcm_state(Ppu& c) {   // the first step of the start, called alone, changes nothing the game can see, neither before nor after the start
    u32 config = mem(32), again = mem(32), context = mem(8); CHECK(L(_cellGcmFunc15, context) == 0); CHECK(rd(context) == 0); u32 control = (u32)L(cellGcmGetControlRegister, 0); if (!control) return; L(cellGcmGetConfiguration, config); u32 put = rd(control), get = rd(control + 4); CHECK(L(_cellGcmFunc15, context) == 0); L(cellGcmGetConfiguration, again); CHECK(!memcmp(g + config, g + again, 24)); CHECK(rd(control) == put && rd(control + 4) == get); CHECK(L(cellGcmGetControlRegister, 0) == control);
}
static Test t1("fontstrings", strings), t2("fontkinds", kinds), t3("fontsort", sorting), t4("gcmstate", gcm_state);
