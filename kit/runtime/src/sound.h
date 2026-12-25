// Between the console's sound clock and the PC's sound device (audio.cpp). Frames have eight channels in the console's order:
// front left, front right, centre, LFE, side left, side right, back left, back right.
#pragma once
#include "rt.h"

namespace tmx::rt {
constexpr u32 SOUND_CHANNELS = 8, SOUND_BLOCK = 256, SOUND_RATE = 48000;

// Takes blocks at the console's pace and gives frames at the device's: a small store whose level is held by resampling by a few parts in ten thousand.
class SoundBridge {
public:
    void push(const float* block);                                    // SOUND_BLOCK frames
    void pull(float* out, u32 frames);                                // silence while there is not enough
    static constexpr double AFTER = 240;                              // frames to be left behind after a pull, on average: half a block, the filter, and 2 ms for late threads
    u64 dry = 0, spilled = 0; double level = 0, speed = 1;            // how often it ran out or over; for the report and the tests
private:
    static constexpr u32 SIZE = 8192, TAPS = 32;
    SRWLOCK lock = SRWLOCK_INIT; float store[SIZE][SOUND_CHANNELS]{}; u64 in = 0, out_at = 0; double part = 0, drift = 0; bool flowing = false; u32 rise = 0;
};
void sound_matrix(u32 channels, u32 mask, float gain[][SOUND_CHANNELS]);   // one row for each channel of the device
u32 sound_channels();                                                 // speakers of the PC as the game should mix for them: 2, 6 or 8
extern std::atomic<void (*)(const float* block)> sound_tap;             // sees every mixed block, for recordings and tests
struct SoundReport { u64 due, missed, gaps, longest;                    // blocks of the running ports since the game first wrote to them; those it had not done in time; how often it fell behind, and the most blocks at once
    u64 blocks, sent, late; bool device; u32 channels, rate, period, queued; u64 opened, dry, spilled; double level; }; SoundReport sound_report();
}
