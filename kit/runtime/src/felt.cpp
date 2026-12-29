// The game's side of felt.h: what begins, goes on and ends, from the thread that plays the game's effects
#include "input_inner.h"
#include "felt.h"
#include <unordered_map>
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NONSTANDARD_BUT_LOGICAL
#include "minimp3/minimp3.h"
namespace tmx::input {
SoundLine sound_line; static std::unordered_map<uint64_t, std::shared_ptr<Raw>> known; static size_t kept;      // of the writing thread only
Touch touch_of_mp3(const uint8_t* b, size_t bytes, uint32_t loop_byte, float rate) {
    static thread_local mp3dec_t d; mp3dec_init(&d); Touching x(rate, bytes * 8); static thread_local mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; const bool round = loop_byte != ~0u; bool begun = round; size_t at = 0, quiet = 0, all = 0;
    while (at < bytes && all < 40u << 20) {
        mp3dec_frame_info_t f; const int n = mp3dec_decode_frame(&d, b + at, (int)std::min<size_t>(bytes - at, 1 << 20), pcm, &f); if (f.frame_bytes <= 0) break; at += f.frame_bytes; all += n;
        for (int i = 0; i < n; i++) { float y = 0; for (int c = 0; c < f.channels; c++) y += pcm[i * f.channels + c]; y /= 32768.f * std::max(f.channels, 1); if (!begun && std::fabs(y) < .004f && ++quiet < 2400) continue; begun = true; x.add(y); }      // MP3 begins with a tenth of a second of nothing at most: the hands do not wait for it, they feel it with the flash
    }
    if (round) x.t.loop = 0; return x.done();
}
bool sounds_wanted() { static const bool tells = [] { const char* e = getenv("TMX_HAPTICS_TELL"); return e && *e; }(); if (tells) return true; Lock l; return config.haptics == (int)Haptics::FULL; }
void sounds_heard(float from, float full) { sound_line.hearing = { from, full }; }
static void begins(Touch (*make)(const uint8_t*, size_t, uint32_t, float), int voice, const uint8_t* adpcm, uint32_t bytes, uint32_t loop, float hz, float left, float right, float mine, uint32_t who, float rate) {
    if (!adpcm || bytes < 16 || bytes > 4 << 20 || !(hz > 100 && hz < 200000)) return; if (!mine && std::max(std::fabs(left), std::fabs(right)) <= std::min(.004f, sound_line.hearing.from * .5f)) { sound_line.put({ SoundNews::ENDS, voice, 0, 0, 0, nullptr }); return; }      // too far away to come near while it lasts
    uint64_t key = (uint64_t)(uintptr_t)adpcm * 0x9E3779B97F4A7C15ull ^ bytes; for (uint32_t at : { 16u, bytes / 2 & ~15u, bytes - 16 }) { uint64_t x; memcpy(&x, adpcm + std::min(at, bytes - 16) + 4, 8); key = (key ^ x) * 0x100000001B3ull; }      // another level puts other sounds at the same place
    if (!known.count(key) && (kept += bytes) > 48u << 20) known.clear(), kept = bytes; auto& q = known[key]; if (!q) { q = std::make_shared<Raw>(); q->bytes.assign(adpcm, adpcm + bytes); q->loop = loop; q->rate = rate; q->make = make; }
    sound_line.put({ SoundNews::BEGINS, voice, left, right, hz, q, mine, who });
}
void sound_begins(int voice, const uint8_t* adpcm, uint32_t bytes, uint32_t loop, float hz, float left, float right, float mine, uint32_t who) { begins(touch_of, voice, adpcm, bytes, loop, hz, left, right, mine, who, hz); }
void sound_begins_mp3(int voice, const uint8_t* mp3, uint32_t bytes, bool round, float rate, float fast, float left, float right, float mine, uint32_t who) { begins(touch_of_mp3, voice, mp3, bytes, round ? 0 : ~0u, rate * fast, left, right, mine, who, rate); }
void sound_goes(int voice, float hz, float left, float right) { sound_line.put({ SoundNews::GOES, voice, left, right, hz, nullptr }); }
void sound_mine(int voice, float mine, uint32_t who) { sound_line.put({ SoundNews::MINE, voice, 0, 0, 0, nullptr, mine, who }); }
void sound_ends(int voice) { sound_line.put({ SoundNews::ENDS, voice, 0, 0, 0, nullptr }); }
}
