// What the game's own sounds feel like. For a game without vibration, or with a poor one: whoever plays the effects says which sound begins, how loud on the left and on the right, and when it ends (input.h, sound_begins ..), and a signal for the hands is made out of the sound itself.
// So everything that can be heard near the player can be felt, at the same moment, with its distance and its side, and nobody has to make a list of happenings. Music and speech are not for the hands: a game leaves them out.
// General and without a clock or a device, as haptics.h: tests can listen to it.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>
namespace tmx::input {
constexpr int FELT_STEP = 8;                                           // of so many samples of a sound one is kept for the hands
struct Touch { std::vector<float> deep, crisp; uint32_t loop = ~0u; float force = 0, body = 0; };  // force, body: 0 to 1, how deep its first moment is and how much of that is left a tenth of a second later: a rifle is short and dry (0.5, 0), a heavy weapon neither. deep: what a coil can follow itself (below about 170 Hz). crisp: how strong everything above is, for a tone of our own. loop: where it goes on at its end; ~0: it ends
// Any sound, one sample after the other (-1 to 1): what is left of it for the hands. rate: of the sound, only for the filters
class Touching {
public:
    Touch t; explicit Touching(float r, size_t samples) : rate(r), k(1 - std::exp(-6.2832f * 170 / r)), e(1 - std::exp(-6.2832f * 45 / r)), w(1 - std::exp(-6.2832f * 420 / r)), quick(1 - std::exp(-FELT_STEP / (r * .012f))), lazy(1 - std::exp(-FELT_STEP / (r * .45f))) { t.deep.reserve(samples / FELT_STEP + 1); t.crisp.reserve(samples / FELT_STEP + 1); }
    void add(float y) {
        x1 += k * (y - x1); x2 += k * (x1 - x2); a += k * (x2 - a) * .12f; h1 += w * (y - h1); const float up = y - h1; h2 += w * (up - h2); v = std::fabs(up - h2); c += e * (v - c); if (++n < FELT_STEP) return; n = 0;      // a: what stands still is no movement
        // Skin gets used to what goes on evenly and feels what changes: a shot, a step and a wall that falls come through as they are, a fire that burns for twenty seconds steps back in the first one. Without this a fight was one long shaking in which nobody felt their own rifle
        const float now = std::fabs(x2 - a) * 2 + c; fast += (now > fast ? .5f : quick) * (now - fast); const float g = std::clamp(1.3f * (1 - .9f * slow / (fast + 1e-4f)), .1f, 1.f); slow += lazy * (fast - slow); t.deep.push_back((x2 - a) * g); t.crisp.push_back(c * g);
    }
    Touch&& done() {
        auto part = [&](float from, float to) { double s = 0; int c = 0; for (size_t i = (size_t)(from * rate / FELT_STEP); i < (size_t)(to * rate / FELT_STEP) && i < t.deep.size(); i++) s += t.deep[i] * t.deep[i], c++; return c ? (float)std::sqrt(s / c) : 0.f; };
        t.force = std::clamp(std::max(part(0, .05f), part(.05f, .15f)) / .32f, 0.f, 1.f); t.body = std::clamp((part(.05f, .15f) - .03f) / .22f, 0.f, 1.f); return std::move(t);
    }
private:
    float rate, k, e, w, quick, lazy, fast = 0, slow = 0, h1 = 0, h2 = 0, x1 = 0, x2 = 0, a = 0, c = 0, v = 0; int n = 0;
};
// Sony's ADPCM: 16 bytes are 28 samples
inline Touch touch_of(const uint8_t* b, size_t bytes, uint32_t loop_byte, float rate) {
    static const float kA[5] = { 0, 60 / 64.f, 115 / 64.f, 98 / 64.f, 122 / 64.f }, kB[5] = { 0, 0, -52 / 64.f, -55 / 64.f, -60 / 64.f };
    const size_t blocks = bytes / 16; Touching x(rate, blocks * 28); Touch& t = x.t; float p = 0, q = 0; if (loop_byte != ~0u && loop_byte < bytes) t.loop = loop_byte / 16 * 28 / FELT_STEP;
    for (size_t i = 0; i < blocks; i++, b += 16) {
        const int shift = std::min(b[0] & 15, 12), f = std::min(b[0] >> 4, 4);
        for (int s = 0; s < 28; s++) {
            const int nibble = s & 1 ? b[2 + s / 2] >> 4 : b[2 + s / 2] & 15; const float z = (float)((int16_t)(nibble << 12) >> shift) + p * kA[f] + q * kB[f]; q = p; p = std::clamp(z, -32768.f, 32767.f); x.add(p / 32768);
        }
    }
    return x.done();
}
Touch touch_of_mp3(const uint8_t* b, size_t bytes, uint32_t loop_byte, float rate);      // felt.cpp: a whole MP3. loop_byte 0: round and round, else it ends
struct Raw { std::vector<uint8_t> bytes; uint32_t loop; float rate; std::once_flag once; Touch touch; Touch (*make)(const uint8_t*, size_t, uint32_t, float) = touch_of; const Touch& get() { std::call_once(once, [this] { touch = make(bytes.data(), bytes.size(), loop, rate); std::vector<uint8_t>().swap(bytes); }); return touch; } };      // copied where the sound begins, worked out where it is felt first: never on the thread of the game's sound
struct SoundNews { enum What : uint8_t { BEGINS, GOES, ENDS, MINE } what; int voice; float left, right, hz; std::shared_ptr<Raw> raw; float mine = 0; uint32_t who = ~0u; };      // mine: 0 the world, 1 what the player does with full force (a shot), between: a step, a hand on the weapon. who: whose it is, one bit for each player; for the others it belongs to the world
struct Hearing { float from = .035f, full = .22f; };                     // the loudness at which a sound begins to be felt, and at which it is felt fully: the game's own numbers
// One writer (the thread of the game's sound), any number of readers, each with its own place. Who is too far behind begins anew with what is new
class SoundLine {
public:
    void put(SoundNews n) { std::lock_guard l(lock_); ring_[head_ % kRoom] = std::move(n); head_++; }
    template <class F> bool read(uint32_t& at, F f) { std::lock_guard l(lock_); const bool lost = head_ - at > kRoom; if (lost) at = head_; for (; at != head_; at++) f(ring_[at % kRoom]); return !lost; }      // f only takes a copy: the thread of the game's sound waits meanwhile
    uint32_t now() { std::lock_guard l(lock_); return head_; }
    Hearing hearing;
private:
    static constexpr uint32_t kRoom = 1024; std::mutex lock_; SoundNews ring_[kRoom]; uint32_t head_ = 0;
};
extern SoundLine sound_line;
inline float felt_loud(float x) { const Hearing h = sound_line.hearing; x = (std::fabs(x) - h.from) / std::max(h.full - h.from, 1e-4f); return x <= 0 ? 0 : std::pow(std::min(x, 1.2f), 1.25f); }      // of the world's sounds
class Felt {                                                           // of one controller
public:
    void quiet() { for (auto& v : voices_) v.raw.reset(); duck_ = 0; at_ = sound_line.now(); began_ = true; }
    void of(uint32_t port) { me_ = port < 32 ? 1u << port : ~0u; }        // whose hands these are
    void news() {
        if (!began_) { quiet(); return; }                                 // a controller that has just come does not get what sounded before it all at once
        news_.clear(); const bool all = sound_line.read(at_, [&](const SoundNews& n) { news_.push_back(n); }); for (SoundNews& n : news_) [&] {      // worked out here, without the lock
            if (!(n.who & me_)) { if (n.what == SoundNews::MINE) return; n.mine = 0; }
            if (n.voice < 0 || n.voice >= kVoices) return; Voice& v = voices_[n.voice];
            if (n.what == SoundNews::BEGINS) { v = {}; v.raw = n.raw; v.hz = n.hz; v.mine = n.mine; v.loud_at(n.left, n.right); duck_ = std::max(duck_, n.mine); } else if (n.what == SoundNews::MINE) { v.mine = n.mine; v.loud_at(v.l, v.r); duck_ = std::max(duck_, n.mine); } else if (n.what == SoundNews::ENDS) v.ends = true; else { v.loud_at(n.left, n.right); v.hz = n.hz; }
        }();
        if (!all) for (auto& v : voices_) v.raw.reset();
    }
    // The signal of all sounds together, added to out (pairs left, right)
    // While the player shoots, the world steps back for about a tenth of a second: in a fight nobody felt their own rifle otherwise
    void write(float* out, int n, float rate, float strength) {
        const float duck = duck_, back = std::exp(-1 / (rate * .11f)); duck_ *= std::exp(-n / (rate * .11f)); if (duck_ < .01f) duck_ = 0;
        for (auto& v : voices_) {
            if (!v.raw) continue; const Touch& t = v.raw->get(); const double step = v.hz / FELT_STEP / rate; const float turn = 150 / rate, fall = 1 - 1 / (rate * .02f), tire = 1 - 1 / (rate * 1.2f);
            float low = duck; for (int i = 0; i < n; i++, low *= back) {
                size_t k = (size_t)v.at; if (k + 1 >= t.deep.size()) { if (t.loop == ~0u || t.loop + 2 >= t.deep.size()) { v.raw.reset(); break; } v.at = t.loop + (v.at - (double)k); k = (size_t)v.at; v.round = true; }
                const float f = (float)(v.at - (double)k); v.at += step; if (v.ends) { v.fade *= fall; if (v.fade < .01f) { v.raw.reset(); break; } } if (v.round && v.worn > .3f) v.worn *= tire;      // what goes on and on (a machine, the wind) steps back after a moment
                if (v.left <= 0 && v.right <= 0) continue; v.phase += turn; if (v.phase >= 1) v.phase -= 1;
                const float s = (t.deep[k] * (1 - f) + t.deep[k + 1] * f) * 2.4f + (t.crisp[k] * (1 - f) + t.crisp[k + 1] * f) * 1.1f * std::sin(6.2832f * v.phase), w = s * v.fade * v.worn * strength * (v.mine > 0 ? (1 + v.mine) * v.punch(1 / rate) : 1 - .8f * low); out[2 * i] += w * v.left; out[2 * i + 1] += w * v.right;
            }
        }
    }
    // For controllers that only have motors, or take tones: how strong the deep and the crisp part are now, 0 to 1, for each hand
    struct Now { float deep[2] = {}, crisp[2] = {}; };
    Now now(float dt) {
        Now o; const float duck = duck_; duck_ *= std::exp(-dt / .11f); for (auto& v : voices_) {
            if (!v.raw) continue; const Touch& t = v.raw->get(); const double step = v.hz / FELT_STEP * dt; size_t a = (size_t)v.at, b = (size_t)(v.at + step) + 1; if (a >= t.deep.size()) { if (t.loop == ~0u || t.loop + 2 >= t.deep.size()) { v.raw.reset(); continue; } v.at = t.loop; a = t.loop; b = (size_t)(v.at + step) + 1; v.round = true; }
            float d = 0, c = 0; for (size_t i = a; i < std::min(b, t.deep.size()); i++) d = std::max(d, std::fabs(t.deep[i])), c = std::max(c, t.crisp[i]); v.at += step; if (v.ends) { v.fade *= std::exp(-dt / .02f); if (v.fade < .01f) { v.raw.reset(); continue; } } if (v.round && v.worn > .35f) v.worn *= std::exp(-dt / 1.2f);
            float punch = v.punch(dt); punch *= punch; /* a motor turns on by itself for a moment: shorter than for a coil */ for (int s = 0; s < 2; s++) { const float g = (s ? v.right : v.left) * v.fade * v.worn * (v.mine > 0 ? 1 - .15f * v.mine : 1 - .8f * duck) * punch; o.deep[s] = std::min(1.f, o.deep[s] + d * .72f * g); o.crisp[s] = std::min(1.f, o.crisp[s] + c * .55f * g); }
        }
        return o;
    }
    int playing() const { int n = 0; for (auto& v : voices_) n += v.raw && (v.left > 0 || v.right > 0); return n; }
private:
    static constexpr int kVoices = 256; struct Voice { std::shared_ptr<Raw> raw; double at = 0; float hz = 0, left = 0, right = 0, fade = 1, phase = 0; bool ends = false, round = false; float worn = 1, mine = 0, l = 0, r = 0, age = 0;
        // One's own shot is always as strong, also when the game fades its sound in or the player has turned it down; the world is as loud as it is
        void loud_at(float a, float b) { l = a; r = b; if (mine < .9f) { left = felt_loud(a); right = felt_loud(b); return; } const float most = std::max(std::fabs(a), std::fabs(b)); const float how = .55f + .6f * (raw ? raw->get().force : .5f); left = most > 0 ? how * (.4f + .6f * std::fabs(a) / most) : 0; right = most > 0 ? how * (.4f + .6f * std::fabs(b) / most) : 0; }
        // And it is a punch: what rings on behind it for a second would melt a burst into one shaking
        float punch(float dt) { if (mine < .9f) return 1; const float body = raw->get().body, x = .1f + .9f * std::exp(-std::max(0.f, age - .012f) / (.03f + .11f * body)); age += dt; return x; } }; Voice voices_[kVoices]; uint32_t at_ = 0, me_ = ~0u; bool began_ = false; float duck_ = 0; std::vector<SoundNews> news_;
};
}
