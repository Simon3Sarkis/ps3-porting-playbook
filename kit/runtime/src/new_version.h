// "Check for updates" (rule 3.12): is there a newer version of the port on its public page? One question to GitHub, nothing about the player or the PC in it. Asked when the player presses the row, and once at the start while "Notify me of updates" is on.
// Bringing it is the setup's work (app.cpp, --new-version): download, checksum, unpack, and then the new setup does what it does with every version. Which page: game.txt, [game] page = OWNER/NAME. Without it nothing here does anything.
#pragma once
#include <cstdint>
#include <string>
namespace tmx::newer {
struct Release { bool there = false, newer = false; std::string version, notes, page, url, file, sha256, trouble; uint64_t bytes = 0; };      // there: the page answered with a release that has a file for this system. trouble: a word: "net" (no way there), "none" (no public release yet), "busy" (too many questions from this address: later), "odd" (not to be understood, or no file or no checksum for this system)
enum class State { NOTHING, ASKING, ASKED };
bool has_page(); std::string page();                                  // "https://github.com/OWNER/NAME/releases"
bool brought_by_launcher();                                           // started by RecompLauncher: that brings the updates
void ask(); State state(); Release found();                           // on a thread of its own; a second question while one is on its way is none
Release look();                                                       // the same, and waits for it
Release read(const std::string& json, const std::string& repo, const std::string& ending, const std::string& mine);      // ending: of the file for this system, "-Windows-x64.zip"
int compare(const std::string& a, const std::string& b);              // "1.0.10" is more than "1.0.9"; what is no number counts as 0
extern bool wanted;                                                   // the player has said yes in the game: what comes after its end is --new-version (app.cpp, game_ends)
}
