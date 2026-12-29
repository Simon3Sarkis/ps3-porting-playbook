// What the player may bring besides ([extra] in game.txt): another version of one of the game's programs, decrypted, and packages of the console's shop with their licence files. All of it is the player's, nothing of it
// is ever in a release or downloaded. Without it the game is installed as always
#pragma once
#include "prepare.h"
namespace tmx::ui {
struct Extra {
    struct Pack { size_t which; fs::path at, licence; uint64_t bytes; };      // which: of the packages in game.txt
    fs::path program; std::vector<Pack> packs; bool any = false; std::string message, help;      // any: something of it lies there. message: what was found, or what is missing
    bool ok() const { return !program.empty() && !packs.empty(); }
    uint64_t bytes() const { uint64_t n = 0; for (auto& p : packs) n += p.bytes; return n; }
};
Extra look_extra(const fs::path& where, const std::function<bool()>& stop = {}, int deep = 5);      // a folder and what lies below it, not too deep; a file means its folder. It is asked again and again while the page is open, so the last answer is kept for some seconds
extern std::function<bool()> extra_added;                             // set by the program: an earlier setup has added it already
std::string content_of(const fs::path& package, uint64_t* should = nullptr);      // the name in the shop, from the open head of a package; empty: this is none. should: how long it is when it is whole
fs::path near_extra(const fs::path& home);                            // when an installed version is brought up to date nothing is searched: is something of it beside the download, or in the folder above? Empty: no
std::string check_extra(const Extra&, setup::StepContext&);           // reads the packages against their own checksums, before anything long begins
std::string add_extra(const Tools&, const Extra&, const fs::path& rpcs3, setup::StepContext&);      // the program into game/extra (decrypt puts it into the place of the disc's), the packages unpacked by the player's RPCS3 into the console's drive below user, the licence files too
}
