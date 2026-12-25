// cellGcmSetWaitFlip and cellGcmSetFlip, as an old game uses them: wait for the flip before, draw, flip; also before the very first flip
#include "test.h"
static u32 full, full_words; static u64 make_room(Ppu& c, u8* m) { full++; full_words = A(1); u32 x = A(0); st32(m + x + 8, rd(x)); return 0; }      // the function for a full buffer: begins again
static void old_flip(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000), io = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); const u32 AT = 0x0C000000; CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); u32 control = (u32)L(cellGcmGetControlRegister);
    u32 label = (u32)L(cellGcmGetLabelAddress, 1); CHECK(rd(label) == 0);                                          // nobody has asked for a flip yet, so there is none to wait for (another test may have flipped; that leaves 0 too)
    u32 x = mem(16), f = mem(8); st32(g + x, io); st32(g + x + 4, io + 0x1000); st32(g + x + 8, io); st32(g + x + 12, native_descriptor(make_room)); (void)f; L(cellGcmSetFlipMode, 1); L(cellGcmSetFlipStatus);
    CHECK(!L(cellGcmSetWaitFlip, x)); CHECK(rd(x + 8) == io + 24); const u32 wait[6] = { 0x40060, 0x66606660, 0x40064, 0x10, 0x40068, 0 }; for (u32 i = 0; i < 6; i++) CHECK(rd(io + 4 * i) == wait[i]);
    CHECK(!L(cellGcmSetFlip, x, 1)); CHECK(rd(x + 8) == io + 32 && rd(io + 24) == 0x4E920 && rd(io + 28) == 1); CHECK(L(cellGcmSetFlip, x, 8) == 0xFFFFFFFF802100FFull); CHECK(rd(x + 8) == io + 32);
    CHECK(!L(cellGcmSetWaitFlip, x)); u32 at = rd(x + 8); st32(g + at, 0x40050); st32(g + at + 4, 550001); at += 8;      // a wait right behind the flip, then the reference
    { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); } CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); L(cellGcmResetFlipStatus); st32(g + rd(h), 0x20000000 | AT); _ReadWriteBarrier(); st32(g + control, at - io + AT);
    u64 t = micros(); while (rd(control + 8) != 550001 && micros() - t < 2000000) Sleep(1); CHECK(rd(control + 8) == 550001); t = micros(); while (L(cellGcmGetFlipStatus) && micros() - t < 1000000) Sleep(1); CHECK(!L(cellGcmGetFlipStatus));
    full = 0; st32(g + x + 8, io + 0x1000 - 16); CHECK(!L(cellGcmSetWaitFlip, x)); CHECK(full == 1 && full_words == 6 && rd(x + 8) == io + 24); L(cellGcmSetFlipMode, 2);                                                      // no room: the game's function is asked first
}
// Counted pixels: the answer goes where register 0x1A8 says, also straight into main or graphics memory. { time, never 0, number, 0 }
static void old_report(Ppu& c) {
    u32 p = mem(16), h = mem(4), io = user_memory.take(0x100000, 0x100000), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); const u32 AT = 0x0D000000; CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); const u32 LOW = 0x00800000, place = user_memory.take(0x100000, 0x100000); CHECK(!L(cellGcmMapEaIoAddress, place, LOW, 0x100000)); u32 control = (u32)L(cellGcmGetControlRegister), at = io;
    CHECK(!L(cellGcmGetConfiguration, p)); const u32 local = rd(p), main_at = place + 0x4320, local_at = local + 0x4340; const u32 own = (u32)L(cellGcmGetLabelAddress, 0) + 0x6000 + 0x430;      // the library's reports, behind its labels
    for (u32 x : { main_at, local_at, place + 0x4340, local + 0x4320 }) for (u32 i = 0; i < 16; i += 4) st32(g + x + i, 0); for (u32 i = 0; i < 16; i += 4) st32(g + own + i, 0);
    auto put = [&](u32 method, u32 x) { st32(g + at, 1 << 18 | method); st32(g + at + 4, x); at += 8; }; put(0x1A8, 0xFEED0001); put(0x1800, 0x01000000 | (LOW + 0x4320)); put(0x1A8, 0xFEED0000); put(0x1800, 0x01004340); put(0x1A8, 0x66626660); put(0x1800, 0x01000430); put(0x50, 550002);
    { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); } CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT); _ReadWriteBarrier(); st32(g + control, at - io + AT); u64 t = micros(); while (rd(control + 8) != 550002 && micros() - t < 2000000) Sleep(1); CHECK(rd(control + 8) == 550002);
    CHECK(ld64(g + main_at)); CHECK(ld64(g + local_at)); CHECK(ld64(g + own)); CHECK(!ld64(g + place + 0x4340) && !ld64(g + local + 0x4320)); for (u32 i = 0; i < 8; i += 4) st32(g + local_at + i, 0);
}
static Test t1("oldflip", old_flip), t2("oldreport", old_report);
