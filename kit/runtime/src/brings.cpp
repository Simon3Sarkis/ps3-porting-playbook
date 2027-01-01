// One line at the start of the log: which lists and functions of the game are at work. A list that game.txt does not name turns things off, and a pointer that nobody filled does too; both are allowed, so they have to be said.
#include "game.h"
#include "programs.h"
#include <tmx/spu.h>
#include <iterator>
namespace tmx::rt {
namespace {
struct Entry { const char* name; bool (*there)(); };
#define ENTRY(x) { #x, [] { return game.x != nullptr; } }
const Entry kEntries[] = { ENTRY(code_ready), ENTRY(start), ENTRY(window_start), ENTRY(file), ENTRY(view), ENTRY(damage), ENTRY(network_started), ENTRY(language), ENTRY(code_hook), ENTRY(rate_changed), ENTRY(waits_for_job), ENTRY(job_left_behind), ENTRY(display_set), ENTRY(marked), ENTRY(asked), ENTRY(reported), ENTRY(flip), ENTRY(reader_leaves),
    ENTRY(card_start), ENTRY(card_stop), ENTRY(vertex_program), ENTRY(scaled_copy), ENTRY(flat), ENTRY(settings_before), ENTRY(standard), ENTRY(option), ENTRY(hands), ENTRY(first_port), ENTRY(where), ENTRY(scheme), ENTRY(in_match), ENTRY(players), ENTRY(triggers), ENTRY(happens), ENTRY(in_play), ENTRY(paused), ENTRY(place), ENTRY(clock), ENTRY(spu_place) };
static_assert(sizeof(GameFunctions) == (std::size(kEntries) + 1) * sizeof(void*), "an entry of GameFunctions is not in this list, or stands there twice");       // + 1: damage_count, which goes with damage
}
std::string what_the_game_brings(u32 taken_over) {
    u32 loops = 0, filled = 0, n = 0; std::string without;
#define LOOP(name, ...) loops++; filled += name != nullptr;
#include "spu_natives.inc"
#undef LOOP
    for (auto& e : kEntries) if (e.there()) n++; else (without += " ") += e.name; const u32 states = gpu::pipes_listed();
    return "the game brings: " + std::string(kGameLists[program_running]) + ", " + std::to_string(taken_over) + " functions taken over, " + std::to_string(filled) + " of " + std::to_string(loops) + " native SPU loops, " + std::to_string(states) + " pipelines, " + std::to_string(n) + " of " + std::to_string(std::size(kEntries)) + " functions of game.h" + (without.empty() ? "" : ", without:" + without);
}
}
