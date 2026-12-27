// AC-3 decoder from ATSC A/52; section numbers in the comments are those of the standard.
#include "ac3.h"
#include "rt.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace tmx::rt {
// ---- tables
static const u16 kRate[19] = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640 };
static const s32 kSlowDecay[4] = { 0x0F, 0x11, 0x13, 0x15 }, kFastDecay[4] = { 0x3F, 0x53, 0x67, 0x7B }, kSlowGain[4] = { 0x540, 0x4D8, 0x478, 0x410 }, kKnee[4] = { 0x000, 0x700, 0x900, 0xB00 }, kFloor[8] = { 0x2F0, 0x2B0, 0x270, 0x230, 0x1F0, 0x170, 0x0F0, -0x800 };
static const s32 kThreshold[50] = {                                   // hth at 48 kHz (7.15)
    0x4D0, 0x4D0, 0x440, 0x400, 0x3E0, 0x3C0, 0x3B0, 0x3B0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x390, 0x390, 0x390, 0x380, 0x380, 0x370, 0x370, 0x360, 0x360, 0x350, 0x350, 0x340,
    0x340, 0x330, 0x320, 0x310, 0x300, 0x2F0, 0x2F0, 0x2F0, 0x2F0, 0x300, 0x310, 0x340, 0x390, 0x3E0, 0x420, 0x460, 0x490, 0x4A0, 0x460, 0x440, 0x440, 0x520, 0x800, 0x840, 0x840 };
static const u8 kBand[51] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 34, 37, 40, 43, 46, 49, 55, 61, 67, 73, 79, 85, 97, 109, 121, 133, 157, 181, 205, 229, 253 };
static const u8 kPointer[64] = { 0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15 };
static const u8 kWide[16] = { 0, 0, 0, 0, 0, 0, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16 };   // bits of the two's complement mantissas
static const u8 kRuns[64] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 1, 2, 1, 1, 2, 1, 1, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 8, 8, 11, 14, 19, 32 };   // how often the log-addition table (7.14) has 64, 63, ... 1
static const auto kLogAdd = [] { std::array<u8, 256> t{}; u32 at = 0; for (u32 i = 0; i < 64; i++) for (u32 n = 0; n < kRuns[i]; n++) t[at++] = (u8)(64 - i); return t; }();
static const auto kBandOf = [] { std::array<u8, 253> t{}; for (u32 b = 0; b < 50; b++) for (u32 i = kBand[b]; i < kBand[b + 1]; i++) t[i] = (u8)b; return t; }();
static const auto kScale = [] { std::array<float, 25> t{}; for (u32 i = 0; i < 25; i++) t[i] = std::ldexp(1.0f, -(int)i); return t; }();
struct Complex { float re, im; }; static const double PI = 3.14159265358979323846;
struct Waves {                                                        // window (Kaiser-Bessel, alpha 5) and rotations of the transforms (7.9.4)
    float window[256]; Complex turn512[128], turn256[64], fft[64];
    Waves() {
        auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 60; k++) { t *= x / 2 / k * (x / 2 / k); s += t; } return s; };
        double sum = 0, part[257]; for (int i = 0; i <= 256; i++) { double r = (i - 128) / 128.0; part[i] = sum += bessel(PI * 5 * std::sqrt(1 - r * r)); } for (int i = 0; i < 256; i++) window[i] = (float)std::sqrt(part[i] / sum);
        for (int k = 0; k < 128; k++) { double a = 2 * PI * (8 * k + 1) / 4096; turn512[k] = { (float)-std::cos(a), (float)-std::sin(a) }; }
        for (int k = 0; k < 64; k++) { double a = 2 * PI * (8 * k + 1) / 2048; turn256[k] = { (float)-std::cos(a), (float)-std::sin(a) }; a = 2 * PI * k / 128; fft[k] = { (float)std::cos(a), (float)std::sin(a) }; }
    }
};
static const Waves kWaves;

