// Everything in one folder: what the setup knows about RPCS3 as it is downloaded (.7z), about Sony's file with the system software (PS3UPDAT.PUP), where it looks by itself,
// and where an earlier version of the port is installed. Only looks; what is made of these files is made in fetch.cpp (make_rpcs3).
#pragma once
#include "sources.h"
namespace tmx::ui {
Found check_system(const fs::path& pup);                              // PS3UPDAT.PUP. version: "4.93". Its head is open: the length it should have and the version stand in it
bool looks_like_rpcs3(const std::wstring& file_name);                 // rpcs3-v0.0.44-...7z: an archive that is worth a look
Found check_rpcs3(const fs::path&);                                   // what may stand in the line "RPCS3": rpcs3.exe with or without system software (bare), its archive (packed, bare), or decrypted files
// RPCS3 and the system software together. READY: as it is. MAKE: the port sets up a copy of its own from the two files. NO_SYSTEM: RPCS3 is there, but no system software. NONE: no RPCS3
struct Key { enum How { NONE, NO_SYSTEM, MAKE, READY } how = NONE; Found rpcs3, system; }; Key key_of(const fs::path& rpcs3, const fs::path& pup);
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
struct Installed { fs::path at; std::string version; }; Installed installed_before(const std::vector<fs::path>& places, const std::vector<fs::path>& shortcuts);
std::vector<fs::path> with_folders(const fs::path&);                 // a folder and those in it
std::vector<fs::path> near_by(const fs::path& home);                 // where an installation without a shortcut may lie: the folder that the download lies in, what is beside it, and what is beside that folder
}
