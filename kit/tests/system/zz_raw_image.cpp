// sys_raw_spu_image_load and system call 153. The name puts it behind the other tests: the first SPU that is made looks for the programs once, and theirs have to be there then
#include "test.h"
void spu_images();                                                     // spu.cpp
static void raw_image(Ppu& c) {      // two parts, one copied and one filled, and it begins where the image says: a program of one instruction that stops with 0x2A
    spu_images(); raw_spus = std::max(raw_spus, 1u); u32 n = mem(16), image = mem(16), parts = mem(48), code = mem(128); const u32 id = [&] { CHECK(!S(160, n, 0)); return rd(n); }(); st32(g + code, 0); for (u32 i = 1; i < 32; i++) st32(g + code + 4 * i, 0x1111 * i);
    auto part = [&](u32 k, u32 kind, u32 at, u32 size, u32 from) { u32 s = parts + 24 * k; st32(g + s, kind); st32(g + s + 4, at); st32(g + s + 8, size); st32(g + s + 12, 0); st32(g + s + 16, from); }; part(0, 1, 0x400, 128, code); part(1, 2, 0x480, 64, 0x55667788); st32(g + image, 0); st32(g + image + 4, 0x400); st32(g + image + 8, parts); st32(g + image + 12, 2);
    const u32 ls = 0xE0000000 + id * 0x100000; CHECK(!L(sys_raw_spu_image_load, id, image)); CHECK(!memcmp(g + ls + 0x400, g + code, 128)); CHECK(rd(ls + 0x480) == 0x55667788 && rd(ls + 0x4BC) == 0x55667788 && !rd(ls + 0x4C0));
    st32(g + image + 4, 0x40000); CHECK(L(sys_raw_spu_image_load, id, image) != 0); st32(g + image + 4, 0x400); part(1, 2, 0x3FFF0, 64, 0); CHECK(L(sys_raw_spu_image_load, id, image) != 0); CHECK(L(sys_raw_spu_image_load, id + 1, image) != 0); CHECK(!S(153, id, 2, ~0ull) && S(153, id, 3, 0) && S(153, id + 1, 2, 0)); CHECK(!S(161, id));
}
static Test t2("rawimage", raw_image);
