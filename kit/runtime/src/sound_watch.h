// sound_watch.cpp: how the sound did, in every player's log, and the rule that it goes before the pictures
#pragma once
#include "rt.h"
#include "rate.h"
#include <atomic>
#include <cmath>
#include <string>
namespace tmx::rt { void rate_wish(u32 most, u32 milliseconds); }        // rate.cpp, the part `even`: at most so many pictures a second for that long from now; 0: the wish ends
namespace tmx::rt::sound {
void watch(bool missed, bool late);                                     // the clock of the sound, once per block: was it not done in time; had the clock to wait for it
void last();                                                            // the program ends: the line for what has not been said yet
u64 engine_idle();                                                      // spu_threads.cpp: microseconds the sound engine's thread has waited since the start
struct Second { double pictures = 0, busy = 0; bool braked = false; };
struct Part { u32 seconds = 0, blocks = 0, missing = 0, holes = 0, longest = 0, braked = 0; u64 broke = 0, behind = 0, waited_ms = 0; double pictures = 0, least = 1e9, busy = 0, most = 0; void add(const Second&); std::string text(const char* what) const; };
struct Brake { double now = 0, from = 0; u32 recent = 0, calm = 0; u32 second(u32 holes, double shown); };
}
