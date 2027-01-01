// From the player's own files to a program: decrypt, translate, compile, link. What is done in which order stands in code/prepare.txt; only what changed is done again,
// so a stopped preparation goes on where it was, and a new version of the port redoes just its part.
#pragma once
#include "sources.h"
#include <mutex>
#include <rex/ui/overlay/pause_menu.h>
#include "../shared/ui/native_setup.h"
namespace tmx::ui {
namespace setup = rex::ui::setup;
struct Tools { fs::path root, data, llvm, python, code, game, bin; };      // root: the folder that holds tools, bin beside the program; data: where everything goes that is made (data beside the program, unless RecompLauncher gives another); game: the program that runs the game, with --engine as its first word; bin: what it loads; the others: shipped below root/tools (or TMX_LLVM, TMX_PYTHON for our own builds)
Tools tools_in(const fs::path& home, const fs::path& data = {}, const fs::path& like = {});      // like: home is not there yet, it will be a copy of this one
std::string tools_missing(const Tools&);                              // empty = everything is there
bool cpu_can();                                                       // AVX2, FMA, BMI: the translated code needs them
std::string rpcs3_complaint(const std::string& log); std::string rpcs3_cannot_start(unsigned long code);      // RPCS3's last complaint in its own log; why it could not even begin ("": it could)
std::string unusable(const fs::path& folder, bool try_it = true);     // why nothing can be put there, in plain words; empty = it can. try_it: makes the folder and writes a small file, else it only looks
int run_unseen(const std::wstring& command, const fs::path& in, const std::function<bool()>& stop, const fs::path* rpcs3_folder, std::string* said);      // on a desktop that is never shown; -1: it did not start. rpcs3_folder: RPCS3 keeps everything there, and gets no internet
void unlocking_over(const fs::path& data);                            // takes away what a setup that was ended in the middle of it has left (build/decrypt). Not while another one is at work there
std::string decrypt(const Tools&, const Decrypted&, const fs::path& disc, const fs::path& update, setup::StepContext&);      // fills exe/. All of them: an error in plain words, or empty
std::string refused_words(const std::string& place, const std::string& file);      // what is said when RPCS3 cannot decrypt a file; place as in game.txt: disc, update, anything else is the system software
std::string unpack_update(const Tools&, const fs::path& rpcs3, const std::vector<Package>&, fs::path& at, setup::StepContext&, unsigned patience = 90000);      // the player's own RPCS3 unpacks the packages in their order, unseen, in a folder of ours (build/unpack); its own folder stays as it is. at: where the installed update lies then. patience: ms without anything new, then RPCS3 is stuck
std::string unpack_package(const Tools&, const fs::path& rpcs3, const fs::path& package, uint64_t bytes, const std::string& name, const std::string& title, fs::path& at, setup::StepContext&, unsigned patience = 90000);      // the same for one package that is no update but something for the game (a map pack)
fs::path kept_extra(const Tools&);                                    // where the other version of a program lies that the player has brought ([extra], extra.h); it counts as soon as it is there
void unpack_over(const Tools&);                                       // removes that folder again
std::vector<std::string> not_decrypted(const Tools&);                // reads the files that decrypt makes: names of those that are missing or not what the port was made from
std::string translate(const Tools&, setup::StepContext&); std::string compile(const Tools&, setup::StepContext&, int jobs = 0);
bool code_ready(const Tools&);                                        // tmx_code.dll and all files below exe are there as this version left them, by name, size and time
void drop_old_layout(const fs::path& to);      // after a newer version was copied over an older one
// A new version over an installed one. First everything that is new is copied into TO/~update: until then nothing of the installed one is touched, it may be stopped or fail. Then each file takes its place in one move, the program itself last, and the old ones are kept until all is done. "" = done
std::string place_program(const fs::path& from, const fs::path& to, const std::vector<std::string>& not_ours, setup::StepContext&);
bool swap_back(const fs::path& to);                                   // at the start of a program and before the next try: what a swap left that was ended in the middle (power, a crash). The installed version is as before then, or if all was done the rest is taken away. true: there was something
void drop_changed(const fs::path& from, const fs::path& to, const std::vector<std::string>& not_ours = {});          // removes files of an older version of the port that have the same name and size but other contents: the copying would keep them
std::vector<std::string> code_check(const Tools&, int* looked = nullptr); // reads all that whole: names of what is missing or damaged; if there is any, code_ready says no from now on and decrypt, translate and compile make it again
struct FileList {                                                     // build/files.txt: the files of the disc and the update as they were when the setup had them, "size hash name" (hash -: only the size is known)
    struct One { uint64_t bytes = 0; std::string hash; }; struct AsOnTheDrive { bool operator()(const std::string& a, const std::string& b) const { return _stricmp(a.c_str(), b.c_str()) < 0; } }; using Files = std::map<std::string, One, AsOnTheDrive>; Files files; std::mutex m;      /* large and small letters are one name, as on the drive: an image can have PACKED where the disc has packed */ bool damaged = false;       // name: "disc/PS3_GAME/..." or "update/..."
    bool name_rightly();                                              // names that another program had cut become those of the disc (mend_names does it with the files themselves). True: something was changed
    bool read(const Tools&); bool write(const Tools&) const;          // read false: there is none, or (damaged) it is not as it was written
    std::string add(const std::string& name, const fs::path& folder, bool hashes, setup::StepContext&, const std::string& leave_out = "");       // the files of a folder; one that was copied just now is known already. hashes: reads the others for theirs
    std::vector<std::string> wrong(const fs::path& disc, const fs::path& update, bool all, setup::StepContext* = nullptr) const;      // names of files that are missing or changed. all: reads everything, else it looks at the sizes
};
std::string only_same(const fs::path& from, const fs::path& to);      // takes away what lies in our own copy `to` and is not, byte for byte, what `from` has there: another update must not mix with the old one, whose files can have the same size
// Where our copy of the disc came from stands in game/disc_from.txt. What is there already with the right size stays, if it is from the same source; if it is from another one (a better copy after a damaged one), its contents are compared
struct DiscSource { fs::path note; std::string now; bool compare = false; DiscSource(const fs::path& note, const fs::path& source, const std::string& known); void done() const; };      // known: the source that an earlier setup remembered, if there is no note yet
std::string copy_image(const fs::path& image, const fs::path& to, setup::StepContext&, FileList* = nullptr, bool compare = false); std::string copy_tree(const fs::path& from, const fs::path& to, setup::StepContext&, const std::string& leave_out = "", FileList* = nullptr, const std::string& name = "", bool compare = false);       // a list: what is copied is written into it, with its hash
int jobs_here();                                                      // how many compilers at once: processors and memory
bool is_link(const fs::path&);                                          // a junction or symbolic link: what lies behind it is not ours, and nothing there is deleted
std::string in_use(const fs::path& game);                              // the installed program is running (it cannot be written then): what to tell the player; empty: free. Looked at before anything there is changed
std::string bring_user(const fs::path& from, const fs::path& to, rex::ui::setup::StepContext& c);      // saved games, trophies and settings of an installed version (data/user) for a new one beside it: copied and compared. What is there already and newer stays, a saved game always as a whole; what gives way is kept in to/replaced
std::string shaders_because(const std::string& before, const std::string& now);     // the title while shaders are made: for another version of the port, another card or driver, or for the first time. Both: "CARD AND DRIVER, port VERSION" as setup.ini remembers it (graphics)
std::string build_shaders(const Tools&, const std::vector<std::wstring>& environment, setup::StepContext&, const std::function<void(int done, int total)>& tell = {});      // the game makes them itself, without a window
bool can_build_shaders(const Tools&);
void remember_environment();                                          // first thing in the program: start_again gives it on as it was, without what the game has put into it since (its settings)
bool start_program(const fs::path& exe, const std::wstring& arguments, const fs::path& in);      // another program of ours, with the surroundings of the first moment
bool start_again(const std::wstring& arguments);                      // this program once more, with these arguments; it is on its own from then on
constexpr size_t kLongestFolder = 130;                                // letters of the data folder: the longest name below it, a speech file of the disc, has 111, and Windows ends at 259
constexpr uint64_t kSpaceForCode = 1600ull << 20;                     // translated code, objects, program and shaders
}
