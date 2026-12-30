// TMX_MEASURE=FILE: the record of a speed run. Lines: "s NAME=VALUE" what game.txt gives every player at the start (the launcher does it; a run past the launcher has to do it itself), "o VARIABLE=VALUE" the settings of a new player,
// "e NAME=VALUE" what this run really has, "x" the program, then "p US FLAGS CLOCK" for each picture: microseconds since the one before, 1 in play + 2 in the game's own pause + 4 the game cannot tell, the game's own clock in ms (-1: it has none); "n US TEXT" a note, at so many microseconds.
#include "measure.h"
#include "game.h"
#include "game_file.h"
#include "rate.h"
#include "rt.h"
#include "slow_places.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <unistd.h>                                                          // environ
#endif
namespace tmx::rt {
namespace {
struct Line { u64 at; u32 step, flags; double clock; std::string note; };
std::mutex lock; std::vector<Line> lines; std::atomic<bool> running;
const char* file() { static const char* const f = [] { const char* e = getenv("TMX_MEASURE"); return e && *e ? e : nullptr; }(); return f; }
void put(Line l) { std::lock_guard g(lock); lines.push_back(std::move(l)); }
void head(FILE* f) {
    fprintf(f, "tmx speed 1\n"); for (auto& [name, value] : game_file().start) fprintf(f, "s %s=%s\n", name.c_str(), value.c_str()); fputs(settings_told().c_str(), f);
    for (char** e = environ; e && *e; e++) if (!strncmp(*e, "TMX_", 4)) fprintf(f, "e %s\n", *e);
    char name[MAX_PATH]{}; GetModuleFileNameA(nullptr, name, sizeof name - 1); fprintf(f, "x %s\n", name); fflush(f);
}
void write() {
    FILE* f = fopen(file(), "wb"); if (!f) { log("TMX_MEASURE: %s cannot be written", file()); return; } head(f); std::vector<Line> now;
    for (;; std::this_thread::sleep_for(std::chrono::milliseconds(500))) { { std::lock_guard g(lock); now.swap(lines); } for (auto& l : now) if (l.note.empty()) fprintf(f, "p %u %u %.3f\n", l.step, l.flags, l.clock); else fprintf(f, "n %llu %s\n", (unsigned long long)l.at, l.note.c_str()); fflush(f); now.clear(); }
}
}
void measure_note(const char* text) { slow_noted++; if (file()) put({ micros(), 0, 0, 0, text }); }
void measure_picture() {
    if (!file()) return; static u64 last; const u64 now = micros(); if (!running.exchange(true)) { std::thread(write).detach(); last = now; char t[40]; snprintf(t, sizeof t, "begins"); put({ now, 0, 0, 0, t }); return; }
    const u32 flags = !game.in_play ? 4 : (game.in_play() ? 1 : 0) | (game.paused && game.paused() ? 2 : 0); put({ now, (u32)std::min<u64>(now - last, 0xFFFFFFFF), flags, game.clock ? game.clock() * 1000 : -1, {} }); last = now;
}
}
