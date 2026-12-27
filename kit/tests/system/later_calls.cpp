// Small calls that later games make: the clock, the cache, the user, devices that nobody has plugged in, an image for a raw SPU
#include "test.h"
#include "game.h"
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
static void web_calls(Ppu& c) {      // everything can be prepared, and a request finds no connection
    const u64 bad_client = 0xFFFFFFFF80710010ull, bad_trans = 0xFFFFFFFF80710011ull; u32 a = mem(64), pool = mem(256), t = str("GET"), uri = str("https://me:word@some.where:8080/a/b?c=1"); CHECK(L(cellHttpCreateClient, a) == 0xFFFFFFFF80710002ull); CHECK(!L(cellHttpInit, pool, 256));
    CHECK(!L(cellHttpCreateClient, a)); u32 client = rd(a); CHECK(!L(cellHttpClientSetConnTimeout, client, 5000)); CHECK(L(cellHttpClientSetConnTimeout, client + 7, 5000) == bad_client); CHECK(L(cellHttpCreateTransaction, a, client + 7, t, a) == bad_client); CHECK(!L(cellHttpCreateTransaction, a, client, t, a + 16)); u32 trans = rd(a); CHECK(trans != client);
    CHECK(L(cellHttpClientSetKeepAlive, trans, 1) == bad_client); st32(g + a + 4, 5); CHECK(L(cellHttpSendRequest, trans, 0, 0, a + 4) == 0xFFFFFFFF80710012ull && !rd(a + 4)); CHECK(L(cellHttpResponseGetStatusCode, trans, a) == 0xFFFFFFFF80710013ull); CHECK(L(cellHttpSendRequest, client, 0, 0, 0) == bad_trans); CHECK(L(cellHttpClientPollConnections, client, a, 1000) == 0xFFFFFFFF80710012ull); CHECK(!L(cellHttpDestroyClient, client)); CHECK(L(cellHttpDestroyTransaction, trans) == bad_trans);
    memset(g + a, 0xEE, 64); CHECK(!L(cellHttpUtilParseUri, 0, uri, 0, 0, a + 32)); const u32 need = rd(a + 32); CHECK(need == 6 + 11 + 3 + 5 + 9); CHECK(L(cellHttpUtilParseUri, a, uri, pool, need - 1, 0) == 0xFFFFFFFF80710006ull); CHECK(!L(cellHttpUtilParseUri, a, uri, pool, need, 0)); const char* want[5] = { "https", "some.where", "me", "word", "/a/b?c=1" }; for (u32 i = 0; i < 5; i++) CHECK(!strcmp(text(g, rd(a + 4 * i)), want[i])); CHECK(rd(a + 20) == 8080 && rd(a + 28) == 0xEEEEEEEE);
    CHECK(L(cellHttpUtilParseUri, a, str("nothing"), pool, 256, 0) == 0xFFFFFFFF80710007ull); CHECK(!L(cellHttpEnd));
}
static Test t3("webcalls", web_calls);
static void png_calls(Ppu& c) {      // a picture of 2 x 2, colours with alpha, stored without packing: red, green half through, blue, white
    static const u8 file[] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 2, 0, 0, 0, 2, 8, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 29, 'I', 'D', 'A', 'T', 0x78, 1, 1, 18, 0, 0xED, 0xFF, 0, 255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 0, 255, 255, 255, 255, 255, 255, 68, 210, 9, 120, 0, 0, 0, 0, 0, 0, 0, 0, 'I', 'E', 'N', 'D', 0, 0, 0, 0 };
    u32 d = mem(16), p = mem(16), in = mem(64), out = mem(64), pic = mem(64), to = mem(64), bytes = mem(128); memcpy(g + bytes, file, sizeof file); CHECK(!L(cellPngDecExtCreate, d, in, out, 0, 0)); memset(g + in, 0, 64); st32(g + in, 1); st32(g + in + 20, bytes); st32(g + in + 24, sizeof file); CHECK(!L(cellPngDecOpen, rd(d), p, in, out));
    CHECK(L(cellPngDecSetParameter, rd(d), rd(p), in, out) == 0xFFFFFFFF80611204ull); CHECK(!L(cellPngDecReadHeader, rd(d), rd(p), pic)); CHECK(rd(pic) == 2 && rd(pic + 4) == 2 && rd(pic + 8) == 4 && rd(pic + 12) == 10 && rd(pic + 16) == 8 && !rd(pic + 20)); CHECK(L(cellPngDecReadHeader, rd(d), rd(p) + 16, pic) == 0xFFFFFFFF80611203ull);
    auto read = [&](u32 colours, u32 down, u32 fixed) { memset(g + in, 0, 64); st32(g + in + 4, down); st32(g + in + 8, colours); st32(g + in + 12, 8); st32(g + in + 16, 1); st32(g + in + 20, fixed); st32(g + in + 24, 0x33); CHECK(!L(cellPngDecSetParameter, rd(d), rd(p), in, out)); memset(g + to, 0xEE, 64); memset(g + pic, 0xEE, 32); st64(g + in, 12); CHECK(!L(cellPngDecDecodeData, rd(d), rd(p), to, in, pic)); CHECK(!rd(pic + 12) && rd(pic + 16) == 0xEEEEEEEE); };
    read(20, 0, 0); CHECK(ld64(g + out) == 8 && rd(out + 8) == 2 && rd(out + 16) == 4 && rd(out + 28) == 20); CHECK(rd(to) == 0xFFFF0000 && rd(to + 4) == 0x8000FF00 && rd(to + 8) == 0xEEEEEEEE && rd(to + 12) == 0xFF0000FF && rd(to + 16) == 0xFFFFFFFF); read(10, 1, 1); CHECK(rd(to + 12) == 0xFF000033 && rd(to + 16) == 0x00FF0033 && rd(to) == 0x0000FF33); read(2, 0, 0); CHECK(g[to] == 255 && g[to + 4] == 255 && g[to + 6] == 0xEE);
    CHECK(!L(cellPngDecClose, rd(d), rd(p)) && L(cellPngDecClose, rd(d), rd(p)) != 0 && !L(cellPngDecDestroy, rd(d)) && L(cellPngDecDestroy, rd(d)) != 0);
}
static Test t4("pngcalls", png_calls);
static void clan_calls(Ppu& c) {      // requests can be made, and nobody is signed in
    const u64 offline = 0xFFFFFFFF8002AA0Cull; u32 a = mem(16); auto was = game.network_started; game.network_started = nullptr; const bool on = !L(sceNpInit, 0x20000, mem(0x20000)); game.network_started = was; CHECK(L(sceNpClansCreateRequest, a, 0) == 0xFFFFFFFF80022702ull); CHECK(!L(sceNpClansInit, a, a, a, 0x1000, 0)); CHECK(L(sceNpClansInit, a, a, a, 0x1000, 0) != 0); CHECK(!L(sceNpClansCreateRequest, a, 0)); const u32 one = rd(a); CHECK(!L(sceNpClansCreateRequest, a, 0)); CHECK(rd(a) != one);
    CHECK(L(sceNpClansGetClanList, one, 0, 0, 0) == offline); CHECK(!L(sceNpClansDestroyRequest, one)); CHECK(L(sceNpClansGetClanList, one, 0, 0, 0) != offline); CHECK(L(sceNpClansDestroyRequest, one) != 0); CHECK(!L(sceNpClansTerm)); CHECK(L(sceNpClansTerm) != 0); CHECK(L(sceNpManagerGetAvatarUrl, a) == offline); if (on) CHECK(!L(sceNpTerm));
}
static Test t5("clancalls", clan_calls);
static u32 list_found, list_user; static u64 on_list(Ppu& c, u8* m) { list_found = (u32)ld32(m + A(1)); list_user = (u32)ld32(m + A(0) + 16); st32(m + A(0), 1); return 0; }
static void quiet_list(Ppu& c) {      // the game only wants to know which saved games there are: no function for the state, no window, and the game's own value comes from the stack
    static u32 back = native_descriptor(on_list); u32 list = mem(16), b = mem(64), entries = mem(48 * 4); memset(g + list, 0, 16); st32(g + list + 8, str("NOBODY-HAS-THIS-")); memset(g + b, 0, 64); st32(g + b, 4); st32(g + b + 32, 48 * 4); st32(g + b + 36, entries); const u32 at = (u32)c.r[1]; list_found = 9;
    c.r[1] = at - 0x100; st64(g + at - 0x100 + 0x70, 0x11); st64(g + at - 0x100 + 0x78, 0x2233); CHECK(!L(cellSaveDataUserListAutoLoad, 0, 1, 0, list, b, back, 0, 0)); CHECK(!list_found && list_user == 0x2233); CHECK(!L(cellSaveDataListAutoLoad, 0, 0, list, b, back, 0, 0, 0)); CHECK(list_user == 0x11); c.r[1] = at;
}
static Test t6("quietlist", quiet_list);
static void not_there(Ppu& c) {      // what this console does not have: a microphone, an encoder for the voice, a menu that takes pictures, the number of the disc
    const u64 no_mic = 0xFFFFFFFF80140103ull, not_open = 0xFFFFFFFF80140107ull, failed = 0xFFFFFFFF80614001ull, argument = 0xFFFFFFFF80614003ull; const u32 a = mem(64); memset(g + a, 0xEE, 64); auto untouched = [&](u32 from) { for (u32 i = from; i < 64; i++) if (g[a + i] != 0xEE) return false; return true; };
    const bool mine = !L(cellMicInit); CHECK(L(cellMicReadDsp, 0, a, 64) == not_open); CHECK(L(cellMicSetSignalAttr, 0, 1, a) == not_open); if (mine) { CHECK(!L(cellMicEnd)); CHECK(L(cellMicReadDsp, 0, a, 64) == no_mic); CHECK(L(cellMicSetSignalAttr, 0, 1, a) == no_mic); }
    CHECK(L(cellCelpEncQueryAttr, a, a + 16) == failed); CHECK(L(cellCelpEncQueryAttr, 0, a) == argument); CHECK(L(cellCelpEncOpen, a, a + 16, a + 32) == failed); for (const char* n : { "cellCelpEncStart", "cellCelpEncEncodeFrame", "cellCelpEncWaitForOutput", "cellCelpEncGetAu", "cellCelpEncEnd", "cellCelpEncClose" }) CHECK(run(c, find_library(n), { a, a + 16, a + 32 }) == argument); CHECK(untouched(0));
    CHECK(!L(cellScreenShotEnable)); CHECK(!L(cellScreenShotSetParameter, a)); CHECK(L(cellScreenShotSetParameter, 0) == 0xFFFFFFFF8002D102ull); CHECK(untouched(0)); CHECK(!L(sys_get_bd_media_id, a)); CHECK(!ld64(g + a) && !ld64(g + a + 8) && untouched(16)); CHECK(!L(sys_get_bd_media_id, 0));
}
static Test t7("notthere", not_there);
