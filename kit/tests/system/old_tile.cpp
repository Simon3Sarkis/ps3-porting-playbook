// cellGcmSetTile
#include "test.h"
static void tile(Ppu& c) {
    CHECK(!L(cellGcmSetTile, 1, 0, 0x4000000, 0x1C2000 & ~0xFFFF, 5120, 0, 7, 0)); CHECK(!L(cellGcmSetTile, 14, 1, 0, 0x10000, 256, 0, 0, 3)); CHECK(L(cellGcmSetTile, 15, 0, 0, 0x10000, 256, 0, 0, 0) == 0xFFFFFFFF80210003ull); CHECK(L(cellGcmSetTile, 1, 2, 0, 0x10000, 256, 0, 0, 0) == 0xFFFFFFFF80210002ull); CHECK(L(cellGcmSetTile, 1, 0, 0x100, 0x10000, 256, 0, 0, 0) == 0xFFFFFFFF80210004ull);
}
static Test t1("oldtile", tile);
