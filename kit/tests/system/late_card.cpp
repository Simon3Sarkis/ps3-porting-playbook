// A graphics card that opens late: the start of the graphics library comes back when commands are read, not before. That start happens once in a process, and other tests need it too: this one has a process of its own
#include "test.h"
#include <process.h>
static void late_card(Ppu& c) {
    if (!getenv("TMX_CARD_LATE")) { char self[MAX_PATH]; GetModuleFileNameA(nullptr, self, MAX_PATH); _putenv("TMX_CARD_LATE=400"); const std::string quoted = std::string("\"") + self + "\""; CHECK(_spawnl(_P_WAIT, self, quoted.c_str(), "latecard", nullptr) == 0); _putenv("TMX_CARD_LATE="); return; }
    u32 p = mem(16), ring = user_memory.take(0x100000, 0x100000); const u64 from = micros(); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring)); CHECK(micros() - from >= 390000);
    // a value for a label is written and carried out at once; the place of the command is used again right after
    const u32 context = rd(p), at = rd(context + 8), control = (u32)L(cellGcmGetControlRegister), label = (u32)L(cellGcmGetLabelAddress, 0x50); st32(g + at, 0x00041D6C); st32(g + at + 4, 0x500); st32(g + at + 8, 0x00041D70); st32(g + at + 12, 0x01020304); st32(g + control, 0x1010);
    const u64 t = micros(); while (rd(control + 4) != 0x1010 && micros() - t < 2000000) Sleep(1); CHECK(rd(control + 4) == 0x1010); CHECK(rd(label) == 0x01040302);
}
static Test t1("latecard", late_card);
