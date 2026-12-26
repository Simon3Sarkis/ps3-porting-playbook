#include "night_mode.h"
#include <algorithm>
#include <cmath>
namespace tmx::rt {
// Above -42 dB three dB more come out as one, with a soft bend of 12 dB, and everything is 10 dB louder. Measured in matches: the game lies at -30 dB most of the time, which stays about as loud as it is; its quiet moments at -47 get 10 dB,
// a fight at -21 loses 4. From the quietest to the loudest twentieth of the time it is 8 dB instead of 22
static constexpr float START = -42, RATIO = 3, BEND = 12, LIFT = 10;
float NightMode::curve(float level) { float over = level - START, less = over <= -BEND / 2 ? 0 : over >= BEND / 2 ? over : (over + BEND / 2) * (over + BEND / 2) / (2 * BEND); return LIFT - less * (1 - 1 / RATIO); }
void NightMode::begin(uint32_t n) { channels_ = n; at = held = filled = 0; energy = wet = 0; slow = smooth = 1; sum = AHEAD; late.assign((size_t)AHEAD * n, 0); steps.assign(AHEAD, 1); }
void NightMode::process(float* x, uint32_t count, uint32_t n, bool on) {
    if (!n || (!on && wet == 0)) { channels_ = 0; return; } if (n != channels_) begin(n);
    static const float kRise = 1 - std::exp(-1 / (0.004f * 48000)), kFall = 1 - std::exp(-1 / (0.06f * 48000)), kUp = std::pow(10.0f, 14 / 20.0f / 48000);      // the level follows within 4 ms up and 60 ms down; the gain comes back by 14 dB a second, too slowly to be heard as pumping
    for (uint32_t i = 0; i < count; i++, x += n) {
        float e = 0, peak = 0; for (uint32_t c = 0; c < n; c++) { if (!std::isfinite(x[c])) x[c] = 0; e += x[c] * x[c]; peak = std::max(peak, std::fabs(x[c])); } energy += (e / 2 - energy) * (e / 2 > energy ? kRise : kFall);
        const float level = 10 * std::log10(energy + 1e-12f); float g = level < -65 ? std::min(slow, 3.5f) : std::pow(10.0f, curve(level) / 20); if (peak * g > CEILING * 0.985f) g = CEILING * 0.985f / peak;       // in silence nothing is lifted further: no hiss that swells
        if (g <= slow) { slow = g; held = 7200; } else if (held) held--; else slow = std::min(slow * kUp, g);       // down at once, up again after 0.15 s. The mean over what it looks ahead makes the way down soft, and at each sample it is already as low as that one needs (0.1 dB at most is missing, for that the ceiling has room)
        sum += (double)slow - steps[at]; steps[at] = slow; smooth = (float)(sum / AHEAD); const uint32_t next = (at + 1) % AHEAD;
        if (filled < AHEAD) filled++; else wet = std::clamp(wet + (on ? 1.0f : -1.0f) / 960, 0.0f, 1.0f); for (uint32_t c = 0; c < n; c++) { float& now = late[(size_t)at * n + c]; now = x[c]; const float old = late[(size_t)next * n + c] * smooth; x[c] = wet == 1 ? old : x[c] + (old - x[c]) * wet; }
        at = next; if (!on && wet == 0) { channels_ = 0; return; }                               // off again: the rest stays as it came
    }
}
}
