// cellCelpEnc: packs the player's voice for others to hear. There is no microphone and nobody at the other end, so no encoder can be had, and a game goes on without this codec.
// It has to be an error: after an OK a game also wants CELP (kind 0xB) from cellAdec, which does not know it
#include "rt.h"
namespace tmx::rt {
static const u64 CELP_FAILED = 0xFFFFFFFF80614001ull, CELP_ARGUMENT = 0xFFFFFFFF80614003ull;
LIB(cellCelpEncQueryAttr) { static std::atomic<bool> said; if (!said.exchange(true)) log("cellCelpEnc: no voice encoder, the game goes on without"); return A(0) ? CELP_FAILED : CELP_ARGUMENT; }
LIB(cellCelpEncOpen) { return CELP_FAILED; }
LIB(cellCelpEncStart) { return CELP_ARGUMENT; }                       // no handle was ever given out
LIB(cellCelpEncEncodeFrame) { return CELP_ARGUMENT; }
LIB(cellCelpEncWaitForOutput) { return CELP_ARGUMENT; }
LIB(cellCelpEncGetAu) { return CELP_ARGUMENT; }
LIB(cellCelpEncEnd) { return CELP_ARGUMENT; }
LIB(cellCelpEncClose) { return CELP_ARGUMENT; }
}
