// Setting 122 of the system: the area of the console, from the title id
#include "test.h"
#include "game_file.h"
static void setting(Ppu& c) {
    u32 v = mem(16); auto& id = const_cast<std::string&>(game_file().title_id); const std::string was = id;
    struct { const char* id; u32 area; } k[] = { { "BCES00000", 2 }, { "BLES12345", 2 }, { "BCUS00000", 1 }, { "BCJS00000", 0 }, { "BCAS00000", 3 }, { "BCKS00000", 4 } };
    for (auto& x : k) { id = x.id; st32(g + v, 77); CHECK(!L(cellSysutilGetSystemParamInt, 0x122, v)); CHECK(rd(v) == x.area); } id = was;
    CHECK(!L(cellSysutilGetSystemParamInt, 0x112, v)); CHECK(rd(v) == 1);                                                            // the others stay as they were
}
static Test t1("oldsetting", setting);
