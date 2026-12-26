// The game's folder on the hard disk through a function of the game (cellGameDataCheckCreate, ...Create2)
#include "test.h"
static struct Seen { u32 calls, fresh, free, attribute, level; std::string dir, usr, title, second, id, version; } seen; static int answer; static bool gives; static u32 room;
static u64 of_the_game(Ppu& c, u8* m) {                               // what a game does here: looks at the state, changes the parameters where they lie and hands them back
    u32 r = A(0), get = A(1), set = A(2), p = get + 0x860; seen = { seen.calls + 1, rd(get + 4), rd(get), rd(p + 0xA94), rd(p + 0xA98), string_at(get + 8), string_at(get + 0x427), string_at(p), string_at(p + 128 + 128 * 9), string_at(p + 0xA80), string_at(p + 0xA8C) };
    CHECK(!rd(r) && !rd(r + 12) && !rd(set)); st32(m + r, (u32)answer); st32(m + r + 4, room);
    if (gives) { strcpy(text(m, p), "A made-up game"); strcpy(text(m, p + 128 + 128 * 9), "In language 9"); strcpy(text(m, p + 0xA80), "ABCD12345"); strcpy(text(m, p + 0xA8C), "01.00"); st32(m + p + 0xA98, 7); st32(m + set, p); } return 0;
}
static void game_data_check(Ppu& c) {
    Paths was = paths; paths.user = place("gd"); (void)system(("rmdir /s /q " + place("gd", true) + " 2>nul").c_str()); static u32 f = native_descriptor(of_the_game); u32 dir = str("ABCD12345"); seen = {}; answer = 1; gives = false; auto there = [&](const char* n) { return GetFileAttributesA((paths.user + "/dev_hdd0/game/ABCD12345" + n).c_str()) != INVALID_FILE_ATTRIBUTES; };
    CHECK(L(cellGameDataCheckCreate2, 0, dir, 0, f, 5) == 0); CHECK(seen.calls == 1 && seen.fresh == 1 && seen.free > 0 && seen.dir == "/dev_hdd0/game/ABCD12345" && seen.usr == "/dev_hdd0/game/ABCD12345/USRDIR" && seen.id.empty() && seen.title.empty()); CHECK(!there(""));      // only asked
    answer = 0; CHECK(L(cellGameDataCheckCreate, 0, dir, 0, f, 5) == 0xFFFFFFFF8002B604ull); CHECK(!there("/PARAM.SFO")); answer = -1; room = 100; gives = true; CHECK(L(cellGameDataCheckCreate, 0, dir, 0, f, 5) == 0xFFFFFFFF8002B601ull); CHECK(!there("/PARAM.SFO"));
    answer = 0; CHECK(!L(cellGameDataCheckCreate, 0, dir, 0, f, 5)); CHECK(seen.fresh == 1 && there("/PARAM.SFO") && there("/USRDIR")); u32 st = mem(64); CHECK(!L(cellFsStat, str("/dev_hdd0/game/ABCD12345/USRDIR"), st));
    answer = 1; gives = false; CHECK(L(cellGameDataCheckCreate2, 0, dir, 0, f, 5) == 0); CHECK(!seen.fresh && seen.title == "A made-up game" && seen.second == "In language 9" && seen.id == "ABCD12345" && seen.version == "01.00" && seen.level == 7 && !seen.attribute);      // what was written comes back
    answer = 0; CHECK(!L(cellGameDataCheckCreate2, 0, dir, 0, f, 5)); u32 before = seen.calls; CHECK(L(cellGameDataCheckCreate2, 0, str("../x"), 0, f, 5) == 0xFFFFFFFF8002B604ull); CHECK(L(cellGameDataCheckCreate2, 0, str(""), 0, f, 5) == 0xFFFFFFFF8002B604ull); CHECK(L(cellGameDataCheckCreate2, 0, dir, 0, 0, 5) == 0xFFFFFFFF8002B604ull); CHECK(seen.calls == before);
    CHECK(!L(cellGameDataCheck, 3, dir, 0)); u32 a = mem(128), b = mem(128); CHECK(!L(cellGameContentPermit, a, b)); CHECK(!strcmp(text(g, b), "/dev_hdd0/game/ABCD12345/USRDIR")); paths = was;      // the newer functions see the same folder
}
static Test t1("gamedatacheck", game_data_check);
