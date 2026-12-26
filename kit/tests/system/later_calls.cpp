// Small calls that games of 2008 and later make: the clock, the cache, the user, devices that nobody has plugged in, an image for a raw SPU
#include "test.h"
static void later_calls(Ppu& c) {
    u32 a = mem(128), b = mem(128); auto fill = [&] { memset(g + a, 0xEE, 128); memset(g + b, 0xEE, 128); };
    fill(); CHECK(!L(cellGameGetBootGameInfo, a, b, a + 8)); CHECK(rd(a) == 1 && !g[b] && !rd(a + 8) && g[b + 31] == 0 && g[b + 32] == 0xEE); CHECK(L(cellGameGetBootGameInfo, 0, b, 0) == 0xFFFFFFFF8002CB07ull);
    fill(); CHECK(!L(cellUserInfoGetStat, 0, a)); CHECK(rd(a) == 1 && !strcmp(text(g, a + 4), "Player")); CHECK(!L(cellUserInfoGetStat, 1, 0)); CHECK(L(cellUserInfoGetStat, 2, a) == 0xFFFFFFFF8002C304ull);
    // the clock: two hours further, and as DOS writes it
    fill(); CHECK(!L(cellRtcGetCurrentClock, a, 0)); CHECK(!L(cellRtcGetCurrentClock, b, 120)); CHECK(!L(cellRtcGetTick, a, a + 32)); CHECK(!L(cellRtcGetTick, b, b + 32)); s64 away = (s64)ld64(g + b + 32) - (s64)ld64(g + a + 32) - 7200000000ll; CHECK(away >= 0 && away < 2000000); CHECK(g[a + 16] == 0xEE);
    CHECK(!L(cellRtcGetCurrentTick, a + 40)); away = (s64)ld64(g + a + 40) - (s64)ld64(g + a + 32); CHECK(away >= 0 && away < 2000000);
    const u32 t[6] = { 2008, 11, 4, 23, 59, 58 }; for (u32 i = 0; i < 6; i++) st16(g + a + 2 * i, t[i]); CHECK(!L(cellRtcGetDosTime, a, b)); CHECK(rd(b) == (28u << 25 | 11 << 21 | 4 << 16 | 23 << 11 | 59 << 5 | 29)); st16(g + a, 1979); CHECK(L(cellRtcGetDosTime, a, b) != 0);
    // devices
    CHECK(L(cellMouseInit, 0) == 0xFFFFFFFF80121202ull); CHECK(!L(cellMouseInit, 2)); CHECK(L(cellMouseInit, 2) != 0); CHECK(!L(cellMouseEnd)); CHECK(L(cellMouseEnd) != 0); CHECK(!L(cellUsbdInit)); CHECK(L(cellUsbdInit) != 0); CHECK(!L(cellUsbdEnd)); CHECK(L(cellUsbdEnd) != 0);
    CHECK(L(cellKbSetReadMode, 0, 1) != 0); CHECK(!L(cellKbInit, 1)); CHECK(!L(cellKbSetReadMode, 0, 1)); CHECK(L(cellKbSetReadMode, 0, 2) != 0); CHECK(!L(cellKbEnd));
    // the cache: cleared only after it was asked for, files and folders go, the folder stays
    static bool first = true; if (first) CHECK(L(cellSysCacheClear) == 0xFFFFFFFF8002BC05ull); first = false; u32 box = mem(1100); CHECK(L(cellSysCacheMount, box) == 1); std::string dir = paths.user + "/dev_hdd1/cache"; CreateDirectoryA((dir + "/in").c_str(), nullptr); for (const char* n : { "/one", "/in/two" }) if (FILE* f = fopen((dir + n).c_str(), "wb")) fclose(f);
    CHECK(GetFileAttributesA((dir + "/in/two").c_str()) != INVALID_FILE_ATTRIBUTES); CHECK(!L(cellSysCacheClear)); CHECK(GetFileAttributesA((dir + "/one").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesA((dir + "/in").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesA(dir.c_str()) != INVALID_FILE_ATTRIBUTES);
}
static Test t1("latercalls", later_calls);
static void raw_image(Ppu& c) {      // two parts, one copied and one filled, and it begins where the image says: a program of one instruction that stops with 0x2A
    raw_spus = std::max(raw_spus, 1u); u32 n = mem(16), image = mem(16), parts = mem(48), code = mem(128); const u32 id = [&] { CHECK(!S(160, n, 0)); return rd(n); }(); st32(g + code, 0); for (u32 i = 1; i < 32; i++) st32(g + code + 4 * i, 0x1111 * i);
    auto part = [&](u32 k, u32 kind, u32 at, u32 size, u32 from) { u32 s = parts + 24 * k; st32(g + s, kind); st32(g + s + 4, at); st32(g + s + 8, size); st32(g + s + 12, 0); st32(g + s + 16, from); }; part(0, 1, 0x400, 128, code); part(1, 2, 0x480, 64, 0x55667788); st32(g + image, 0); st32(g + image + 4, 0x400); st32(g + image + 8, parts); st32(g + image + 12, 2);
    const u32 ls = 0xE0000000 + id * 0x100000; CHECK(!L(sys_raw_spu_image_load, id, image)); CHECK(!memcmp(g + ls + 0x400, g + code, 128)); CHECK(rd(ls + 0x480) == 0x55667788 && rd(ls + 0x4BC) == 0x55667788 && !rd(ls + 0x4C0));
    st32(g + image + 4, 0x40000); CHECK(L(sys_raw_spu_image_load, id, image) != 0); st32(g + image + 4, 0x400); part(1, 2, 0x3FFF0, 64, 0); CHECK(L(sys_raw_spu_image_load, id, image) != 0); CHECK(L(sys_raw_spu_image_load, id + 1, image) != 0); CHECK(!S(153, id, 2, ~0ull) && S(153, id, 3, 0) && S(153, id + 1, 2, 0)); CHECK(!S(161, id));
}
static Test t2("rawimage", raw_image);
