// What the player does not have, downloaded after their click: the update, RPCS3, the PS3 system software. Always from the makers' own servers, always checked by size and SHA-256 before anything is done with it.
#pragma once
#include "sources.h"
#include "../shared/ui/native_setup.h"
namespace tmx::ui {
struct Parcel { const char *what, *url, *file; uint64_t bytes; const char* sha256; };      // file: its name in our folder
extern const Parcel kRpcs3Parcel, kSystemParcel; const std::vector<Parcel>& update_parcels();      // the last: the packages of the game's update. Empty as long as no game says in game.txt where its maker keeps them: then the player brings them
uint64_t update_bytes(); std::vector<Package> update_packages(const std::filesystem::path& folder);      // the update's, as they lie in the folder once they are there
std::string fetch(const Parcel&, const std::filesystem::path& folder, rex::ui::setup::StepContext&, double from = 0, double share = 1);      // "" = there and right. What was begun stays as FILE.part and is gone on with
extern unsigned fetch_patience;                                       // ms without an answer, then it counts as broken off
std::string sha256_of(const std::filesystem::path&, const std::function<bool(uint64_t)>& step = {});
std::string cannot_unpack();                                          // why RPCS3's archive (.7z) cannot be opened with what this Windows has; empty = it can
std::string make_rpcs3(const std::filesystem::path& rpcs3, const std::filesystem::path& system, const std::filesystem::path& work, const std::filesystem::path& to, rex::ui::setup::StepContext&);      // a complete RPCS3 of our own in `to`: out of its archive, or a copy of the player's rpcs3.exe and what it loads, and it installs the system software (PS3UPDAT.PUP) there, unseen. The two files are only read. work: a folder of ours for the time being. system empty: RPCS3 alone, when the files of the system software are unlocked already
}
