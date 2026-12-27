// AC-3 (Dolby Digital) decoder, written from ATSC A/52. Knows 48 kHz, one to five channels with or without LFE (not 1+1, two languages at once), bit stream version 8 or lower.
#pragma once
#include <tmx/ppu.h>

namespace tmx::rt {
struct Ac3 {
    enum Result { GOOD, SHORT, NO_SYNC, BAD_CRC, DAMAGED };
    enum Channel { LEFT, CENTRE, RIGHT, LEFT_BACK, RIGHT_BACK, LFE, CHANNELS };   // the order in the stream
    static constexpr u32 SAMPLES = 1536, BLOCK = 256;
    struct Info { u32 bytes, kbits; u8 fscod, frmsizecod, bsid, bsmod, acmod, cmixlev, surmixlev, dsurmod, lfe, dialnorm, copyright, original; } info{};
    float pcm[CHANNELS][SAMPLES];                                     // 1.0 = full scale
    float dither = 1.0f;                                              // 0 turns the noise in empty places off, for comparisons
    float cut = 1, boost = 1;                                         // how much of the stream's dynamic range control is followed, 0 to 1
    struct Use { u64 frames, coupled, short_blocks, reuse, dynrng, leak, skipped, summed; u64 bap[16]; } use{};   // what the streams contained, for the tests

    Result decode(const u8* data, u32 size);                          // one frame; anything but GOOD leaves silence in pcm
    void reset() { memset(delay, 0, sizeof delay); }                  // a new stream begins
    void stereo(float* left, float* right) const;                     // Lo/Ro down-mix of the frame, without LFE, scaled so that it cannot overflow (7.8.2)

private:
    friend struct Ac3Probe;                                           // the test
    struct Bits;
    void block(Bits& b, u32 k, struct State& s);
    void transform(u32 ch, const float* x, bool two, float* out);
    float delay[CHANNELS][BLOCK]{}; u32 noise = 1;
};
u16 ac3_crc(const u8* p, u32 n);
}
