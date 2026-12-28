// The jump right behind a flip, in a game that takes a label of its own before the flip as the end of the picture: it writes over the jump as soon as the label is there, while the flip still waits for the screen.
#include "test.h"
#include "gpu.h"
#include "window.h"
static std::atomic<u32> told, wrong; static u64 told_it(Ppu& c, u8*) { if ((u32)c.r[3] != ++told) wrong++; return 0; }      // called by the reader for each command EB00: the numbers must come in order
static std::atomic<int> slow; static bool hold() { return slow.fetch_sub(1) > 0; }                                            // a screen that takes its time: the flip stands for 2 ms each time that this says so
static void label_flip(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); u32 control = (u32)L(cellGcmGetControlRegister), io = user_memory.take(0x100000, 0x100000); const u32 AT = 0x0D800000;
    CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); L(cellGcmSetFlipMode, 1); L(cellGcmSetUserHandler, native_descriptor(told_it)); told = wrong = 0; { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); }
    CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT); u32 at = io, number = 0; const u32 label = (u32)L(cellGcmGetLabelAddress, 0x60), TRAP = io + 0xF0000; st32(g + label, 0);
    auto word = [&](u32 v) { st32(g + at, v); at += 4; }; auto tell = [&] { word(1 << 18 | 0xEB00); word(++number); }; auto flush = [&] { _ReadWriteBarrier(); st32(g + control, at - io + AT); _ReadWriteBarrier(); }; auto was = gpu::window_hooks.held; gpu::window_hooks.held = hold; u32 late = 0;
    auto jump = [&](int n, u32 to) { return n & 1 ? (to - io + AT) | 1 : 0x20000000 | (to - io + AT); };                      // both ways to write one
    auto trap = [&](u32 where, u32 on) { st32(g + where + 4, 0xFFFFF); st32(g + where + 8, 0x20000000 | (on - io + AT)); _ReadWriteBarrier(); st32(g + where, 1 << 18 | 0xEB00); };      // new commands in the old place: a number out of order, and then on, so that a mistake is counted and does not end the program
    for (int n = 0; n < 30; n++) {
        const u32 next = io + (n + 1) % 4 * 0x20000; const bool handed = n % 5 != 4; for (int i = 0; i < 1 + n * 7 % 20; i++) tell(); if (n % 3 == 2) { word(1 << 18 | 0x64); word(0x600); word(1 << 18 | 0x6C); word(n + 1); } else { word(1 << 18 | 0x1D6C); word(0x600); word(1 << 18 | (n % 3 ? 0x1D74 : 0x1D70)); word(n % 3 ? n + 1 : (n + 1) << 16); } static const u32 ways[] = { 0xE920, 0xE924 };
        slow = 4; word(1 << 18 | ways[n / 2 % 2]); word(0); const u32 behind = at;
        if (handed) { word(jump(n, next)); at = next; tell(); flush(); }                                                        // the jump is handed over with the flip
        else { trap(TRAP, next); st32(g + at, 0x20000000 | (TRAP - io + AT)); flush(); }                                        // not yet: what stands there is old and leads nowhere
        u64 t = micros(); while (rd(label) != (u32)(n + 1) && micros() - t < 2000000) _mm_pause(); CHECK(rd(label) == (u32)(n + 1)); late += slow > 0;      // the label is there, the flip still stands
        if (handed) trap(behind, next); else { st32(g + behind, jump(n, next)); at = next; tell(); flush(); }
        t = micros(); while (told < number && micros() - t < 2000000) Sleep(1); CHECK(told == number);
    }
    CHECK(!wrong); CHECK(late > 20); printf("  %u of %u commands in order, %u wrong; the label came before the end of the flip %u times\n", told.load(), number, wrong.load(), late); gpu::window_hooks.held = was; L(cellGcmSetUserHandler, 0); L(cellGcmSetFlipMode, 2);
}
static Test t1("labelflip", label_flip);
