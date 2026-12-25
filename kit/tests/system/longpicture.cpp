// One long picture must not end the game: it asks 25000 times whether the flip is done, with usleep(40) between, and then stops itself. The first tenth of a second is quick, later questions take a millisecond each.
#include "test.h"
static void long_picture(Ppu& c) {
    auto ask = [&](u32 n) { u64 t = micros(); for (u32 i = 0; i < n; i++) CHECK(L(cellGcmGetFlipStatus) == 1); return micros() - t; };
    for (int round = 0; round < 2; round++) {
        L(cellGcmResetFlipStatus); u64 quick = ask(50); Sleep(150); u64 slow = ask(100); CHECK(quick < 20000); CHECK(slow >= 100000 && slow < 1000000); if (round) printf("  50 questions at first %llu us, 100 later ones %llu us\n", quick, slow);
        L(cellGcmSetFlipStatus); u64 t = micros(); for (int i = 0; i < 50; i++) CHECK(!L(cellGcmGetFlipStatus)); CHECK(micros() - t < 20000);
    }
}
static Test t1("longpicture", long_picture);
