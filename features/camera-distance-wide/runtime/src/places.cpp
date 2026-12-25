// See places.h. The version is told by the translated program, before anything of the game is touched
#include "rt.h"
#include "places.h"
#include <tmx/spu.h>
#include <cstring>
namespace tmx::rt {
std::string program_file; const GameVersion& game_version() { return kVersions[version + 1]; }
static constexpr bool in_order() { for (uint32_t i = 1; i < kPlaceCount; i++) if (kPlaces[i - 1].name >= kPlaces[i].name) return false; return true; } static_assert(in_order());
bool places_for(uint32_t entry) {
    int v = -2; for (int i = 0; i < (int)(sizeof kVersions / sizeof *kVersions); i++) if (kVersions[i].entry == entry) v = i - 1; if (v < -1) return false;
    version = v; first_version = !strcmp(game_version().name, "1.00"); for (uint32_t i = 0; i < kPlaceCount; i++) place_now.at[i] = v < 0 ? kPlaces[i].name : kPlaces[i].at[v]; return true;
}
uint32_t spu_place(const SpuProgram& p) { return p.guest >= 0xD61100 && p.guest < 0xEE9380 ? p.guest - game_version().spu_back : p.guest; }      // the others belong to Sony's libraries
}
