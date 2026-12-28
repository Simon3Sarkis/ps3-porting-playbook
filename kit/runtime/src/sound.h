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
    double reserve = AFTER, most = AFTER + 720, step = 120;   // grows when it runs out again and again: threads come later on this PC than 2 ms
    void patient() { reserve = AFTER + 960; most = AFTER + 1440; step = 240; }   // for a device that asks unevenly: PipeWire on a Steam Deck comes 2 to 4 ms early or late, and 2 ms in store broke the sound two to five times a second. 22 ms also take in the short waits of the clock for a late sound engine
    u64 dry = 0, spilled = 0; double level = 0, speed = 1;            // how often it ran out or over; for the report and the tests
private:
    static constexpr u32 SIZE = 8192, TAPS = 32;
    SRWLOCK lock = SRWLOCK_INIT; float store[SIZE][SOUND_CHANNELS]{}; u64 in = 0, out_at = 0; double part = 0, drift = 0; bool flowing = false; u32 rise = 0;
};
void sound_matrix(u32 channels, u32 mask, float gain[][SOUND_CHANNELS]);   // one row for each channel of the device
u32 sound_channels();                                                 // speakers of the PC as the game should mix for them: 2, 6 or 8
extern std::atomic<u32> sound_out;                                    // how many of a port's channels reach the console's output (cellAudioOutConfigure): the first ones
extern std::atomic<void (*)(const float* block)> sound_tap;             // sees every mixed block, for recordings and tests
inline std::atomic<bool> sound_stands{ false };                       // the console's sound clock stands still, as at the end of a block: a game that is frozen goes on with the same sound (its engine waits for the clock)
void sound_set(bool on);                                              // while the game runs
extern u32 sound_waits;                                               // microseconds that the clock waits at most for a block that is late; 0: not
struct SoundReport { u64 waited, waited_us, waited_most; u64 due, missed, gaps, longest;                    // blocks of the running ports since the game first wrote to them; those it had not done in time; how often it fell behind, and the most blocks at once
    u64 blocks, sent, late; bool device; u32 channels, rate, period, queued; u64 opened, dry, spilled; double level; }; SoundReport sound_report(); struct SoundHeard { u64 broke, behind, waited_us; }; SoundHeard sound_heard(bool at_end = false);      // since the start: how often the device had played everything there was (a break that is heard), how often the clock fell a tenth of a second behind, how long it waited for late blocks
}
