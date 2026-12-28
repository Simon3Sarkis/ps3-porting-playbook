// A gate in the graphics commands (a jump to itself) that an SPU opens by writing over its line: whoever sees the gate gone must find the rest of the line written, as on the console, where the line counts as there at once. By each way in which an SPU writes to main memory.
#include <tmx/spu.h>
#include "test.h"
#include <thread>
#undef A
 
void run_group(Ppu& c, u32 n, std::function<void(Spu&, u8*, u32)> f, std::function<void()> meanwhile = {});      // spu.cpp
static void send(Spu& c, u32 op, u32 lsa, u32 ea, u32 size) { c.at = 0x1000; u32 k = 16; for (u32 x : { lsa, 0u, ea, size, 0u, op }) spu_write_channel(c, c.ls, k++, x); if (op == 0xD0 || op == 0xB4 || op == 0xB0) spu_read_channel(c, c.ls, 27); else { spu_write_channel(c, c.ls, 22, 1); spu_write_channel(c, c.ls, 23, 2); spu_read_channel(c, c.ls, 24); } }
static void turn(u32& k) { if (++k & 511) _mm_pause(); else SwitchToThread(); }      // waits, and lets others run on a PC with few processors
struct Room { u32 from, bytes; std::vector<u32> gates; const char* what; bool closed = true; };      // behind the beginning of a line: where the room begins and its size, and where its gates stand
// One way of writing. How often something of a line was still old when its first gate was gone. Not closed: the jumps lead elsewhere, and a line comes in its order: who waits for its last word finds its first one
static u32 open_them(Ppu& c, u32 io, u32 way, const Room& r) {
    const u32 AT = 0x0CC00000, begin = io + r.from, end = begin + r.bytes, last = (r.from + r.bytes - 1) / 128, N = last ? 50000 : way == 0xB0 ? 400000 : 200000; std::atomic<u32> asked{ 0 }, done{ 0 }; u32 early = 0;
    std::atomic<bool> over{ false }; std::thread pull([&] { for (u32 l = 0, k = 0; !over; l = l == last ? 0 : l + 1) { _InterlockedOr((volatile LONG*)(g + io + l * 128 + 120), 0); if (!(++k & 1023)) SwitchToThread(); } });      // changes nothing, but takes the second half of the line away again and again: the SPU's store there takes long, and a gate that opens too early shows more often. Still only a few times in 100,000 rounds, so there are many
    run_group(c, 1, [&](Spu& c, u8* ls, u32) {
        u32 k = 0; const u32 lsa = 0x4000 + r.from; st32(ls + 0x3000, r.bytes); st32(ls + 0x3004, begin);
        for (u32 n = 1; n <= N; n++) { while (asked < n) turn(k); for (u32 i = 0; i < r.bytes; i += 4) st32(ls + lsa + i, n); if (way == 0xB4) send(c, 0xD0, 0x2000, io, 128); send(c, way, lsa, way == 0x24 ? 0x3000 : begin, way == 0x24 ? 8 : r.bytes); done = n; }
    }, [&] {
        u32 k = 0; for (u32 n = 1; n <= N; n++) {
            for (u32 at = begin; at < end; at += 4) st32(g + at, 0xDEAD0000); for (u32 x : r.gates) st32(g + io + x, 0x20000000 | (AT + x + (r.closed ? 0 : 4))); asked = n;
            for (u32 l = 0, seen = ~0u; l < r.gates.size(); l++) {
                const u32 gate = io + r.gates[l], line = gate & ~127u, a = std::max(begin, line), b = std::min(end, line + 128); if (line == seen) continue; seen = line;
                if (r.closed) { while (rd(gate) != n && done < n) turn(k); _ReadWriteBarrier(); bool old = false; for (u32 i = b; i > a;) old |= rd(i -= 4) != n; early += old; } else { while (rd(b - 4) != n && done < n) turn(k); _ReadWriteBarrier(); early += rd(gate) != n; }
            }
            while (done < n) turn(k); if (n == N) for (u32 at = begin; at < end; at += 4) CHECK(rd(at) == N);
        }
    });
    over = true; pull.join(); return early;
}
static void open_gates(Ppu& c) {
    u32 p = mem(16), ring = user_memory.take(0x100000, 0x100000), io = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); CHECK(!L(cellGcmMapEaIoAddress, io, 0x0CC00000, 0x100000));
    CHECK(shut_gate(io) == 0x2CC00000); CHECK(shut_gate(io + 0xFFFFC) == 0x2CCFFFFC); { const u32 h = mem(4); if (!L(cellGcmAddressToOffset, ring + 0x80000, h)) CHECK(shut_gate(ring + 0x80000) == (0x20000000 | rd(h))); } CHECK(!shut_gate(mem(128)));      // memory that the chip does not see has no gates
    const Room line{ 0, 128, { 0 }, "a line" }, inside{ 0, 128, { 0x14 }, "a gate inside" }, two{ 0, 128, { 0, 0x54 }, "two gates" }, eight{ 0, 1024, { 0, 0x80, 0x100, 0x180, 0x200, 0x280, 0x300, 0x380 }, "eight lines" }, part{ 0x20, 0x1B0, { 0x20, 0x80, 0x100, 0x180 }, "from the middle of a line to the middle of another" }, none{ 0, 128, { 0 }, "no gate", false };
    for (u32 way : { 0x20u, 0x24u, 0xB0u, 0xB4u }) for (const Room* r : { &line, &inside, &two, &eight, &part, &none }) { if (r->bytes != 128 && way >= 0xB0) continue; const u32 early = open_them(c, io, way, *r); printf("  way %02X, %s: %u early\n", way, r->what, early); CHECK(!early); }
}
static Test t1("opengates", open_gates);
