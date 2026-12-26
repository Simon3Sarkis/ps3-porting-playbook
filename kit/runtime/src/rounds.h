// A game of several programs: which process of it this is (handover.cpp). Without anything else, so that the setup can ask too
#pragma once
#include <cstdlib>
namespace tmx::rt {
constexpr int HANDED_OVER = 0x4E455854;                               // the exit code of a child that wants another program to go on
constexpr int START_AGAIN = 77;                                       // the exit code with which a game asks to be started once more (after a freeze, when the player wants it)
inline bool goes_on() { const char *f = getenv("TMX_HANDOVER"), *n = getenv("TMX_ROUND"); return f && *f && n && atoi(n) > 1; }      // a later process: another program of the game came before it, and the player is in the middle of the game
}
