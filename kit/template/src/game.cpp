// Everything that the game adds to the kit: which function of ours is asked where. Each entry is explained in the kit's runtime/src/game.h and docs/INTERFACE.md; one that is not filled is left out.
#include "game.h"
#include "rt.h"
namespace tmx::rt {
[[maybe_unused]] static const bool on = [] {
    // game.in_match = [](u32 port) { return false; };
    return true;
}();
}