u16 ac3_crc(const u8* p, u32 n) { static const auto t = [] { std::array<u16, 256> t{}; for (u32 i = 0; i < 256; i++) { u32 c = i << 8; for (int k = 0; k < 8; k++) c = c & 0x8000 ? c << 1 ^ 0x8005 : c << 1; t[i] = (u16)c; } return t; }(); u32 c = 0; while (n--) c = (c << 8 ^ t[(c >> 8 ^ *p++) & 255]) & 0xFFFF; return (u16)c; }

// ---- reading the frame
struct Ac3::Bits {
    const u8* p; u32 end, at = 0; bool bad = false;                   // positions in bits; behind the end come zeros
    u32 get(u32 n) { if (at + n > end) { bad = true; at = end; return 0; } u32 x = 0; for (u32 i = at >> 3; i <= (at + n - 1) >> 3; i++) x = x << 8 | p[i]; at += n; return x >> (7 - ((at - 1) & 7)) & ((1u << n) - 1); }   // n: 1 to 16
    s32 sget(u32 n) { return (s32)(get(n) << (32 - n)) >> (32 - n); }
};
enum { CPL = 5, LOW = 6, SETS = 7, FULL = 5 };                        // sets of exponents: five channels, the coupling channel, LFE
struct State {                                                        // what a block keeps from the one before it, within a frame
    bool coupling, coupled[FULL], turned, phase[18], summed[4]; u32 bands, first, last, size[18]; float share[FULL][18]; u32 begin[SETS], end[SETS]; u8 exponent[SETS][256], bap[SETS][256]; float dynrng;
    s32 slow_decay, fast_decay, slow_gain, knee, floor, coarse, fine[SETS], fast_gain[SETS], fast_leak, slow_leak;
};

// Which quantiser each coefficient has, from its exponent and the masking curve (7.2.2)
static void allocate(State& s, u32 k) {
    u32 start = s.begin[k], end = s.end[k]; const u8* e = s.exponent[k]; u8* bap = s.bap[k]; bool none = !s.coarse; for (u32 i = 0; i < SETS; i++) none = none && !s.fine[i];
    if (none || start >= end) { memset(bap, 0, 256); return; }
    s32 psd[256], band[51], excite[50], mask[50]; u32 b0 = kBandOf[start], b1 = kBandOf[end - 1] + 1; for (u32 i = start; i < end; i++) psd[i] = 3072 - (e[i] << 7);
    for (u32 b = b0; b < b1; b++) { u32 i = std::max<u32>(start, kBand[b]), to = std::min<u32>(end, kBand[b + 1]); s32 x = psd[i++]; for (; i < to; i++) { s32 d = x - psd[i]; x = std::max(x, psd[i]) + kLogAdd[std::min(std::abs(d) >> 1, 255)]; } band[b] = x; }
    s32 fgain = s.fast_gain[k], fast, slow; u32 b;
    if (k == CPL) { b = b0; fast = (s.fast_leak << 8) + 768; slow = (s.slow_leak << 8) + 768; }
    else {
        band[b1] = 0; s32 low = 0; auto compensate = [&](u32 b) {      // more room where the bass falls off steeply; the last LFE band has no neighbour to compare with
            if (k == LOW && b == 6) return; s32 x = band[b], y = band[b + 1]; if (b < 7) { if (x + 256 == y) low = 384; else if (x > y) low = std::max(0, low - 64); } else if (b < 20) { if (x + 256 == y) low = 320; else if (x > y) low = std::max(0, low - 64); } else low = std::max(0, low - 128); };
        fast = slow = 0; for (b = 0; b < 2; b++) { compensate(b); excite[b] = band[b] - fgain - low; }
        for (bool more = true; b < 7 && more;) { compensate(b); fast = band[b] - fgain; slow = band[b] - s.slow_gain; excite[b] = fast - low; if (!(k == LOW && b == 6) && band[b] <= band[b + 1]) more = false; b++; }
        for (; b < std::min(b1, 22u); b++) { compensate(b); fast = std::max(fast - s.fast_decay, band[b] - fgain); slow = std::max(slow - s.slow_decay, band[b] - s.slow_gain); excite[b] = std::max(fast - low, slow); }
    }
    for (; b < b1; b++) { fast = std::max(fast - s.fast_decay, band[b] - fgain); slow = std::max(slow - s.slow_decay, band[b] - s.slow_gain); excite[b] = std::max(fast, slow); }
    for (b = b0; b < b1; b++) { if (band[b] < s.knee) excite[b] += (s.knee - band[b]) >> 2; mask[b] = std::max(excite[b], kThreshold[b]); }
    s32 snr = (((s.coarse - 15) << 4) + s.fine[k]) << 2;
    for (b = b0; b < b1; b++) { s32 x = (std::max(mask[b] - snr - s.floor, 0) & 0x1FE0) + s.floor; for (u32 i = std::max<u32>(start, kBand[b]), to = std::min<u32>(end, kBand[b + 1]); i < to; i++) bap[i] = kPointer[std::clamp((psd[i] - x) >> 5, 0, 63)]; }
}

