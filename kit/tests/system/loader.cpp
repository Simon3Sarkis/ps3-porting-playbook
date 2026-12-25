// The loader (loader.cpp) with made-up programs: one with the block of process parameters, one whose header for it is empty
#include "test.h"
static std::string made(bool block) {                                 // two segments, storage for threads, the parameters
    std::vector<u8> d(0x400); auto head = [&](u32 k, u32 kind, u64 from, u64 va, u64 fs, u64 ms) { u8* p = &d[64 + 56 * k]; st32(p, kind); st64(p + 8, from); st64(p + 16, va); st64(p + 32, fs); st64(p + 40, ms); };
    memcpy(&d[0], "\x7F" "ELF", 4); st64(&d[32], 64); st16(&d[56], 5); head(0, 1, 0x200, 0x0E000000, 0x100, 0x100); head(1, 1, 0x300, 0x0E100000, 0x10, 0x20000); head(2, 1, 0, 0, 0, 0); head(3, 7, 0x300, 0x0E100000, 8, 0x1F0); head(4, 0x60000001, block ? 0x280 : 0, block ? 0x0E000080 : 0, block ? 0x20 : 0, block ? 0x20 : 0);
    for (u32 i = 0; i < 0x110; i++) d[0x200 + i] = (u8)(i * 7 + 1); st32(&d[0x280], 0x20); st32(&d[0x28C], 0x00150002); std::string n = place(block ? "with.elf" : "without.elf"); FILE* f = fopen(n.c_str(), "wb"); if (!f) stop("cannot write %s", n.c_str()); fwrite(d.data(), 1, d.size(), f); fclose(f); return n;
}
static void loader(Ppu& c) {
    for (bool block : { true, false }) {
        Layout l{ 1, 2, 3, 4 }; load_program(made(block).c_str(), &l); CHECK(l.tls_image == 0x0E100000 && l.tls_file == 8 && l.tls_memory == 0x1F0); CHECK(l.sdk == (block ? 0x00150002 : ~0u)); CHECK(g[0x0E000005] == 36 && g[0x0E100002] == (u8)(0x102 * 7 + 1)); CHECK(!g[0x0E100010] && !g[0x0E11FFFF]);
        u32 was = sdk_version, p = mem(16); sdk_version = l.sdk; CHECK(!S(25, 1, p)); CHECK(rd(p) == l.sdk); sdk_version = was;       // what the program and Sony's library hear
    }
    load_program(made(false).c_str(), nullptr); CHECK(g[0x0E000005] == 36);                                                          // a library
}
static Test t1("loader", loader);
