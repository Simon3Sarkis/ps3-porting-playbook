// The player's own copy of the game: what is chosen, whether it is right, and in plain words what is wrong with it. Reads only, never writes into it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace tmx::ui {
namespace fs = std::filesystem;
constexpr bool kFetches = true;                                       // the setup offers to download what is missing (fetch.h)
constexpr bool kPlaysWithoutUpdate = true;                            // the only switch for it: README.txt, the page in RecompLauncher and the tests follow. true: the port plays the game as it came on the disc too, version 1.00, and the setup offers that where no update is found; the update is recommended. false: nothing is said about it, and the update is needed
struct Package { fs::path at; std::string title, label, version, needs, sum; uint64_t bytes = 0, should = 0; };      // what the open header of an update package says (.pkg). version: the one it brings, "01.04"; needs: the one that has to be there first, empty = none; sum: its own SHA-1, over everything but the last 32 bytes; should: how long it is when it is whole
struct Found { bool ok = false, warning = false, bare = false, packed = false; std::string message; fs::path at; bool image = false; uint64_t bytes = 0; std::vector<Package> packages; std::string id, help, version; };      // at: the folder that holds PS3_GAME (disc), PARAM.SFO (update), or the file. packages: the update is not installed yet, these are its steps in their order. id: whose it is, as far as that can be read. help: what the player can do, where message only says what is wrong. bare, packed: RPCS3 without system software, and still in its archive (one_folder.h)
Found check_disc(const fs::path&);                                    // a folder with PS3_GAME (or PS3_GAME itself, or its USRDIR), or a decrypted disc image
Found check_update(const fs::path&);                                  // the installed update, 1.06 or with a warning an older one: the folder BCUS98106, or one above it, or RPCS3's folder; or a folder with its five packages
bool read_package(const fs::path&, Package&);                         // false: this is no PlayStation 3 package. Reads only the header and the end
struct Steps { std::vector<Package> use; std::vector<std::string> missing; std::string cut; }; Steps steps_of(const std::vector<Package>&);      // of these packages the ones that lead from the disc's version to 1.06; which versions are missing; what is wrong with one that is not whole
std::vector<Package> packages_in(const fs::path&, int depth = 3, std::vector<fs::path>* broken = nullptr);     // all packages in a folder and a little below it, of any game
std::string short_version(const std::string&);                        // "01.06" -> "1.06"
struct Decrypted { fs::path rpcs3, eboot, libsre, libspurs, config; fs::path firmware; bool first = false; std::string system, version; };      // rpcs3: it decrypts; else all files are there already. version: whose program eboot is, "1.06"; first: that of the disc, 1.00. system: the version of RPCS3's system software, "4.93"; empty = not known
Found check_decryption(const fs::path&, Decrypted* out = nullptr);    // rpcs3.exe (or its folder), or a folder with files that are decrypted already
bool tested_system(const std::string& version);                       // the port was made and tested with it
enum class Library { AS_TESTED, SAME, OTHER, NONE };                  // SAME: only the number of the version in it is another one; bytes is then as in 4.92. OTHER: a library, but of another make: it may work. NONE: this is no decrypted library
Library library_kind(std::string& bytes, const char* sha);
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
struct Image {                                                        // a disc image (ISO 9660, files in several pieces as PS3 discs have them)
    struct Piece { uint64_t at, bytes; }; struct File { std::string path; uint64_t bytes; std::vector<Piece> pieces; }; std::vector<File> files; std::string error;
    ~Image(); bool open(const fs::path&, bool only_head = false); const File* find(const std::string& path) const; bool read(const File&, uint64_t at, void* to, size_t bytes);
    uint64_t end = 0;                                                 // where the last file ends: a shorter image is not complete. only_head: just what lies directly in the disc and in PS3_GAME, for a quick look at whose it is
private:
    void* handle = nullptr; bool head = false; bool raw(uint64_t at, void* to, size_t bytes); bool folder(uint32_t sector, uint32_t bytes, const std::string& path, int depth);
};
struct Game { const char *version, *program, *changes; }; extern const Game kGames[6]; const Game* game_of(const std::string& version); const Game* game_by(const std::string& sha1);      // the versions of the game that the port knows: SHA-1 of the decrypted program; tools/ppu/... with its changes. The first is the recommended one, the last the disc without its update
extern const char* const kTitleId; constexpr size_t kLongestInDisc = 101, kPackages = 5; extern const char *const kSha1Eboot, *const kSha1Update, *const kSha1Libsre, *const kSha1Libspurs, *const kSha1Config;
}
