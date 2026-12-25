// The game's own waiting loops (cut out of generated/ppu by wait.py) against a second thread that changes the word they look at. The compiler must neither
// drop such a loop nor read the word only once. Compiled with the flags of the game.
#include <tmx/ppu.h>
#include <windows.h>
#include <cstdio>
using namespace tmx; static u8* mem; static u32 watch, value, busy, calls_made; static volatile bool back;
namespace tmx { void import_call(Ppu&, u8*, u32) {} void system_call(Ppu&, u8*) {} void bad_instruction(Ppu&, u32, u32) {} void trap(Ppu&, u8*, u32) {} void bad_call(Ppu&, u8*, u32, u32) {} }
#include "wait_cases.inc"
int main() {
    mem = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(mem + 0x10000, 0x40000, MEM_COMMIT, PAGE_READWRITE); int bad = 0;
    for (auto& k : kCases) {
        for (int round = 0; round < 20; round++) {
            memset(mem + 0x10000, 0, 0x40000); static Ppu c; memset(&c, 0, sizeof c); c.r[1] = 0x48000; k.prepare(c, mem); static const Case* now; now = &k; back = false;
            HANDLE h = CreateThread(nullptr, 0, [](void*) -> DWORD { now->f(c, mem); back = true; return 0; }, nullptr, 0, nullptr); Sleep(3);
            if (back) { printf("%s: did not wait\n", k.name); bad++; CloseHandle(h); break; }
            k.release(mem); if (WaitForSingleObject(h, 2000)) { printf("%s: does not see the change\n", k.name); bad++; break; } CloseHandle(h);
        }
        printf("%s checked\n", k.name);
    }
    return bad ? 1 : 0;
}
