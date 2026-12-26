// When does the renderer look at vertices again (gpu::memory_doubt)? Whenever the reader of the queue comes to commands that it did not see before. The game writes vertices and then releases the commands that draw them: by moving PUT or by opening a gate (a jump to itself).
#include "test.h"
#include "gpu.h"
static std::atomic<u32> told; static u32 label; static u64 counted[64]; static u64 told_two(Ppu& c, u8*) { u32 x = (u32)c.r[3]; counted[x & 63] = gpu::statistics.doubts; if (!(x & 1 << 20)) st32(g + label, (x & 63) + 1); told++; return 0; }      // called for each command EB00, on a thread of its own: the reader goes on. So it waits at a label until the count is written down, with SLOW until the test says go_on
static void doubts(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); u32 control = (u32)L(cellGcmGetControlRegister), io = user_memory.take(0x100000, 0x100000); const u32 AT = 0x0B000000;
    CHECK(!L(cellGcmMapEaIoAddress, io, AT, 0x100000)); L(cellGcmSetUserHandler, native_descriptor(told_two)); told = 0; { u64 t = micros(); while (rd(control + 4) != rd(control) && micros() - t < 2000000) Sleep(1); }
    CHECK(!L(cellGcmIoOffsetToAddress, rd(control), h)); st32(g + rd(h), 0x20000000 | AT); u32 at = io, n = 0; auto word = [&](u32 v) { st32(g + at, v); at += 4; }; auto offset = [&](u32 ea) { return ea - io + AT; }; label = (u32)L(cellGcmGetLabelAddress, 200); u32 held = 0; auto tell = [&](u32 slow = 0) { word(1 << 18 | 0xEB00); word(n | slow); word(3 << 18 | 0x60); word(0x66616661); word(200 * 16); word(n + 1); if (slow) held = n + 1; return n++; }; auto go_on = [&] { _ReadWriteBarrier(); st32(g + label, held); _ReadWriteBarrier(); };
    auto flush = [&] { _ReadWriteBarrier(); st32(g + control, offset(at)); _ReadWriteBarrier(); }; auto put = [&](u32 ea, u32 v) { _ReadWriteBarrier(); st32(g + ea, v); _ReadWriteBarrier(); }; auto until = [&](u32 k) { u64 t = micros(); while (told < k && micros() - t < 3000000) Sleep(1); CHECK(told == k); }; const u32 SLOW = 1 << 20;
    auto same = [&](u32 a, u32 b) { CHECK(counted[b] == counted[a]); }; auto later = [&](u32 a, u32 b) { CHECK(counted[b] > counted[a]); };
    u32 list = io + 0x80000, was = at; at = list; u32 l = tell(); word(3 << 18 | 0x100); word(0); word(0); word(0); word(0x00020000); at = was;       // a list of commands, called below: its command writes counted[l] each time
    // released all at once: one look is enough, whatever way the commands take. Looking costs time
    u32 a = tell(); word(0x20000000 | offset(at) + 12); word(0x20000000 | offset(at)); word(0); word(0); word(offset(at) + 8 | 1); word(0x20000000 | offset(at)); word(offset(list) | 2); u32 b = tell(); word(offset(list) | 2); u32 d = tell(); flush(); until(n - 1 + 2); same(a, b); same(a, d); same(a, l);
    // PUT moves while the reader works: it never stands still. After the lists, so that a wrong count of steps shows up
    told = 0; u32 m = n; a = tell(); word(offset(list) | 2); word(0); b = tell(SLOW); flush(); Sleep(20); d = tell(); u32 e = tell(); flush(); Sleep(20); go_on(); until(n - m + 1); same(a, b); later(b, d); same(d, e);
    // a gate that opens before the reader is there, with a jump or with nothing
    for (u32 open : { 1, 0 }) { told = 0; m = n; a = tell(SLOW); b = tell(); u32 gate = at; word(0x20000000 | offset(at)); d = tell(); e = tell(); flush(); Sleep(20); CHECK(told == 1); put(gate, open ? 0x20000000 | offset(gate + 4) : 0); go_on(); until(n - m); same(a, b); later(b, d); same(d, e); }
    // a gate where the reader waits
    told = 0; m = n; a = tell(); u32 gate = at; word(0x20000000 | offset(at)); b = tell(); flush(); Sleep(30); CHECK(told == 1); put(gate, 0); until(n - m); later(a, b);
    // a gate inside a list
    told = 0; m = n; a = tell(SLOW); u32 inner = io + 0x90000; word(offset(inner) | 2); d = tell(); was = at; at = inner; gate = at; word(0x20000000 | offset(at)); b = tell(); word(0x00020000); at = was; flush(); Sleep(20); put(gate, 0); go_on(); until(n - m); later(a, b); same(b, d);
    L(cellGcmSetUserHandler, 0);
}
static int wanted = _putenv("TMX_SHELF=1"); static Test t1("doubt", doubts);                       // before the reader starts
