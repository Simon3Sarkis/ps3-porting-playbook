// cellDiscGameGetBootDiscInfo with a made-up disc
#include "test.h"
static void put_sfo(const std::string& at, const char* id, u32 level) {      // { PARENTAL_LEVEL, TITLE_ID }
    std::string keys("PARENTAL_LEVEL\0TITLE_ID", 24), data((const char*)&level, 4); keys.resize(28); data += id; data.resize(20); u32 h[5] = { 0x46535000, 0x101, 52, 80, 2 }, e[8] = { 0x04040000, 4, 4, 0, 0x0204000F, (u32)strlen(id) + 1, 16, 4 };
    FILE* f = fopen(at.c_str(), "wb"); if (!f) stop("cannot write %s", at.c_str()); fwrite(h, 4, 5, f); fwrite(e, 4, 8, f); fwrite(keys.data(), 1, keys.size(), f); fwrite(data.data(), 1, data.size(), f); fclose(f);
}
static void boot_disc(Ppu& c) {
    Paths was = paths; paths.disc = place("madedisc"); CreateDirectoryA(paths.disc.c_str(), nullptr); CreateDirectoryA((paths.disc + "/PS3_GAME").c_str(), nullptr); put_sfo(paths.disc + "/PS3_GAME/PARAM.SFO", "ABCD12345", 9);
    u32 a = mem(48); memset(g + a, 0xEE, 48); CHECK(!L(cellDiscGameGetBootDiscInfo, a)); CHECK(!memcmp(g + a, "ABCD12345\0\0\0", 12)); CHECK(rd(a + 12) == 9); for (u32 i = 16; i < 32; i++) CHECK(!g[a + i]); for (u32 i = 32; i < 48; i++) CHECK(g[a + i] == 0xEE);
    put_sfo(paths.disc + "/PS3_GAME/PARAM.SFO", "ABCD1234567890", 0); CHECK(!L(cellDiscGameGetBootDiscInfo, a)); CHECK(!memcmp(g + a, "ABCD12345\0\0\0", 12) && !rd(a + 12)); CHECK(L(cellDiscGameGetBootDiscInfo, 0) == 0xFFFFFFFF8002BD03ull); paths = was;
}
static Test t1("bootdisc", boot_disc);
