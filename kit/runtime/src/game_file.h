// game.txt: what the kit has to know about a game. The build puts the text itself into the program (build/made/game_text.cpp, by tools/game_file.py), here it is read again. The scripts have the same reader
// in Python, where the names and forms are explained; tests/game_file holds both against each other. Knows nothing of the runtime: the setup, the runtime and tests use it alike.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace tmx {
extern const char* const kGameText;                                   // build/made/game_text.cpp
extern const char* const kDiscNames;                                  // the same file: what [disc] names has, a line for each file of the disc: "BYTES PATH". Empty if the game names no list
extern const char* const kGameLists[];                                 // the same file: what lists each program has, "62 hooks, no patches", as they were when this was built
extern const char* const kProgramFrames[];                             // the same file: what [program] frame has, one text for each program, "" if it names none (launcher/src/opened.h)
struct GameFile {
    struct Sized { uint64_t bytes = 0; std::string path; }; struct Package { std::string version; uint64_t bytes = 0; std::string sha1; }; struct Renamed { std::string before, now; }; struct FromMaker { std::string sha256, url; };
    struct Plain { std::string name, file, sha1, place_of, from; uint64_t bytes = 0, sealed = 0; std::string other; };      // something that is decrypted: where it lies then, its sum; from: its path in the disc, the update or the system (place_of says which); sealed, other: how long it is as long as it is encrypted, and a second path in the same place where it may lie instead (or_from)
    struct Program : Plain { std::string start, code, spu, hooks, patches, frame, starter; uint32_t handed = 0; };      // started_by: on the console another program of the same place starts this one and hands the system 16 bytes (at this address of its own) with which it is opened; "" = none
    struct Library : Plain { uint32_t place = 0, imports_from = 0; };
    std::string title, title_id, program, short_name, version, icon, edition, edition_short, what_to_bring, lost_by_leaving, copy_size, page; std::vector<std::string> same_discs, other_editions, sounds_like;
    std::string numbers() const { std::string s = title_id; for (auto& x : same_discs) s += " or " + x; return s; }      // for sentences
    bool ours(std::string_view id) const { if (id == title_id) return true; for (auto& x : same_discs) if (x == id) return true; return false; }      // same_discs: other regions' numbers of the very same game. Everywhere it then counts as title_id
    std::vector<Program> programs; std::vector<Library> libraries; std::vector<Plain> data; std::string system_version;
    bool has_update = false; std::string update_version; std::vector<Sized> update_must_have; std::vector<Package> packages; std::vector<FromMaker> from_maker; uint64_t longest_name = 0; std::vector<Sized> samples, split_samples; std::string names;
    std::string states, places, sizes, natives, repairs; std::vector<std::string> not_in_picture, second_cache, sound_threads; std::vector<Renamed> renamed; std::vector<std::pair<std::string, std::string>> start;      // start: what the game is told at every start, if nobody says something else
    struct Sold { std::string id, title; }; struct Extra { std::string title, about, program, sha1, hooks, patches, natives, repairs; uint64_t bytes = 0; std::vector<Sold> packages; bool there() const { return bytes; } } extra;      // [extra]: what the player may bring besides: another version of one of the programs, and packages of the console's shop that need it
    const Program* extra_program() const { return extra.there() ? program_named(extra.program) : nullptr; }      // the one that it takes the place of. Which of the two lies there is told by its length
    std::vector<const Plain*> plain() const { std::vector<const Plain*> v; for (auto& x : programs) v.push_back(&x); for (auto& x : libraries) v.push_back(&x); for (auto& x : data) v.push_back(&x); return v; }      // everything that is decrypted, in this order
    std::vector<std::string> program_files() const { std::vector<std::string> v; for (auto& x : programs) v.push_back(x.file); return v; }      // shaders are looked for in all of them
    const Program* program_named(std::string_view n) const { for (auto& x : programs) if (x.name == n) return &x; return nullptr; }
};
std::string read_game_file(std::string_view text, GameFile& out, std::string* dump = nullptr);       // empty: right. Else what is wrong, with its line: "game.txt, line 7: ...". dump: what was understood, one line each, for the test
std::string game_file_schema();                                       // the table of sections and names, for the test
const GameFile& game_file();                                          // the one of this program. The build has checked the text; should it be wrong all the same, the program says so and ends with 3
extern void (*game_file_tell)(const char* what);                      // how it says so where nobody reads stderr: a message box. Tests put something else there
std::string folder_of_game();                                         // "/dev_hdd0/game/TITLE_ID"
}
