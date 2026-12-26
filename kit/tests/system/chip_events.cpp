// The game's functions for events of the graphics chip run beside the thread that reads the commands: one that waits for something further on in the commands must not stop them. And small calls around them
#include "test.h"
static std::atomic<u32> marks, flips_done; static u32 further;
static u64 on_mark(Ppu& c, u8* m) { u64 t = micros(); while (rd(further) != 0x55 && micros() - t < 3000000) Sleep(1); CHECK(rd(further) == 0x55); CHECK(A(0) == 0x1234); marks++; (void)m; return 0; }
static u64 on_flip(Ppu& c, u8*) { CHECK(A(0) == 1); flips_done++; return 0; }
static void events(Ppu& c) {
    u32 p = mem(16), h = mem(16), ring = user_memory.take(0x100000, 0x100000), io = user_memory.take(0x100000, 0x100000), more = user_memory.take(0x200000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); const u32 AT = 0x09000000; CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); u32 control = (u32)L(cellGcmGetControlRegister);
    further = (u32)L(cellGcmGetLabelAddress, 77); st32(g + further, 0); L(cellGcmSetUserHandler, native_descriptor(on_mark)); L(cellGcmSetFlipHandler, native_descriptor(on_flip)); const u64 before = micros(); L(cellGcmSetFlipMode, 1); u32 at = io; auto put = [&](u32 method, u32 x) { st32(g + at, 1 << 18 | method); st32(g + at + 4, x); at += 8; };
    put(0xEB00, 0x1234); put(0x1D6C, 77 * 16); put(0x1D74, 0x55); put(0xE920, 0); put(0x50, 550003); { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); } CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT); _ReadWriteBarrier(); st32(g + control, at - io + AT);
    u64 t = micros(); while ((rd(control + 8) != 550003 || !marks || !flips_done) && micros() - t < 4000000) Sleep(1); CHECK(rd(control + 8) == 550003); CHECK(marks == 1); CHECK(flips_done == 1); const u64 last = L(cellGcmGetLastFlipTime); CHECK(last >= before && last <= micros()); L(cellGcmSetUserHandler, 0); L(cellGcmSetFlipHandler, 0); L(cellGcmSetFlipMode, 2);
    CHECK(!L(cellGcmMapMainMemory, more, 0x200000, h)); CHECK(!L(cellGcmAddressToOffset, more + 0x123450, h + 4)); CHECK(rd(h + 4) == rd(h) + 0x123450); CHECK(!L(cellGcmIoOffsetToAddress, rd(h) + 0x1FFFF0, h + 8)); CHECK(rd(h + 8) == more + 0x1FFFF0); CHECK(L(cellGcmMapMainMemory, more + 4, 0x100000, h)); CHECK(!L(cellGcmUnmapEaIoAddress, more)); CHECK(!L(cellGcmUnmapEaIoAddress, more + 0x100000));
    const u32 report = (u32)L(cellGcmGetLabelAddress, 0) + 0x6000 + 5 * 16; st32(g + report + 8, 4711); CHECK(L(cellGcmGetReport, 1, 5) == 4711);
    CHECK(L(cellRtcGetDayOfWeek, 2026, 12, 26) == 6); CHECK(L(cellRtcGetDayOfWeek, 2000, 2, 29) == 2); CHECK((s64)L(cellRtcGetDayOfWeek, 2001, 2, 29) < 0); u32 o = mem(256); CHECK(L(cellAudioOutGetNumberOfDevice, 0) == 1); CHECK(!L(cellAudioOutGetState, 0, 0, o)); CHECK(g[o] == 0 && g[o + 9] == 2 && g[o + 10] == 4); CHECK((s64)L(cellAudioOutGetState, 1, 0, o) < 0); CHECK(!L(cellAudioOutGetDeviceInfo, 0, 0, o)); CHECK(g[o + 1] == 1 && g[o + 13] == 2);
}
// Sound that is added to what others have written: into the block behind the next one, two channels of eight
static void added(Ppu& c) {
    L(cellAudioInit); u32 a = mem(64), q = mem(32), s = mem(256 * 8); st64(g + a, 8); st64(g + a + 8, 8); st64(g + a + 16, 0); CHECK(!L(cellAudioPortOpen, a, a + 32)); u32 port = rd(a + 32); CHECK(!L(cellAudioGetPortConfig, port, a)); const u32 index = rd(a), at = rd(a + 28); for (u32 i = 0; i < 512; i++) stf(g + s + 4 * i, i & 1 ? -0.25 : 0.5);
    const u32 to = at + (u32)((ld64(g + index) + 1) % 8) * 256 * 32; for (u32 i = 0; i < 8; i++) stf(g + to + 4 * i, 0.125); c.f[1] = 0.5; CHECK(!L(cellAudioAdd2chData, port, s, 256)); c.f[1] = 0.5; CHECK(!L(cellAudioAdd2chData, port, s, 256)); CHECK(ldf(g + to) == 0.625 && ldf(g + to + 4) == -0.125 && ldf(g + to + 8) == 0.125); CHECK(ldf(g + to + 32) == 0.5 && ldf(g + to + 36) == -0.25);
    CHECK(L(cellAudioAdd2chData, port, s, 255) == 0xFFFFFFFF80310704ull); CHECK(!L(cellAudioPortClose, port)); CHECK(!L(cellAudioCreateNotifyEventQueue, q, q + 8)); CHECK(rd(q) && ld64(g + q + 8)); CHECK(event_queue_by_key(ld64(g + q + 8)) == rd(q));
}
static Test t1("chipevents", events), t2("addsound", added);
