// Real haptics (player standard 4.7): what a controller with voice coils (DualSense) or HD Rumble (Switch) feels like. General: the game only says what is happening (Host::happens), this makes a signal of it, and two ways take it to the hands:
// the sound device of a DualSense on its cable, whose channels 3 and 4 are the coils (input_haptics.cpp), and packets of two tones for each side for a Switch controller (hd_packet).
// Nothing here knows a game, a device or a clock, so tests can listen to it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "felt.h"
namespace tmx::input {
struct Happens {                                                       // of one player, now. Everything 0 to 1
    float engine = 0, load = 0;                                        // how fast it turns (0: off), how hard it works
    float road = 0;                                                    // the ground under the wheels: grows with the speed
    float boost = 0;                                                   // a turbo
    float side = 0;                                                    // -1 left .. 1 right: where the next blow comes from
    float left_fires = 0;                                              // shots a second while the console's L2 is held (the layer knows the button)
    uint32_t shots = 0, heavy = 0, blows = 0; float blow = 0;          // counters that only grow: a light shot, a heavy one, a blow; blow: how strong the newest one was
};
enum class Haptics : int { OFF, VIBRATION, FULL };                     // OFF: motors as on the console. VIBRATION: the game's own vibration, finer. FULL: and what happens in the game
class Feeling {                                                        // the signal for one controller, both hands
public:
    void motors(uint8_t fine, uint8_t strong) { if (strong > large_ + 24) kick(hit_, (strong - large_) / 255.f * .55f, 0, 62, .07f); large_ = strong; small_ = fine; }      // as the console sets them: small on or off, large 0..255
    void happens(const Happens& h) {
        if (fresh_) { was_ = h; fresh_ = false; } now_ = h;
        if (h.shots != was_.shots) kick(shot_, .34f, .25f, 150, .022f); if (h.heavy != was_.heavy) kick(shot_, .8f, 0, 78, .11f); if (h.blows != was_.blows && h.blow > 0) kick(hit_, .35f + .65f * std::min(h.blow, 1.f), h.side, 48 + 30 * (1 - std::min(h.blow, 1.f)), .09f + .13f * std::min(h.blow, 1.f));
        was_ = h;
    }
    Felt felt;                                                         // and the game's own sounds
    void quiet() { felt.quiet(); now_ = {}; was_ = {}; fresh_ = true; large_ = small_ = 0; shot_ = hit_ = {}; }
    // Adds nothing up: writes n pairs left, right, each within -1..1, at `rate` a second
    void write(float* out, int n, float rate, Haptics how, float strength) {
        const bool full = how == Haptics::FULL; const float slow = 1 - std::exp(-1 / (rate * .03f)), dt = 1 / rate;
        for (int i = 0; i < n; i++) {
            ease(big_, large_ / 255.f, slow); ease(fine_, small_ ? 1.f : 0.f, slow); ease(engine_, full ? now_.engine : 0, slow * .5f); ease(load_, full ? now_.load : 0, slow); ease(road_, full ? now_.road : 0, slow); ease(boost_, full ? now_.boost : 0, slow);
            float v = big_ * .62f * tone(a_, 52 + 16 * big_, dt) + fine_ * .34f * tone(b_, 172, dt);
            if (engine_ > .001f) { const float f = 27 + 58 * engine_, uneven = 1 + .18f * std::sin(6.2832f * d_); d_ = turn(d_ + f * .5f * dt); v += (.05f + .13f * load_) * std::min(engine_ * 8, 1.f) * uneven * (tone(c_, f, dt) + .35f * std::sin(6.2832f * 2 * c_)); }
            if (boost_ > .001f) v += boost_ * .26f * tone(e_, 88 + 14 * noise(), dt); float l = v, r = v;
            if (road_ > .001f) { grit_ += .06f * (noise() - grit_); grit2_ += .06f * (noise() - grit2_); l += road_ * road_ * .9f * grit_; r += road_ * road_ * .9f * grit2_; }
            blow(shot_, dt, l, r); blow(hit_, dt, l, r); out[2 * i] = l * strength; out[2 * i + 1] = r * strength;
        }
        if (full) felt.news(), felt.write(out, n, rate, strength); for (int i = 0; i < 2 * n; i++) out[i] = soft(out[i]);
    }
    // The same for a controller that takes tones instead of a signal: for each hand a low and a high one, strength 0..1 and hertz
    struct Tones { float low, low_hz, high, high_hz; };
    void tones(Tones t[2], float dt, Haptics how, float strength) {
        const bool full = how == Haptics::FULL; const float big = large_ / 255.f; Felt::Now f; if (full) felt.news(), f = felt.now(dt); for (int s = 0; s < 2; s++) {
            auto part = [&](const Kick& k) { const float way = s ? 1 + k.side : 1 - k.side; return k.t < 5 ? k.force * std::exp(-k.t / k.fall) * std::min(way, 1.f) : 0.f; }; const float shot = part(shot_), hit = part(hit_); const float motor = full && now_.engine > 0 ? .06f + .14f * now_.load : 0, turbo = full ? now_.boost * .3f : 0;
            t[s].low = big * .62f; t[s].low_hz = 60; if (motor > t[s].low) t[s] = { motor, 41 + 58 * now_.engine, 0, 0 }; if (hit > t[s].low) t[s].low = hit, t[s].low_hz = hit_.hz; if (shot > t[s].low && shot_.hz < 100) t[s].low = shot, t[s].low_hz = shot_.hz;
            t[s].high = small_ ? .34f : 0; t[s].high_hz = 172; if (turbo > t[s].high) t[s].high = turbo, t[s].high_hz = 110; if (shot > t[s].high && shot_.hz >= 100) t[s].high = shot, t[s].high_hz = shot_.hz; if (full && now_.road * now_.road * .2f > t[s].high) t[s].high = now_.road * now_.road * .2f, t[s].high_hz = 130 + 60 * noise();
            if (f.deep[s] > t[s].low) t[s].low = f.deep[s], t[s].low_hz = 62; if (f.crisp[s] > t[s].high) t[s].high = f.crisp[s], t[s].high_hz = 160;
            t[s].low = std::clamp(t[s].low * strength, 0.f, 1.f); t[s].high = std::clamp(t[s].high * strength, 0.f, 1.f); }
        shot_.t += dt; hit_.t += dt;
    }
private:
    struct Kick { float force = 0, side = 0, hz = 60, fall = .1f, t = 9, turn = 0; }; Kick shot_, hit_; Happens now_, was_; bool fresh_ = true; uint8_t large_ = 0, small_ = 0; uint32_t seed_ = 0x9E3779B9;
    float big_ = 0, fine_ = 0, engine_ = 0, load_ = 0, road_ = 0, boost_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, e_ = 0, grit_ = 0, grit2_ = 0;
    static float turn(float x) { return x - std::floor(x); } static float tone(float& at, float hz, float dt) { at = turn(at + hz * dt); return std::sin(6.2832f * at); } static void ease(float& v, float to, float k) { v += (to - v) * k; if (std::fabs(v) < 1e-5f) v = 0; }
    float noise() { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return (float)(seed_ >> 8) / 8388608.f - 1; }
    static float soft(float x) { return std::fabs(x) < .7f ? x : std::copysign(.7f + .3f * std::tanh((std::fabs(x) - .7f) / .3f), x); }      // never beyond what the coil can do, without a hard edge
    void kick(Kick& k, float force, float side, float hz, float fall) { if (k.t < 5 && k.force * std::exp(-k.t / k.fall) > force) return; k = { force, side, hz, fall, 0, 0 }; }      // a stronger one goes on
    static void blow(Kick& k, float dt, float& l, float& r) { if (k.t > 8 * k.fall) return; const float v = k.force * std::min(k.t / .0015f, 1.f) * std::exp(-k.t / k.fall) * std::sin(6.2832f * k.turn); k.turn += k.hz * dt; k.t += dt; l += v * std::min(1 - k.side, 1.f); r += v * std::min(1 + k.side, 1.f); }
};
// A packet with tones for a Switch controller: 0x10, a number that SDL puts in, then four bytes for each hand. The coding is the one that the free descriptions of these controllers give: 32 steps an octave above 10 Hz; loudness in 100 steps
constexpr int HD_PACKET = 10;
inline void hd_hand(const Feeling::Tones& t, uint8_t* o) {
    auto loud = [](float a) { if (a < .0078f) return 0; const float x = std::log2(std::min(a, 1.f)); return (int)std::clamp(std::round(a < .115f ? 15 + (x + 3.152f) * 4 : a < .2275f ? 16 + (x + 3.09f) * 16 : 32 + (x + 2.121f) * 32), 0.f, 100.f); };      // quarter octaves, then sixteenths, then thirty-seconds: every step within one of the known table
    if (loud(t.low) == 0 && loud(t.high) == 0) { o[0] = 0; o[1] = 1; o[2] = 0x40; o[3] = 0x40; return; }
    auto step = [](float hz) { return (int)std::round(std::log2(hz / 10) * 32); }; const int hf = (std::clamp(step(std::clamp(t.high > 0 ? t.high_hz : 320.f, 82.f, 1252.f)), 0x61, 0xDF) - 0x60) * 4, lf = std::clamp(step(std::clamp(t.low > 0 ? t.low_hz : 160.f, 41.f, 626.f)), 0x41, 0xBF) - 0x40, ha = loud(t.high) * 2, la = loud(t.low);
    o[0] = (uint8_t)hf; o[1] = (uint8_t)(ha | (hf >> 8 & 1)); o[2] = (uint8_t)(lf | (la & 1 ? 0x80 : 0)); o[3] = (uint8_t)(0x40 + la / 2);
}
inline void hd_packet(const Feeling::Tones t[2], uint8_t* p) { memset(p, 0, HD_PACKET); p[0] = 0x10; hd_hand(t[0], p + 2); hd_hand(t[1], p + 6); }
inline bool hd_rests(const uint8_t* p) { static const uint8_t rest[4] = { 0, 1, 0x40, 0x40 }; return !memcmp(p + 2, rest, 4) && !memcmp(p + 6, rest, 4); }
}
