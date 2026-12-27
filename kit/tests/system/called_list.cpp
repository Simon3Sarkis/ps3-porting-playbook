// A full round of the default queue while the reader is inside a called list: its place is then outside of the queue, but it comes back into the segment behind the call. The writer must not begin to write there before. The same with the reader in the segment itself.
#include "test.h"
static std::atomic<u32> told, wrong; static u64 told_one(Ppu& c, u8*) { if ((u32)c.r[3] != ++told) wrong++; return 0; }      // called for each command EB00, by a thread of its own, so a moment later: the numbers must come in order
static void a_round(Ppu& c, u32 io, bool called) {
    const u32 AT = 0x0B000000, h = mem(4);
    const u32 control = (u32)L(cellGcmGetControlRegister), x = control - 0x1040 + 0x100, more = rd(x + 12); L(cellGcmSetUserHandler, native_descriptor(told_one)); told = wrong = 0; u32 number = 0;      // x: the library's own context, also when another test has started the library before
    auto word = [&](u32 v) { const u32 at = rd(x + 8); st32(g + at, v); st32(g + x + 8, at + 4); }; auto tell = [&] { word(1 << 18 | 0xEB00); word(++number); }; auto place_of = [&](u32 at) { CHECK(!L(cellGcmAddressToOffset, at, h)); return rd(h); };
    if (called) { st32(g + io, 0x20000000 | AT); st32(g + io + 4, 0x00020000); }                    // the list: a closed gate, then the return
    { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); } CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); const u32 stands = rd(h), begin = rd(x + 8); if (stands != begin) st32(g + stands, 0x20000000 | place_of(begin));
    tell(); const u32 gate = called ? io : rd(x + 8), held = called ? AT : place_of(gate); word(called ? AT | 2 : 0x20000000 | held); const u32 behind = rd(x + 8); tell(); const u32 first = rd(behind), second = rd(behind + 4), segment = rd(x); _ReadWriteBarrier(); st32(g + control, place_of(rd(x + 8)));
    { u64 t = micros(); while (rd(control + 4) != held && micros() - t < 2000000) Sleep(1); } CHECK(rd(control + 4) == held); { u64 t = micros(); while (!told && micros() - t < 2000000) Sleep(1); } CHECK(told == 1);
    std::atomic<u32> rounds{ 0 }; std::atomic<bool> around{ false }; Thread* w = thread_create("writer", 0, 0, 1000, 0x4000, true, [&](Thread& t) {
        do { while (rd(x + 8) + 12 <= rd(x + 4)) tell(); guest_call(t.cpu, more, { x, 1 }); rounds++; } while (rd(x) != segment && rounds < 100); around = true; tell(); });      // fills segment after segment until it stands in the first one again
    if (!w) stop("no thread"); const u32 id = w->id; thread_start(w); Sleep(300);
    CHECK(!around); CHECK(rd(behind) == first && rd(behind + 4) == second);                         // it waits, and what the reader comes back to still stands there
    _ReadWriteBarrier(); st32(g + gate, 0); CHECK(!S(44, id, 0)); CHECK(around); st32(g + control, place_of(rd(x + 8)));      // the gate opens
    u64 t = micros(); while (told < number && micros() - t < 3000000) Sleep(1); CHECK(told == number && !wrong); printf("  %u of %u commands in order, %u wrong, %u segments\n", told.load(), number, wrong.load(), rounds.load()); L(cellGcmSetUserHandler, 0);
}
static void called_list(Ppu& c) {
    u32 p = mem(16), ring = user_memory.take(0x100000, 0x100000), io = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); CHECK(!L(cellGcmMapEaIoAddress, io, 0x0B000000, 0x100000));
    a_round(c, io, true); a_round(c, io, false);
}
static Test t1("calledlist", called_list);
