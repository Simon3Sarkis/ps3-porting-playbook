// Without a card (TMX_NULL_GPU) nothing is drawn, but the chip's copies in memory (NV0039, and NV3089 where nothing is scaled) are made: a game that keeps sounds in graphics memory reads them again from main memory.
#include "test.h"
static std::atomic<u32> told; static u64 told_it(Ppu& c, u8*) { told = (u32)c.r[3]; return 0; }
static void null_copy(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); const u32 control = (u32)L(cellGcmGetControlRegister), io = user_memory.take(0x100000, 0x100000), AT = 0x0E800000; CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000));
    { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); } CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); L(cellGcmSetUserHandler, native_descriptor(told_it)); told = 0;
    const u32 kLocal = 0x700000, from = io + 0x40000, back = io + 0x80000; for (u32 i = 0; i < 0x1000; i++) g[from + i] = (u8)(i * 7 + (i >> 8)), g[back + i] = 0xEE, g[io + 0x90000 + i] = 0xDD;
    st32(g + rd(h), 0x20000000 | AT); u32 at = io; auto word = [&](u32 v) { st32(g + at, v); at += 4; };
    auto copy = [&](u32 source, u32 a, u32 target, u32 b, u32 pa, u32 pb, u32 row, u32 rows) { word(2 << 18 | 0x2184); word(source); word(target); word(8 << 18 | 0x230C); for (u32 v : { a, b, pa, pb, row, rows, 0x101u, 0u }) word(v); };      // the last value starts it
    const u32 MAIN = 0xFEED0001, LOCAL = 0xFEED0000;
    copy(MAIN, AT + 0x40000, LOCAL, kLocal, 0, 0, 0x1000, 1); copy(LOCAL, kLocal, MAIN, AT + 0x80000, 0x100, 0x200, 0x80, 4);      // in one piece there, in rows back
    // an image of 4 bytes a pixel, 0x40 x 4 out of rows of 0x100 bytes, from its pixel 8, 1 on, to pixel 4, 2 of rows of 0x200 bytes; cut to 0x30 x 2
    word(1 << 18 | 0xC184); word(LOCAL); word(1 << 18 | 0x6188); word(MAIN); word(4 << 18 | 0x6300); for (u32 v : { 10u, 0x200u << 16 | 0x200, 0u, AT + 0x90000 }) word(v); word(1 << 18 | 0xC198); word(0x313371C3);
    word(8 << 18 | 0xC300); for (u32 v : { 3u, 3u, 2u << 16 | 4, 2u << 16 | 0x30, 2u << 16 | 4, 4u << 16 | 0x40, 1u << 20, 1u << 20 }) word(v); word(4 << 18 | 0xC400); for (u32 v : { 0x10u << 16 | 0x40, 0x100u | 1 << 16, kLocal, 1u << 20 | 8 << 4 }) word(v);
    word(1 << 18 | 0xEB00); word(1); _ReadWriteBarrier(); st32(g + control, at - io + AT); { u64 t = micros(); while (!told && micros() - t < 2000000) Sleep(1); } CHECK(told == 1);
    u32 wrong = 0; for (u32 i = 0; i < 0x1000; i++) { const u32 row = i / 0x200, x = i % 0x200; wrong += g[back + i] != (row < 4 && x < 0x80 ? g[from + row * 0x100 + x] : 0xEE); } for (u32 i = 0; i < 0x1000; i++) { const u32 y = i / 0x200, x = i % 0x200; const bool in = y >= 2 && y < 4 && x >= 16 && x < 16 + 0x30 * 4; wrong += g[io + 0x90000 + i] != (in ? g[from + (y - 1) * 0x100 + x + 16] : 0xDD); }
    CHECK(!wrong); printf("  %u bytes wrong\n", wrong); L(cellGcmSetUserHandler, 0);
}
static Test t1("nullcopy", null_copy);
