// The frame rate (rate.cpp)
#pragma once
#include <tmx/ppu.h>
#include <atomic>
namespace tmx::rt {
constexpr u32 RATE_MOST = 240;                                        // `unlimited`: more pictures than this the game's smallest steps of time do not stand
u32 rate_most();                                                       // RATE_MOST, or TMX_RATE_MOST=N: only to measure what holds a picture back, no player gets it
constexpr double RATE_LONGEST = 1 / 20.;                               // seconds that pass for the game in one picture at most, not with 30
bool rate_set(const char* text);                                      // the setting [picture] fps, also while the game runs; false: not understood, 30 is used
u32 rate_now();                                                       // pictures a second, 0 = unlimited
void rate_set(u32 fps);                                               // also while the game runs
void rate_start();
void rate_turn();                                                      // the game's own thread, between two pictures (gcm.cpp: when it asks for a flip): takes what rate_ask() left
void rate_ask(const char* text, int vsync = -1);                       // from any thread: rate_set by the game's own thread, before its next picture. vsync: 0 or 1, for `display`; -1: as it is
void rate_wait();
void rate_wish(u32 most, u32 milliseconds);                            // from any thread: at most so many pictures a second for that long from now (10 s at the most); 0: the wish ends. Down at once, up again by a tenth in a second
void rate_asked(u32 number);                                          // the thread of the game: the command that shows picture `number` goes into the queue
void moment_begins();                                                 // the game itself, at the start of each of its pictures: only then the next two do anything
double rate_moment(u32 number);                                       // the moment of the game that picture `number` shows, 0: show it at once
void rate_hold(double moment);                                        // the picture of that moment is ready: comes back when it is to be shown
// Even frame times at a limit ([picture] even_frames): rate.cpp, above EvenPace::delay_for
struct EvenPace {                                                      // how long after its tick a picture is shown; seconds
    static constexpr u32 kLast = 240; double need[kLast]{}, step = 0, delay = 0; u32 n = 0;
    double delay_for(double late, double step_now, double most);       // late: the card was done so long after the tick; most: never later than so many steps
};
void even_set(bool on);                                                // from any thread, also while the game runs
double even_moment();                                                  // the thread of the graphics commands, before it shows a picture: the tick at which the work on it began, 0: show it as soon as it is ready
void even_hold(double tick, double most);                              // the thread that shows: comes back when the picture of that tick is to be shown
extern std::atomic<u32> flips_asked, flips_shown;                      // written into the queue of the graphics chip by the game; carried out
s64 slowed(s64 ticks);                                                // tests: the processor's clock with TMX_SLOW taken into account
bool time_is_slowed();
void slow_set(u32 times);                                              // tests: from now on
}
