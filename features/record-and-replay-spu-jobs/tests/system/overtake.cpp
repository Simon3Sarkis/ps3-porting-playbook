// The game's two buffers in turn; the reader has fallen asleep at the end of the last one (a long picture), then the next picture is handed over and the one after it is written at once over the old buffer
#include "test.h"
#include "waits.h"
#include <thread>
static std::atomic<u32> told, wrong; static HANDLE reader; static u64 told_one(Ppu& c, u8*) { u32 x = (u32)c.r[3]; if (!reader) DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &reader, 0, false, DUPLICATE_SAME_ACCESS); if (x != ++told) { wrong++; told = x; } return 0; }
static void run(Ppu& c, int pictures, u32 long_ms, bool slow) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); u32 control = (u32)L(cellGcmGetControlRegister), io = user_memory.take(0x100000, 0x100000); const u32 AT = 0x0B000000, A = 0x40000, B = 0x80000;
    CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); L(cellGcmSetFlipMode, 1); L(cellGcmSetFlipStatus); L(cellGcmSetUserHandler, native_descriptor(told_one)); u32 number = 0, at = 0, lost = 0; told = wrong = 0; Sleep(20); double write_us = getenv("WRITE_US") ? atof(getenv("WRITE_US")) : 0; if (getenv("LONG_MS")) long_ms = atoi(getenv("LONG_MS")); reader = nullptr; std::thread wake;
    CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT + A); at = io + A; auto word = [&](u32 v) { st32(g + at, v); at += 4; }; auto tell = [&] { word(1 << 18 | 0xEB00); word(++number); }; auto flush = [&] { _ReadWriteBarrier(); st32(g + control, at - io + AT); _ReadWriteBarrier(); };
    for (int n = 0; n < pictures; n++) {
        c.lr = 0x688574; CHECK(!L(cellGcmAddressToOffset, at, h)); c.lr = 0;           // where the game asks when it starts a picture (reader_leaves waits here)
        for (int i = 0; i < 20 + n * 29 % 90; i++) { u64 w = __rdtsc(); while (__rdtsc() - w < (u64)(write_us * (double)ticks_per_micro)) _mm_pause(); tell(); } if (long_ms) Sleep(long_ms); for (int i = 0; i < 5; i++) tell(); u64 t = micros(); while (L(cellGcmGetFlipStatus) && micros() - t < 2000000) SwitchToThread(); if (L(cellGcmGetFlipStatus)) { printf("  picture %d: the flip before it never came, reader at %X, put %X\n", n, rd(control + 4), rd(control)); lost++; bad++; break; } L(cellGcmResetFlipStatus);
        word(1 << 18 | 0xE920); word(0); tell(); if (slow && n % 4 == 1) { while (rd(control + 4) != rd(control)) Sleep(1); Sleep(5); SuspendThread(reader); if (wake.joinable()) wake.join(); wake = std::thread([] { Sleep(400); ResumeThread(reader); }); } flush();   // slow: the reader has read all and sleeps, and on a busy PC gets no processor for 0.4 s
        u32 next = n & 1 ? A : B; word(0x20000000 | AT + next); at = io + next;
    }
    if (wake.joinable()) wake.join(); flush(); u64 t = micros(); while (told < number && micros() - t < 2000000) Sleep(1); printf("  %u of %u commands, %u out of order, %u flips lost\n", told.load(), number, wrong.load(), lost); CHECK(told == number && !wrong); L(cellGcmSetUserHandler, 0); L(cellGcmSetFlipMode, 2);
}
static void overtake(Ppu& c) { run(c, 60, 70, false); }
static void overtakeslow(Ppu& c) { run(c, 16, 0, true); }
static Test t1("overtake", overtake), t2("overtakeslow", overtakeslow);
