// Saved games and trophies of this game from the player's RPCS3. Only looked at and copied: nothing there is changed, moved or opened for writing.
// Every game keeps its saves in its own way: a game that can take them over has a bring_saves.cpp of its own in its launcher/src. The kit's one finds none, and then nothing is asked.
// What was chosen is put beside our own saves as NAME~coming, whole and compared with its source. The game takes it at its next start, before it reads a save (runtime/src/saves.cpp, saves_take_over), and keeps the own one that was there as NAME~kept.
#pragma once
#include "sources.h"
namespace tmx::ui {
struct OldSave {
    fs::path at, trophies;                                            // the folder of the save; TROPUSR.DAT of the same user, empty = there is none with a trophy in it
    std::string user, name, title; uint64_t bytes = 0; int64_t written = 0;      // user: "00000001"; name: of the folder, "TITLE_ID-..."; written: when it was saved last, seconds since 1970
    bool ours = false;                                                // from another folder of this port, not from RPCS3: then settings and all come along
    int story = -1, won = 0;                                          // percent of the story, -1 = not known; trophies won
};
std::vector<OldSave> old_saves(const std::vector<fs::path>& drives);     // all users of these consoles' hard drives (dev_hdd0), the newest first. What is not a save of this game, or is damaged, is not in it
std::vector<fs::path> old_drives(const fs::path& decrypt, const std::vector<fs::path>& beside = {});      // where to look: decrypt: what the setup remembers (rpcs3.exe or its folder); beside: for find_rpcs3, when that says nothing
std::vector<OldSave> old_saves_of(const fs::path& user);              // the same with what user/setup.ini remembers
bool own_save(const fs::path& user, OldSave& out);                    // the save the game has here
std::string bring(const OldSave&, const fs::path& user);              // the save, and the trophies that belong to it. Empty: it lies ready; else why not, in words for the player, and nothing has changed
bool brought(const fs::path& user); void take_back(const fs::path& user);      // something lies ready; throw that away again
bool save_is_whole(const std::string& sfo, const std::string& data);     // the two files of a save belong to this game and are complete
std::map<int, uint64_t> won_trophies(const std::string& tropusr);        // number -> when, in millionths of a second since the year 1, as our own list has it; 1: won, but the time is not known. Empty: none, or the file is not whole
std::string day_of(int64_t written);                                  // "2025-11-04 17:21", the PC's own time
}
