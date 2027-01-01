// The player's own copy of the game: what is chosen, whether it is right, and in plain words what is wrong with it. Reads only, never writes into it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "game_file.h"
namespace tmx::ui {
namespace fs = std::filesystem;
constexpr bool kFetches = true;                                       // the setup offers to download what is missing (fetch.h)
bool without_update();                                                // the game has no update (game.txt), and nothing is said about one. A game that has one needs it
struct Package { fs::path at; std::string title, label, version, needs, sum; uint64_t bytes = 0, should = 0; };      // what the open header of an update package says (.pkg). version: the one it brings, "01.04"; needs: the one that has to be there first, empty = none; sum: its own SHA-1, over everything but the last 32 bytes; should: how long it is when it is whole
struct Found { bool ok = false, warning = false, bare = false, packed = false; std::string message; fs::path at; bool image = false; uint64_t bytes = 0; std::vector<Package> packages; std::string id, help, version; std::set<std::string> open; bool partial = false, spare = false, changed = false; };      // open: which of GameFile::plain() lie unlocked in it, as the port needs them (their `file`): nobody has to decrypt those. partial: a folder with some unlocked files, not all. spare: this line needs nothing. changed: an unlocked program that is not the one of the game. at: the folder that holds PS3_GAME (disc), PARAM.SFO (update), or the file. packages: the update is not installed yet, these are its steps in their order. id: whose it is, as far as that can be read. help: what the player can do, where message only says what is wrong. bare, packed: RPCS3 without system software, and still in its archive (one_folder.h)
// A file of GameFile::plain() as it lies somewhere. YES: unlocked, and `bytes` is now the very file that the port was made from; OTHER: a library of a system software that nobody has tested; LOCKED: it has to be decrypted; CHANGED: unlocked, but another program (patched, or of another version); GONE: cannot be read
enum class Ready { YES, OTHER, LOCKED, CHANGED, GONE }; Ready ready_file(const GameFile::Plain&, std::string& bytes); Ready ready_at(const GameFile::Plain&, const fs::path&);      // the second one remembers what it has read, by size and time
std::string lies_at(const GameFile::Plain&, const fs::path& root);      // where the program lies there: some copies have a file of somebody else in its place, and the game's own beside it (or_from in game.txt)
std::string changed_words(const GameFile::Plain&);                    // what is said then
Found check_disc(const fs::path&, bool programs = true);      // programs false: does not read the program itself, for every start of the game.                              // a folder with PS3_GAME (or PS3_GAME itself, or its USRDIR), or a decrypted disc image
Found check_update(const fs::path&);                                  // the installed update: the folder with the game's title id, or one above it, or RPCS3's folder; or a folder with its packages
bool read_package(const fs::path&, Package&);                         // false: this is no PlayStation 3 package. Reads only the header and the end
struct Steps { std::vector<Package> use; std::vector<std::string> missing; std::string cut; }; Steps steps_of(const std::vector<Package>&);      // of these packages the ones that lead from the disc's version to the last one; which versions are missing; what is wrong with one that is not whole
std::vector<Package> packages_in(const fs::path&, int depth = 3, std::vector<fs::path>* broken = nullptr);     // all packages in a folder and a little below it, of any game
std::string short_version(const std::string&);                        // "01.23" -> "1.23"
struct Decrypted { fs::path rpcs3, firmware; std::map<std::string, fs::path> opened; std::string system; };      // opened: files that are unlocked already and lie neither in the disc nor in the update, by the `file` of GameFile::plain(). rpcs3: it decrypts the others. system: the version of its system software, "4.93"; empty = not known
Found check_decryption(const fs::path&, Decrypted* out = nullptr);    // rpcs3.exe (or its folder), or a folder with files that are decrypted already; with some of them: not ok, partial, and out has those
Found check_system_files(const fs::path&, Decrypted* out = nullptr);  // a folder (or one file in it) with what the game needs of the system software, unlocked already
bool system_file_name(const std::wstring& name);                      // a file of this name may be such a one
std::string tested_systems(const char* between = " and ");            // "4.92 and 4.93"
bool tested_system(const std::string& version);                       // the port was made and tested with it
enum class Library { AS_TESTED, SAME, OTHER, NONE };                  // SAME: only the number of the version in it is another one; bytes is then as it was tested. OTHER: a library, but of another make: it may work. NONE: this is no decrypted library
Library library_kind(std::string& bytes, const std::string& sha);
std::vector<fs::path> usual_places();                                // folders that people put RPCS3 into: the drives, desktop, documents and so on
fs::path rpcs3_of_player(const std::vector<fs::path>& places, const fs::path& not_below);      // rpcs3.exe of the one the player uses for this game: the one with the newest saved game of it; none has one: the first. not_below: our own copy does not count
fs::path find_rpcs3(const std::vector<fs::path>& beside);               // next to what was chosen, and where people put it
const char* rpcs3_help(bool there);                                  // why RPCS3 is needed and what to do; there: only its system software is not right
fs::path rpcs3_game(const fs::path& rpcs3_exe);                       // where RPCS3 has noted that the game lies (config/games.yml); empty = it does not know it
fs::path rpcs3_drive(const fs::path& rpcs3_exe, const char* device);  // "/dev_hdd0/" or "/dev_flash/": where the player told RPCS3 to keep it
std::map<std::string, std::string> read_sfo(const std::string& bytes);
std::string sha1_of(const fs::path&, const std::function<bool(uint64_t)>& step = {}, uint64_t without = 0);        // small letters; empty = cannot be read, or stopped. without: so many bytes at the end are left out
struct Entry { std::wstring name; unsigned long attributes = 0, tag = 0; uint64_t bytes = 0; bool folder() const, link() const, away() const; };      // link: a junction or a symbolic link; away: only in the cloud (OneDrive), reading it would fetch it
unsigned long list_folder(const fs::path&, std::vector<Entry>&);      // one folder, also behind very long names; 0, or the error of Windows
std::wstring far_name(const fs::path&);                               // the form in which Windows takes names of any length
bool too_long(const fs::path& folder, size_t longest_below);          // the names in it would be longer than Windows allows this program
std::string utf8(const fs::path&);
bool has_old_folders(const fs::path& data);                           // one of the folders that game.txt calls `renamed` is there under its old name
std::vector<std::string> take_over_folders(const fs::path& data);     // gives them their names of today, so that nothing that an older version of the port has made is made again. What was done or could not be done, for the log. Overwrites nothing
extern const char* disc_names_from; const std::vector<GameFile::Sized>& disc_names();                     // [disc] names of game.txt: every file of the disc. Empty if the game has no such list. disc_names_from: a test puts its own list there, before the first look
std::vector<std::pair<size_t, std::string>> true_names(const std::vector<GameFile::Sized>& have, std::vector<std::string>* absent);      // which of them has another name than on the disc, and what its true one is. absent: what is not there under any name
std::vector<std::pair<std::string, std::string>> mend_names(const fs::path& disc);      // OUR copy of the disc, never the player's own: gives files their true names. Before, after
struct Image {                                                        // a disc image (ISO 9660, files in several pieces as PS3 discs have them)
    struct Piece { uint64_t at, bytes; }; struct File { std::string path; uint64_t bytes; std::vector<Piece> pieces; }; std::vector<File> files; std::string error;
    ~Image(); bool open(const fs::path&, bool only_head = false); const File* find(const std::string& path) const; bool read(const File&, uint64_t at, void* to, size_t bytes); std::vector<std::string> absent;      // absent: files of the disc that are not in it, by the list of game.txt
    std::map<uint64_t, std::string> first_names;                      // where a file lies on the disc -> its name in the other list, when that is not the one that was taken: a version before 29 December 2026 unpacked it under that name
    uint64_t end = 0;                                                 // where the last file ends: a shorter image is not complete. only_head: just what lies directly in the disc and in PS3_GAME, for a quick look at whose it is
private:
    void* handle = nullptr; bool head = false, wide = false, more = false; std::string last; int again = 1; bool lists(const fs::path&, bool only_head); bool raw(uint64_t at, void* to, size_t bytes); bool folder(uint32_t sector, uint32_t bytes, const std::string& path, int depth);
};
// What the texts say about the game: all of it comes from game.txt
const std::string& title_id(); std::string update_number(), system_number();      // "1.23", "4.56"
std::string in_words(size_t n); std::string listed(const std::vector<std::string>&);      // "five"; "a, b and c"
bool store_edition(const fs::path& folder, Found&);                  // the game as the PlayStation Store sells it, installed (PARAM.SFO and USRDIR, no PS3_GAME): another program, so it cannot be used. true: it is that, and the message says so
bool other_edition(const std::string& title);                         // a disc of this title is another edition of the game
std::wstring program_name();                                          // the name of the port's program, without .exe
}