// Exponents come as differences, three in seven bits, each for 1, 2 or 4 coefficients (7.1.3)
static bool exponents(u32 first, u32 groups, u32 repeat, u8* out, auto&& get) { s32 x = (s32)first; for (u32 g = 0; g < groups; g++) { u32 v = get(); if (v >= 125) return false; const u32 d[3] = { v / 25, v / 5 % 5, v % 5 }; for (u32 k : d) { x += (s32)k - 2; if (x < 0 || x > 24) return false; for (u32 i = 0; i < repeat; i++) *out++ = (u8)x; } } return true; }

// The channel modes (5.8.2.3): how many full channels there are, and where each belongs. A single one in the back stands here as the left one, block() gives it to the right one too. Mode 0, two languages at once, is not known
static const u8 kFull[8] = { 0, 1, 2, 3, 3, 4, 4, 5 }; static const u8 kPlace[8][FULL] = { {}, { Ac3::CENTRE }, { Ac3::LEFT, Ac3::RIGHT }, { Ac3::LEFT, Ac3::CENTRE, Ac3::RIGHT }, { Ac3::LEFT, Ac3::RIGHT, Ac3::LEFT_BACK }, { Ac3::LEFT, Ac3::CENTRE, Ac3::RIGHT, Ac3::LEFT_BACK },
    { Ac3::LEFT, Ac3::RIGHT, Ac3::LEFT_BACK, Ac3::RIGHT_BACK }, { Ac3::LEFT, Ac3::CENTRE, Ac3::RIGHT, Ac3::LEFT_BACK, Ac3::RIGHT_BACK } };
