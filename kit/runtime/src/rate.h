// The frame rate (rate.cpp)
#pragma once
#include <tmx/ppu.h>
#include <atomic>
namespace tmx::rt {
constexpr u32 RATE_MOST = 240;                                        // `unlimited`: more pictures than this the game's smallest steps of time do not stand
constexpr double RATE_LONGEST = 1 / 20.;                               // seconds that pass for the game in one picture at most, not with 30
bool rate_set(const char* text);                                      // the setting [picture] fps, also while the game runs; false: not understood, 30 is used
u32 rate_now();                                                       // pictures a second, 0 = unlimited
void rate_set(u32 fps);                                               // also while the game runs
void rate_start();
void rate_wait();
extern std::atomic<u32> flips_asked, flips_shown;                      // written into the queue of the graphics chip by the game; carried out
s64 slowed(s64 ticks);                                                // tests: the processor's clock with TMX_SLOW taken into account
void slow_set(u32 times);                                              // tests: from now on
}
