// The table of offsets that a game reads itself (cellGcmGetOffsetTable), and a mapping taken back by its offset (cellGcmUnmapIoAddress)
// places of its own (0x05000000, 0x06000000): what this test takes back is gone for all others too, and the chip may still read there
#include "test.h"
static void offset_table(Ppu& c) {
    u32 p = mem(16), o = mem(16); CHECK(!L(cellGcmMapEaIoAddress, 0x30000000, 0x05000000, 0x300000)); CHECK(!L(cellGcmGetOffsetTable, p)); const u32 to_io = rd(p), to_ea = rd(p + 4); CHECK(to_io && to_ea); auto io = [&](u32 ea) { return (u32)ld16(g + to_io + (ea >> 20) * 2); }; auto ea = [&](u32 x) { return (u32)ld16(g + to_ea + (x >> 20) * 2); };
    CHECK(io(0x30000000) == 0x50 && io(0x30200000) == 0x52 && io(0x30300000) == 0xFFFF); CHECK(ea(0x05000000) == 0x300 && ea(0x05200000) == 0x302 && ea(0x05300000) == 0xFFFF);      // what was there before the question
    CHECK(!L(cellGcmMapEaIoAddress, 0x34000000, 0x06000000, 0x200000)); CHECK(io(0x34100000) == 0x61 && ea(0x06100000) == 0x341); CHECK(!L(cellGcmGetOffsetTable, o)); CHECK(rd(o) == to_io && rd(o + 4) == to_ea);
    CHECK(L(cellGcmUnmapIoAddress, 0x05100000) != 0); CHECK(io(0x30100000) == 0x51); CHECK(L(cellGcmUnmapIoAddress, 0x05000010) != 0); CHECK(!L(cellGcmUnmapIoAddress, 0x05000000)); for (u32 i = 0; i < 3; i++) CHECK(io(0x30000000 + (i << 20)) == 0xFFFF && ea(0x05000000 + (i << 20)) == 0xFFFF); CHECK(io(0x34000000) == 0x60); CHECK(L(cellGcmAddressToOffset, 0x30000000, o) != 0); CHECK(L(cellGcmUnmapIoAddress, 0x05000000) != 0);
    CHECK(!L(cellGcmUnmapEaIoAddress, 0x34100000)); CHECK(io(0x34100000) == 0xFFFF && ea(0x06100000) == 0xFFFF && io(0x34000000) == 0x60); CHECK(!L(cellGcmUnmapIoAddress, 0x06000000)); CHECK(io(0x34000000) == 0xFFFF);
    CHECK(!L(cellGcmMapEaIoAddress, 0x36000000, 0x05000000, 0x100000)); CHECK(!L(cellGcmUnmapIoAddress, 0x05000000)); CHECK(ea(0x05000000) == 0xFFFF);
}
static Test t1("offsettable", offset_table);