void Ac3::block(Bits& b, u32 k, State& s) {
    const u32 full = kFull[info.acmod]; bool two[FULL]{}, dithered[FULL]{}; for (u32 c = 0; c < full; c++) use.short_blocks += two[c] = b.get(1); for (u32 c = 0; c < full; c++) dithered[c] = b.get(1);
    if (b.get(1)) { s32 x = b.sget(8); s.dynrng = std::ldexp((float)(32 + (x & 31)) / 64, (x >> 5) + 1); float part = s.dynrng < 1 ? cut : boost; if (part != 1) s.dynrng = std::pow(s.dynrng, part); use.dynrng++; } else if (!k) s.dynrng = 1;   // (7.7.1.2)
    bool fresh[SETS]{};                                               // a new allocation is needed
    if (b.get(1)) {
        if ((s.coupling = b.get(1))) {
            for (u32 c = 0; c < full; c++) s.coupled[c] = b.get(1); s.turned = info.acmod == 2 && b.get(1); u32 from = b.get(4), to = b.get(4) + 3; if (from >= to) { b.bad = true; return; } s.first = from; s.last = to; s.bands = 0; s.begin[CPL] = 37 + 12 * from; s.end[CPL] = 37 + 12 * to;
            s.size[s.bands++] = 12; for (u32 i = from + 1; i < to; i++) if (b.get(1)) s.size[s.bands - 1] += 12; else s.size[s.bands++] = 12;
        } else { for (bool& x : s.coupled) x = false; }
        for (bool& x : fresh) x = true;
    } else if (!k) { b.bad = true; return; }
    use.coupled += s.coupling;
    bool shares = false; if (s.coupling) for (u32 c = 0; c < full; c++) if (s.coupled[c] && b.get(1)) { shares = true; u32 master = 3 * b.get(2); for (u32 i = 0; i < s.bands; i++) { u32 e = b.get(4), x = b.get(4); s.share[c][i] = std::ldexp(e == 15 ? (float)x / 16 : (float)(x + 16) / 32, 3 - (int)(e + master)); } }   // 7.4.3, with the factor 8 of 7.4.2
    if (s.turned && shares) for (u32 i = 0; i < s.bands; i++) s.phase[i] = b.get(1);      // the right channel's shared part upside down. Like the shares, the signs stay when the strategy comes again without new ones
    // two channels may be sent as their half sum and half difference, in up to four bands (7.5)
    const u32 sums = !s.coupling || s.first > 2 ? 4 : s.first ? 3 : 2; if (info.acmod == 2) { if (b.get(1)) { for (u32 i = 0; i < sums; i++) s.summed[i] = b.get(1); } else if (!k) { b.bad = true; return; } }
    // exponents
    u32 how[SETS]{}, wide[FULL]{}; if (s.coupling) how[CPL] = b.get(2); for (u32 c = 0; c < full; c++) how[c] = b.get(2); if (info.lfe) how[LOW] = b.get(1);
    for (u32 c = 0; c < full; c++) if (how[c]) { u32 end; if (s.coupled[c]) end = s.begin[CPL]; else { wide[c] = b.get(6); if (wide[c] > 60) { b.bad = true; return; } end = wide[c] * 3 + 73; } s.end[c] = end; }
    if (!k) { bool all = (!s.coupling || how[CPL]) && (!info.lfe || how[LOW]); for (u32 c = 0; c < full; c++) all &= how[c] != 0; if (!all) { b.bad = true; return; } }
    auto seven = [&] { return b.get(7); };
    if (how[CPL]) { u32 r = 1u << (how[CPL] - 1), first = b.get(4) << 1; if (!exponents(first, (s.end[CPL] - s.begin[CPL]) / (3 * r), r, s.exponent[CPL] + s.begin[CPL], seven)) { b.bad = true; return; } fresh[CPL] = true; }
    for (u32 c = 0; c < full; c++) if (how[c]) { u32 r = 1u << (how[c] - 1), first = b.get(4); s.exponent[c][0] = (u8)first; u8 e[256 + 12]; if (!exponents(first, (s.end[c] - 1 + 3 * (r - 1)) / (3 * r), r, e, seven)) { b.bad = true; return; } memcpy(s.exponent[c] + 1, e, s.end[c] - 1); b.get(2); fresh[c] = true; } else use.reuse++;
    if (how[LOW]) { u32 first = b.get(4); s.exponent[LOW][0] = (u8)first; if (!exponents(first, 2, 1, s.exponent[LOW] + 1, seven)) { b.bad = true; return; } fresh[LOW] = true; }
    for (u32 c = 0; c < full; c++) if (s.coupled[c] ? s.end[c] != s.begin[CPL] : false) { b.bad = true; return; }   // coupling moved without new exponents
    // parameters of the bit allocation
    auto all = [&] { for (bool& x : fresh) x = true; };
    if (b.get(1)) { s.slow_decay = kSlowDecay[b.get(2)]; s.fast_decay = kFastDecay[b.get(2)]; s.slow_gain = kSlowGain[b.get(2)]; s.knee = kKnee[b.get(2)]; s.floor = kFloor[b.get(3)]; all(); } else if (!k) { b.bad = true; return; }
    if (b.get(1)) { s.coarse = (s32)b.get(6); auto one = [&](u32 i) { s.fine[i] = (s32)b.get(4); s.fast_gain[i] = (s32)(b.get(3) + 1) * 128; }; if (s.coupling) one(CPL); else s.fine[CPL] = 0; for (u32 c = 0; c < full; c++) one(c); if (info.lfe) one(LOW); all(); } else if (!k) { b.bad = true; return; }
    if (s.coupling) { if (b.get(1)) { s.fast_leak = (s32)b.get(3); s.slow_leak = (s32)b.get(3); use.leak++; fresh[CPL] = true; } else if (!k) { b.bad = true; return; } }
    if (b.get(1)) for (u32 n = 0; n < full + (s.coupling ? 1u : 0u); n++) { u32 x = b.get(2); if (x == 3) { b.bad = true; return; } if (x == 1) stop("an AC-3 stream with changes to the bit allocation (7.2.2.6), which no movie of the game has"); }   // the movies always say "none"
    if (b.get(1)) { u32 n = b.get(9); use.skipped += n; b.at = std::min(b.at + n * 8, b.end); }
    if (b.bad) return;
    for (u32 i = 0; i < SETS; i++) if (fresh[i] && (i == CPL ? s.coupling : i == LOW ? info.lfe != 0 : i < full)) allocate(s, i);
    // mantissas (7.3): small ones are packed together across channels
    float x[SETS][256]{}; u32 left1 = 0, left2 = 0, left4 = 0, code1 = 0, code2 = 0, code4 = 0;
    auto unpack = [&](u32 i) {
        for (u32 n = s.begin[i]; n < s.end[i]; n++) {
            float v; u32 p = s.bap[i][n]; use.bap[p]++;
            switch (p) {
            case 0: continue;
            case 1: if (!left1) { code1 = b.get(5); left1 = 3; if (code1 >= 27) b.bad = true; } left1--; v = (float)((s32)(code1 / 9) * 2 - 2) / 3; code1 = code1 % 9 * 3; break;
            case 2: if (!left2) { code2 = b.get(7); left2 = 3; if (code2 >= 125) b.bad = true; } left2--; v = (float)((s32)(code2 / 25) * 2 - 4) / 5; code2 = code2 % 25 * 5; break;
            case 3: { u32 q = b.get(3); if (q == 7) b.bad = true; v = (float)((s32)q * 2 - 6) / 7; break; }
            case 4: if (!left4) { code4 = b.get(7); left4 = 2; if (code4 >= 121) b.bad = true; } left4--; v = (float)((s32)(code4 / 11) * 2 - 10) / 11; code4 = code4 % 11 * 11; break;
            case 5: { u32 q = b.get(4); if (q == 15) b.bad = true; v = (float)((s32)q * 2 - 14) / 15; break; }
            default: v = std::ldexp((float)b.sget(kWide[p]), 1 - (int)kWide[p]);
            }
            x[i][n] = v * kScale[s.exponent[i][n]];
        }
    };
    bool done = false; for (u32 c = 0; c < full; c++) { unpack(c); if (s.coupled[c] && !done) { unpack(CPL); done = true; } } if (info.lfe) unpack(LOW); if (b.bad) return;
    // noise where nothing was sent (7.3.4), and the coupled channels' upper part from the shared one (7.4)
    auto random = [&] { noise = noise * 1664525 + 1013904223; return (float)(s32)noise * (0.70710678f / 2147483648.0f) * dither; };
    for (u32 c = 0; c < full; c++) {
        if (dithered[c]) for (u32 n = 0; n < s.end[c]; n++) if (!s.bap[c][n]) x[c][n] = random() * kScale[s.exponent[c][n]];
        if (s.coupled[c]) for (u32 i = 0, n = s.begin[CPL]; i < s.bands; i++) for (u32 e = n + s.size[i]; n < e; n++) x[c][n] = (c == 1 && s.turned && s.phase[i] ? -1 : 1) * s.share[c][i] * (s.bap[CPL][n] || !dithered[c] ? x[CPL][n] : random() * kScale[s.exponent[CPL][n]]);
    }
    if (info.acmod == 2) { static const u32 from[5] = { 13, 25, 37, 61, 253 }; const u32 end = std::min(s.end[0], s.end[1]); for (u32 i = 0; i < sums; i++) if (s.summed[i]) { use.summed++; for (u32 n = from[i]; n < std::min(end, from[i + 1]); n++) { const float l = x[0][n], r = x[1][n]; x[0][n] = l + r; x[1][n] = l - r; } } }
    // one channel in the back: the same strength on two speakers. Each of the two has its own fading half, which may still be that of a frame with both
    const bool one_back = info.acmod == 4 || info.acmod == 5; bool sent[CHANNELS]{}; auto play = [&](u32 to, const float* from, bool shorts) { sent[to] = true; transform(to, from, shorts, pcm[to] + k * BLOCK); };
    for (u32 c = 0; c < full + info.lfe; c++) { const u32 i = c == full ? (u32)LOW : c, to = c == full ? (u32)LFE : kPlace[info.acmod][c]; const bool shorts = c != full && two[c], both = one_back && to == LEFT_BACK; for (u32 n = 0; n < 253; n++) x[i][n] *= s.dynrng; if (both) for (float& v : x[i]) v *= 0.70710678f; play(to, x[i], shorts); if (both) play(RIGHT_BACK, x[i], shorts); }
    // a channel that this frame does not have fades out once. Its last half stayed until a later frame had the channel again, and was heard there
    if (!k) { static const float none[256]{}; for (u32 c = 0; c < CHANNELS; c++) if (!sent[c]) play(c, none, false); }
}

