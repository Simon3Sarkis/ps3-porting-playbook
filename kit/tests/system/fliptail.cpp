// The commands behind a flip: the game reuses a picture's buffer as soon as the flip after it is done, so the reader must have read the rest of the old picture by then, also when something there takes long.
#include "test.h"
#include "game.h"
static std::atomic<u32> told, wrong; static u64 told_one(Ppu& c, u8*) { u32 x = (u32)c.r[3]; if (x & 1 << 20) Sleep(3); if ((x & 0xFFFFF) != ++told) wrong++; return 0; }   // called by the reader's thread for each command EB00: the numbers must come in order
static void flip_tail(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); u32 control = (u32)L(cellGcmGetControlRegister), io = user_memory.take(0x100000, 0x100000); const u32 AT = 0x0A000000, A = 0x40000, B = 0x80000;   // another test may have started the library before
    CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); L(cellGcmSetFlipMode, 1); L(cellGcmSetFlipStatus); L(cellGcmSetUserHandler, native_descriptor(told_one)); u32 number = 0, at = 0; told = wrong = 0; { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); }
    CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT + A); at = io + A; auto word = [&](u32 v) { st32(g + at, v); at += 4; }; auto tell = [&](u32 slow) { word(1 << 18 | 0xEB00); word(++number | slow); }; auto flush = [&] { _ReadWriteBarrier(); st32(g + control, at - io + AT); _ReadWriteBarrier(); };
    for (int n = 0; n < 60; n++) {                                       // like the game: two buffers in turn, pictures of different length, commands handed over in the middle of a picture, a flip, a slow command behind it, the jump
        for (int i = 0; i < 20 + n * 29 % 90; i++) tell(0); flush(); for (int i = 0; i < 5; i++) tell(0); u64 t = micros(); while (L(cellGcmGetFlipStatus) && micros() - t < 2000000) SwitchToThread(); CHECK(!L(cellGcmGetFlipStatus)); L(cellGcmResetFlipStatus);
        word(1 << 18 | 0xE920); word(0); tell(n % 3 ? 1 << 20 : 0); tell(0); flush(); u32 next = n & 1 ? A : B; word(0x20000000 | AT + next); at = io + next;
    }
    flush(); u64 t = micros(); while (told < number && micros() - t < 3000000) Sleep(1); CHECK(told == number && !wrong); printf("  %u of %u commands in order, %u wrong\n", told.load(), number, wrong.load());
    auto marked = game.marked; game.marked = [](u32) { Sleep(300); }; auto hold_up = [&] { word(1 << 18 | 0x1800); word(0x70000000); tell(0); };      // keeps the reader itself busy. EB00 does not: its function runs on a thread of its own
    auto soon = [&] { u64 t = micros(); while (L(cellGcmGetFlipStatus) && micros() - t < 2000000) Sleep(1); return micros() - t < 200000; };
    L(cellGcmResetFlipStatus); word(1 << 18 | 0xE920); word(0); flush(); CHECK(soon());                // also said when nothing follows
    L(cellGcmResetFlipStatus); word(1 << 18 | 0xE920); word(0); u32 next = io + 0xC0000; word(0x20000000 | next - io + AT); at = next; hold_up(); flush(); CHECK(soon());   // and at the jump, so the game need not wait for the next picture
    t = micros(); while (told < number && micros() - t < 3000000) Sleep(1); CHECK(told == number);
    L(cellGcmResetFlipStatus); word(1 << 18 | 0xE920); word(0); tell(0); next = io + 0xD0000; word(0x20000000 | next - io + AT); at = next; hold_up(); flush(); CHECK(soon());   // also with a command between the flip and the jump: that one is read after the flip
    t = micros(); while (told < number && micros() - t < 3000000) Sleep(1); CHECK(told == number); game.marked = marked; L(cellGcmSetUserHandler, 0); L(cellGcmSetFlipMode, 2);
}
static Test t1("fliptail", flip_tail);
