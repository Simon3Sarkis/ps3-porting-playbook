// Everything in one folder: what the setup knows about RPCS3 as it is downloaded (.7z), about Sony's file with the system software (PS3UPDAT.PUP), where it looks by itself,
// and where an earlier version of the port is installed. Only looks; what is made of these files is made in fetch.cpp (make_rpcs3).
#pragma once
#include "sources.h"
namespace tmx::ui {
Found check_system(const fs::path& pup);                              // PS3UPDAT.PUP. version: "4.93". Its head is open: the length it should have and the version stand in it
bool looks_like_rpcs3(const std::wstring& file_name);                 // rpcs3-v0.0.44-...7z: an archive that is worth a look
Found check_rpcs3(const fs::path&);                                   // what may stand in the line "RPCS3": rpcs3.exe with or without system software (bare), its archive (packed, bare), or decrypted files
// What unlocks the game, out of the lines "RPCS3" and "system software", and out of what lies unlocked already in the disc and the update. NOT_NEEDED: nothing has to be unlocked. READY: as it is. MAKE: the port sets up a copy of its own from the two files. If the files of the system software are unlocked already (another of our games has them), RPCS3 alone is made, without PS3UPDAT.PUP. NO_SYSTEM: RPCS3 is there, but no system software. NONE: no RPCS3
// with: what decrypt() takes (for MAKE: what there is before RPCS3 is made). programs: RPCS3 has something to unlock in the disc or the update, or to unpack. unpack: packages of the player's wait for it as well
struct Key { enum How { NONE, NO_SYSTEM, MAKE, READY, NOT_NEEDED } how = NONE; Found rpcs3, system; Decrypted with; bool programs = false; }; Key key_of(const fs::path& rpcs3, const fs::path& pup, const Found& disc, const Found& update, bool unpack = false);
bool opened_files(const fs::path&);                                   // in the line "system software": a folder with unlocked files of it (or one of them), not PS3UPDAT.PUP
// Where the player's things may lie when nobody has said it: the folder of the program, and the one above it. If the program lies alone in a folder (Windows unpacks a zip that way), the one above that.
// Empty: nothing above is looked at (the program was started out of a zip file, from the folder for temporary files)
fs::path folder_above(const fs::path& home);
bool in_temp(const fs::path&);
extern std::string (*cannot_unpack_here)();                           // set by the program (fetch.cpp): why this Windows cannot open RPCS3's archive
extern const char* const kBrought;                                   // in it and below: the list of the files that the setup has downloaded. Others there are the player's
void drop_downloads(const fs::path& downloaded);                      // takes those away, and the folders if they are empty then
extern const char* const kDownloaded;                                 // the folder for what "Get what is missing" brings
extern const char* const kUpdateFolder;                               // in it: the one for the packages of the update
// An earlier version: where the setup puts the game by itself, or where a shortcut of ours leads. Empty: none
struct Installed { fs::path at; std::string version; }; Installed installed_before(const std::vector<fs::path>& places, const std::vector<fs::path>& shortcuts, bool only_there = false);      // only_there: in these places and nowhere else, also when one of them says that it has moved
// Another game of ours that is installed on this PC: its name, and where it keeps the unlocked files of the system software and an RPCS3. Tests: TMX_OUR_GAMES=FOLDER, only those in it
struct OurGame { std::string name; fs::path at, data, rpcs3; std::vector<fs::path> system; }; std::vector<OurGame> our_games(const fs::path& home); std::string from_our(const fs::path&, const fs::path& home);      // from_our: the name of the game that this file or folder belongs to, "" = none
std::vector<fs::path> with_folders(const fs::path&);                 // a folder and those in it
std::vector<fs::path> near_by(const fs::path& home);                 // where an installation without a shortcut may lie: the folder that the download lies in, what is beside it, and what is beside that folder
}
