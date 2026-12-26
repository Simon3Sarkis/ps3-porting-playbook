// One folder, and what of the game is in it: the disc (a folder or an image), the update (installed or in packages) and RPCS3. Only looks: nothing is written, and nothing in it is opened for writing.
#pragma once
#include "sources.h"
namespace tmx::ui {
struct Answer { fs::path at; Found found; std::string more; std::vector<fs::path> others; bool outside = false; };      // at: what is used, empty = nothing can be; found.message: what it is, or what is missing and why; more: what the player can do about it; others: just as good as `at`, the player may choose; outside: not in the folder that was chosen
struct Look { Answer game, update, key, system; fs::path in; std::string note; uint64_t folders = 0; bool stopped = false, enough = false, gone = false; int closed = 0; };      // note: what else the player should know; enough: the limits below were reached; closed: folders that Windows does not let us into. system: PS3UPDAT.PUP, Sony's file with the system software; key.at can be RPCS3's archive or an RPCS3 without system software too (one_folder.h: key_of). in: the folder that is shown as the place
struct Limits { int depth = 10; uint64_t folders = 100000; double seconds = 60, after = 3; int only = -1; };      // after: so long it goes on when everything has been found, in case there is a second copy. only: 0 the game, 1 the update, 2 RPCS3, 3 the system software: the player chose the folder for this one, and what lies elsewhere does not count
using Tell = std::function<bool(const std::string& where, uint64_t folders)>;      // called for every folder; false: stop
Look look_through(const fs::path& where, const std::vector<fs::path>& beside, const Tell& tell = {}, const Limits& = {});      // where: a folder, or a file (then it is the one that counts, and the rest is looked for beside it). beside: other places where RPCS3 may lie
Look look_near(const fs::path& home, const std::vector<fs::path>& beside, const Tell& tell = {});      // nobody has chosen a folder: that of the program and the one above it (folder_above)
const char* update_help();                                            // the easiest way to the update that the port needs
}
