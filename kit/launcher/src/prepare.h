// From the player's own files to a program: decrypt, translate, compile, link. What is done in which order stands in code/prepare.txt; only what changed is done again,
// so a stopped preparation goes on where it was, and a new version of the port redoes just its part.
#pragma once
#include "sources.h"
#include <mutex>
#include <rex/ui/overlay/pause_menu.h>
#include "../shared/ui/native_setup.h"
namespace tmx::ui {
namespace setup = rex::ui::setup;
struct Tools { fs::path root, data, llvm, python, code, game, bin; };      // root: the program's folder; data: where everything goes that is made (root/data, unless RecompLauncher gives another); game: the program that runs the game, with --engine as its first word; bin: what it loads; the others: shipped below root/tools (or TMX_LLVM, TMX_PYTHON for our own builds)
Tools tools_in(const fs::path& root, const fs::path& data = {});
std::string tools_missing(const Tools&);                              // empty = everything is there
bool cpu_can();                                                       // AVX2, FMA, BMI: the translated code needs them
std::string unusable(const fs::path& folder, bool try_it = true);     // why nothing can be put there, in plain words; empty = it can. try_it: makes the folder and writes a small file, else it only looks
std::string decrypt(const Tools&, const Decrypted&, const fs::path& disc, const fs::path& update, setup::StepContext&);      // fills exe/. All of them: an error in plain words, or empty
std::string unpack_update(const Tools&, const fs::path& rpcs3, const std::vector<Package>&, fs::path& at, setup::StepContext&, unsigned patience = 90000);      // the player's own RPCS3 unpacks the packages in their order, unseen, in a folder of ours (build/unpack); its own folder stays as it is. at: where the installed update lies then. patience: ms without anything new, then RPCS3 is stuck
void unpack_over(const Tools&);                                       // removes that folder again
std::vector<std::string> not_decrypted(const Tools&);                // reads the files that decrypt makes: names of those that are missing or not what the port was made from
std::string translate(const Tools&, setup::StepContext&); std::string compile(const Tools&, setup::StepContext&, int jobs = 0);
bool code_ready(const Tools&);                                        // tmx_code.dll and all files below exe are there as this version left them, by name, size and time
void drop_changed(const fs::path& from, const fs::path& to);          // removes files of an older version of the port that have the same name and size but other contents: the copying would keep them
std::vector<std::string> code_check(const Tools&, int* looked = nullptr); // reads all that whole: names of what is missing or damaged; if there is any, code_ready says no from now on and decrypt, translate and compile make it again
struct FileList {                                                     // build/files.txt: the files of the disc and the update as they were when the setup had them, "size hash name" (hash -: only the size is known)
    struct One { uint64_t bytes = 0; std::string hash; }; std::map<std::string, One> files; std::mutex m; bool damaged = false;       // name: "disc/PS3_GAME/..." or "update/..."
    bool read(const Tools&); bool write(const Tools&) const;          // read false: there is none, or (damaged) it is not as it was written
    std::string add(const std::string& name, const fs::path& folder, bool hashes, setup::StepContext&, const std::string& leave_out = "");       // the files of a folder; one that was copied just now is known already. hashes: reads the others for theirs
    std::vector<std::string> wrong(const fs::path& disc, const fs::path& update, bool all, setup::StepContext* = nullptr) const;      // names of files that are missing or changed. all: reads everything, else it looks at the sizes
};
std::string copy_image(const fs::path& image, const fs::path& to, setup::StepContext&, FileList* = nullptr); std::string copy_tree(const fs::path& from, const fs::path& to, setup::StepContext&, const std::string& leave_out = "", FileList* = nullptr, const std::string& name = "");       // a list: what is copied is written into it, with its hash
int jobs_here();                                                      // how many compilers at once: processors and memory
std::string build_shaders(const Tools&, const std::vector<std::wstring>& environment, setup::StepContext&, const std::function<void(int done, int total)>& tell = {});      // the game makes them itself, without a window
bool can_build_shaders(const Tools&);
void remember_environment();                                          // first thing in the program: start_again gives it on as it was, without what the game has put into it since (its settings)
bool start_again(const std::wstring& arguments);                      // this program once more, with these arguments; it is on its own from then on
constexpr size_t kLongestFolder = 130;                                // letters of the data folder: the longest name below it, a speech file of the disc, has 111, and Windows ends at 259
constexpr uint64_t kSpaceForCode = 1600ull << 20;                     // translated code, objects, program and shaders
}
