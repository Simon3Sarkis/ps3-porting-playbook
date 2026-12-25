// What Twisted Metal (2012) knows about its trophies. Found in the game's own program: trophies are given by f_1ACF88(list, number); the list (f_1ACEF8, +24) also holds what is counted for them.
#include "trophies.h"
#include "places.h"
#include "rt.h"
#include "input.h"
#include <algorithm>
namespace tmx::input { uint32_t game_vehicle(uint32_t port); }           // input_game.cpp
namespace tmx::rt::trophies::game {
const char* const kStateTitle = "Twisted Metal trophies: number, time, name\n";
bool needs_servers(uint32_t n) {                                      // the places in the program where each one is given ask for a ranked game or for a game over the network; 38 and 39 need the game NUKE, which the split screen does not offer
    switch (n) { case 2: case 3: case 9: case 10: case 27: case 29: case 31: case 33: case 36: case 37: case 38: case 39: return true; default: return false; }
}
// The list of trophies (+24: what is counted for them), the number of the player who plays the story, and the story's players, 448 bytes each. The distances in them are the same in all six versions (read in each program: 1AD8B4 and 5891C and their partners)
#define kList (AT(0x12AC9C0) + 24)
#define kPlayer AT(0x1220AB4)
#define kCounts (AT(0x11F7238) + 444)
static u32 look(u32 at, u32 bytes) { u8 v[4]{}; SIZE_T n = 0; if (!g || !ReadProcessMemory(GetCurrentProcess(), g + at, v + 4 - bytes, bytes, &n)) return 0; return (u32)ld32(v); }      // the page is drawn while the game runs or ends: a look at memory that is not there yet is a zero
// Several players at this PC: two have the upper and the lower half, 1024 of 1280 wide, and the first one's radar stands to the right of it; three and four have a quarter each, the first one the upper left (passes.cpp reads the same number).
// Outside a match the number is old, so several have to have a car
Part first_view() {
    const u32 p = look(AT(0x00F5A620), 4); if (p < 0x10000 || p >= 0x10000000) return {}; const u32 views = look(p + 4, 4); if (views != 2 && views != 4) return {}; int cars = 0; for (uint32_t i = 0; i < input::PORTS; i++) cars += input::game_vehicle(i) != 0; if (cars < 2) return {};
    return views == 2 ? Part{ 0.8f, 0, 0.8f } : Part{ 0.5f, 0, 0.5f };
}
bool progress(uint32_t n, int& have, int& of) {
    if (n == 13) { have = (int)std::min(look(kList + 78, 1), 25u); of = 25; return true; }      // how often the garage was used
    if (n == 28) { have = (int)std::min(look(kCounts + look(kPlayer, 4) % 4 * 448, 4), 100u); of = 100; return true; }      // gunners and drivers on fire, for the player who plays the story
    return false;
}
}