// ---- back to samples (7.9.4)
static void fft(Complex* z, u32 n) {                                  // e^(+j...), n = 64 or 128, not scaled
    for (u32 i = 1, j = 0; i < n; i++) { u32 b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(z[i], z[j]); }
    for (u32 h = 1; h < n; h *= 2) for (u32 k = 0; k < h; k++) { Complex w = kWaves.fft[k * (64 / h)]; for (u32 i = k; i < n; i += 2 * h) { Complex a = z[i], t = z[i + h], u{ t.re * w.re - t.im * w.im, t.re * w.im + t.im * w.re }; z[i] = { a.re + u.re, a.im + u.im }; z[i + h] = { a.re - u.re, a.im - u.im }; } }
}
void Ac3::transform(u32 ch, const float* X, bool two, float* out) {
    const float* w = kWaves.window; float x[512]; auto times = [](Complex a, Complex b) { return Complex{ a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; };
    if (!two) {
        Complex z[128]; for (u32 k = 0; k < 128; k++) z[k] = times({ X[255 - 2 * k], X[2 * k] }, kWaves.turn512[k]); fft(z, 128); for (u32 n = 0; n < 128; n++) z[n] = times(z[n], kWaves.turn512[n]);
        for (u32 n = 0; n < 64; n++) {
            x[2 * n] = -z[64 + n].im * w[2 * n]; x[2 * n + 1] = z[63 - n].re * w[2 * n + 1]; x[128 + 2 * n] = -z[n].re * w[128 + 2 * n]; x[129 + 2 * n] = z[127 - n].im * w[129 + 2 * n];
            x[256 + 2 * n] = -z[64 + n].re * w[255 - 2 * n]; x[257 + 2 * n] = z[63 - n].im * w[254 - 2 * n]; x[384 + 2 * n] = z[n].im * w[127 - 2 * n]; x[385 + 2 * n] = -z[127 - n].re * w[126 - 2 * n];
        }
    } else {                                                          // two short ones, their coefficients interleaved
        Complex a[64], b[64]; for (u32 k = 0; k < 64; k++) { a[k] = times({ X[2 * (127 - 2 * k)], X[4 * k] }, kWaves.turn256[k]); b[k] = times({ X[2 * (127 - 2 * k) + 1], X[4 * k + 1] }, kWaves.turn256[k]); }
        fft(a, 64); fft(b, 64); for (u32 n = 0; n < 64; n++) { a[n] = times(a[n], kWaves.turn256[n]); b[n] = times(b[n], kWaves.turn256[n]); }
        for (u32 n = 0; n < 64; n++) {
            x[2 * n] = -a[n].im * w[2 * n]; x[2 * n + 1] = a[63 - n].re * w[2 * n + 1]; x[128 + 2 * n] = -a[n].re * w[128 + 2 * n]; x[129 + 2 * n] = a[63 - n].im * w[129 + 2 * n];
            x[256 + 2 * n] = -b[n].re * w[255 - 2 * n]; x[257 + 2 * n] = b[63 - n].im * w[254 - 2 * n]; x[384 + 2 * n] = b[n].im * w[127 - 2 * n]; x[385 + 2 * n] = -b[63 - n].re * w[126 - 2 * n];
        }
    }
    float* d = delay[ch]; for (u32 n = 0; n < BLOCK; n++) { out[n] = 2 * (x[n] + d[n]); d[n] = x[BLOCK + n]; }
}

// ---- a frame
Ac3::Result Ac3::decode(const u8* p, u32 size) {
    auto silence = [&](Result r) { memset(pcm, 0, sizeof pcm); reset(); return r; };
    if (size < 8) return silence(SHORT); if (p[0] != 0x0B || p[1] != 0x77) return silence(NO_SYNC);
    u32 fscod = p[4] >> 6, code = p[4] & 63; if (code > 37 || fscod == 3) return silence(NO_SYNC); u32 rate = kRate[code >> 1], bytes = fscod == 0 ? rate * 4 : fscod == 1 ? (rate * 96000 / 44100 + (code & 1)) * 2 : rate * 6;
    if (size < bytes) return silence(SHORT); u32 most = ((bytes >> 2) + (bytes >> 4)) << 1; if (ac3_crc(p + 2, most - 2) || ac3_crc(p + 2, bytes - 2)) return silence(BAD_CRC);   // over the first 5/8, and over all of it (7.10.1)
    Bits b{ p, bytes * 8 - 18 }; b.at = 40;                           // the frame ends with two flags and the second checksum
    info = {}; info.bytes = bytes; info.kbits = rate; info.fscod = (u8)fscod; info.frmsizecod = (u8)code; info.bsid = (u8)b.get(5); info.bsmod = (u8)b.get(3); info.acmod = (u8)b.get(3);
    if (info.acmod & 1 && info.acmod != 1) info.cmixlev = (u8)b.get(2); if (info.acmod & 4) info.surmixlev = (u8)b.get(2); if (info.acmod == 2) info.dsurmod = (u8)b.get(2); info.lfe = (u8)b.get(1);
    if (fscod || info.bsid > 8 || !info.acmod) stop("an AC-3 stream with sample rate code %u, version %u, channel mode %u, LFE %u: the decoder knows 48 kHz and every mode but two languages at once", fscod, info.bsid, info.acmod, info.lfe);
    info.dialnorm = (u8)b.get(5); if (b.get(1)) b.get(8); if (b.get(1)) b.get(8); if (b.get(1)) b.get(7); info.copyright = (u8)b.get(1); info.original = (u8)b.get(1);   // heavy compression, language and mixing level are not used
    if (b.get(1)) b.get(14); if (b.get(1)) b.get(14); if (b.get(1)) { u32 n = b.get(6) + 1; b.at += n * 8; }
    State s; memset(&s, 0, sizeof s); memset(pcm, 0, sizeof pcm); s.end[LOW] = 7; for (u32 k = 0; k < SAMPLES / BLOCK; k++) { block(b, k, s); if (b.bad) return silence(DAMAGED); }
    float gain = info.dialnorm ? std::pow(10.0f, (float)((int)info.dialnorm - 31) / 20) : 1.0f; if (gain != 1) for (auto& c : pcm) for (float& x : c) x *= gain;   // dialogue level (7.6), 0 is reserved and means 31
    use.frames++; return GOOD;
}
// Not made smaller by 1 / (1 + c + s), which would keep every sum below 1 (7.8.2): the samples are floats and the game turns them down itself. Measured on two recordings of a PS3: films are 0.55 to 0.65 times as loud as the game after
// them, here 0.12 with that factor and 0.29 without it. What is still missing is not known
void Ac3::stereo(float* left, float* right) const {
    static const float kCentre[4] = { 0.70710678f, 0.59460356f, 0.5f, 0.59460356f }, kBack[4] = { 0.70710678f, 0.5f, 0.0f, 0.5f };   // the reserved codes mean the middle value (5.4.2.4, 5.4.2.5)
    float c = kCentre[info.cmixlev], s = kBack[info.surmixlev], all = 1; for (u32 i = 0; i < SAMPLES; i++) { left[i] = all * (pcm[LEFT][i] + c * pcm[CENTRE][i] + s * pcm[LEFT_BACK][i]); right[i] = all * (pcm[RIGHT][i] + c * pcm[CENTRE][i] + s * pcm[RIGHT_BACK][i]); }
}
}
