// cellCamera and libgem on a PC: they can be set up, and nobody is there
#include "test.h"
static void nobody(Ppu& c) {
    u8* m = g; const u32 at = library_memory.take(0x100, 16); CHECK(L(cellCameraGetType, 0, at) == 0xFFFFFFFF80140803ull); CHECK(!L(cellCameraInit)); CHECK(L(cellCameraGetType, 0, at) == 0xFFFFFFFF80140807ull); CHECK(L(cellCameraOpenEx, 0, at) == 0xFFFFFFFF80140807ull); CHECK(!L(cellCameraIsOpen, 0));
    CHECK(L(cellCameraReadEx, 0, at) == 0xFFFFFFFF80140806ull); CHECK(!L(cellCameraSetNotifyEventQueue2, 1, 0, 0, 0)); CHECK(!L(cellCameraEnd)); CHECK(L(cellCameraEnd) == 0xFFFFFFFF80140803ull);
    CHECK(L(cellGemGetInfo, at) == 0xFFFFFFFF80121801ull); st32(m + at, 2); st32(m + at + 4, 1); const u64 size = L(cellGemGetMemorySize, 1); CHECK(size > 0 && size < 0x200000); CHECK(!L(cellGemInit, at)); CHECK(L(cellGemInit, at) == 0xFFFFFFFF80121802ull);
    memset(m + at, 0xEE, 0x30); CHECK(!L(cellGemGetInfo, at)); CHECK((u32)ld32(m + at) == 1 && !ld32(m + at + 4) && !ld32(m + at + 0x24) && (u32)ld32(m + at + 0x28) == 0xEEEEEEEE);
    CHECK(L(cellGemUpdateStart, 0, 0) == 0xFFFFFFFF80121803ull); CHECK(L(cellGemGetState, 0, 0, 0, at) == 1); CHECK(!L(cellGemEnd)); CHECK(L(cellGemGetState, 0, 0, 0, at) == 0xFFFFFFFF80121801ull);
    CHECK(!L(cellGcmSetInvalidateTile, 0)); CHECK(L(cellGcmSetInvalidateTile, 15) == 0xFFFFFFFF80210003ull);
}
static Test t1("nocamera", nobody);
