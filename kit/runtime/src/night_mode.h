// Night mode ([sound] night_mode): quiet and loud come closer together, for playing at a low volume. A compressor that looks 8 ms ahead, then a ceiling that no sample passes. Off, not a single bit is touched and nothing is delayed.
#pragma once
#include <cstdint>
#include <vector>
namespace tmx::rt {
class NightMode {
public:
    static constexpr int AHEAD = 384;                                 // samples it looks ahead; so much later everything is heard while it is on
    static constexpr float CEILING = 0.5f;                            // -6 dB
    void process(float* frames, uint32_t count, uint32_t channels, bool on);      // 48000 a second, all speakers of the device together. Switching fades within 20 ms
    float gain() const { return smooth; }                             // what it does now, for the log and the tests
    static float curve(float level);                                  // level and answer in dB: how much louder or quieter a sound that lasts becomes
private:
    void begin(uint32_t channels);
    std::vector<float> late, steps; uint32_t channels_ = 0, at = 0, held = 0, filled = 0; float energy = 0, slow = 1, wet = 0, smooth = 1; double sum = 0;      // late: the sound of the last AHEAD samples; steps: the gains whose mean is used
};
}
