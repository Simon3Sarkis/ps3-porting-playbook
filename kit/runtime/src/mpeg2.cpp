// See mpeg2.h. The numbers in brackets are clauses and tables of ISO/IEC 13818-2.
#include "mpeg2.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
namespace tmx::mpeg2 {
typedef uint8_t u8; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64;
namespace {
// ---- bits
struct Bits {
    const u8* d; size_t n, at = 0; bool over = false;                  // at: in bits
    u32 peek(u32 k) { u64 v = 0; size_t b = at >> 3; for (u32 i = 0; i < 5; i++) v = v << 8 | (b + i < n ? d[b + i] : 0); return k ? (u32)(v >> (40 - (at & 7) - k) & ((1ull << k) - 1)) : 0; }      // k <= 32
    void skip(u32 k) { at += k; if (at > n * 8) over = true; }
    u32 get(u32 k) { u32 v = peek(k); skip(k); return v; }
};
// ---- codes of different length, made from the tables as they are printed
struct Code { const char* bits; s16 value; };
struct Entry { s16 value; u8 length; };
template <u32 WIDE> struct Table {
    Entry e[1u << WIDE]{};
    template <size_t N> explicit Table(const Code (&c)[N]) { for (auto& x : c) add(x.bits, x.value); }
    void add(const char* bits, s16 value) { u32 v = 0, l = 0; for (; *bits; bits++) if (*bits != ' ') { v = v << 1 | (u32)(*bits - '0'); l++; } for (u32 i = 0; i < 1u << (WIDE - l); i++) { Entry& t = e[v << (WIDE - l) | i]; if (t.length) abort(); t = { value, (u8)l }; } }      // abort: two codes that begin alike, a slip of the pen in a table
    s32 read(Bits& b, bool& bad) const { const Entry& x = e[b.peek(WIDE)]; if (!x.length) { bad = true; return 0; } b.skip(x.length); return x.value; }
};
constexpr s16 ESCAPE = -1, END = -2;
const Table<11> kIncrement({ {"1",1},{"011",2},{"010",3},{"0011",4},{"0010",5},{"00011",6},{"00010",7},{"0000111",8},{"0000110",9},{"00001011",10},{"00001010",11},{"00001001",12},{"00001000",13},{"00000111",14},{"00000110",15},   // (B-1)
    {"0000010111",16},{"0000010110",17},{"0000010101",18},{"0000010100",19},{"0000010011",20},{"0000010010",21},{"00000100011",22},{"00000100010",23},{"00000100001",24},{"00000100000",25},{"00000011111",26},{"00000011110",27},{"00000011101",28},
    {"00000011100",29},{"00000011011",30},{"00000011010",31},{"00000011001",32},{"00000011000",33},{"00000001000",ESCAPE} });
enum : u32 { QUANT = 1, FORWARD = 2, BACKWARD = 4, CODED = 8, INTRA = 16 };
const Table<6> kTypeI({ {"1",INTRA},{"01",INTRA|QUANT} });                                                                                                   // (B-2, B-3, B-4)
const Table<6> kTypeP({ {"1",FORWARD|CODED},{"01",CODED},{"001",FORWARD},{"00011",INTRA},{"00010",FORWARD|CODED|QUANT},{"00001",CODED|QUANT},{"000001",INTRA|QUANT} });
const Table<6> kTypeB({ {"10",FORWARD|BACKWARD},{"11",FORWARD|BACKWARD|CODED},{"010",BACKWARD},{"011",BACKWARD|CODED},{"0010",FORWARD},{"0011",FORWARD|CODED},{"00011",INTRA},{"00010",FORWARD|BACKWARD|CODED|QUANT},{"000011",FORWARD|CODED|QUANT},{"000010",BACKWARD|CODED|QUANT},{"000001",INTRA|QUANT} });
const Table<9> kPattern({ {"111",60},{"1101",4},{"1100",8},{"1011",16},{"1010",32},{"10011",12},{"10010",48},{"10001",20},{"10000",40},{"01111",28},{"01110",44},{"01101",52},{"01100",56},{"01011",1},{"01010",61},{"01001",2},{"01000",62},   // (B-9)
    {"001111",24},{"001110",36},{"001101",3},{"001100",63},{"0010111",5},{"0010110",9},{"0010101",17},{"0010100",33},{"0010011",6},{"0010010",10},{"0010001",18},{"0010000",34},{"00011111",7},{"00011110",11},{"00011101",19},{"00011100",35},
    {"00011011",13},{"00011010",49},{"00011001",21},{"00011000",41},{"00010111",14},{"00010110",50},{"00010101",22},{"00010100",42},{"00010011",15},{"00010010",51},{"00010001",23},{"00010000",43},{"00001111",25},{"00001110",37},{"00001101",26},
    {"00001100",38},{"00001011",29},{"00001010",45},{"00001001",53},{"00001000",57},{"00000111",30},{"00000110",46},{"00000101",54},{"00000100",58},{"000000111",31},{"000000110",47},{"000000101",55},{"000000100",59},{"000000011",27},{"000000010",39},{"000000001",0} });
const Table<10> kMotion({ {"1",0},{"01",1},{"001",2},{"0001",3},{"000011",4},{"0000101",5},{"0000100",6},{"0000011",7},{"000001011",8},{"000001010",9},{"000001001",10},{"0000010001",11},{"0000010000",12},{"0000001111",13},{"0000001110",14},{"0000001101",15},{"0000001100",16} });      // (B-10), without the sign
const Table<9> kSizeY({ {"100",0},{"00",1},{"01",2},{"101",3},{"110",4},{"1110",5},{"11110",6},{"111110",7},{"1111110",8},{"11111110",9},{"111111110",10},{"111111111",11} });                                  // (B-12)
const Table<10> kSizeC({ {"00",0},{"01",1},{"10",2},{"110",3},{"1110",4},{"11110",5},{"111110",6},{"1111110",7},{"11111110",8},{"111111110",9},{"1111111110",10},{"1111111111",11} });                      // (B-13)
#define RL(run, level) (s16)((run) << 6 | (level))
#define LONG_CODES \
    {"0000000010110",RL(1,6)},{"0000000010101",RL(1,7)},{"0000000010100",RL(2,5)},{"0000000010011",RL(3,4)},{"0000000010010",RL(5,3)},{"0000000010001",RL(9,2)},{"0000000010000",RL(10,2)},{"0000000011111",RL(22,1)},{"0000000011110",RL(23,1)}, \
    {"0000000011101",RL(24,1)},{"0000000011100",RL(25,1)},{"0000000011011",RL(26,1)}, \
    {"00000000011111",RL(0,16)},{"00000000011110",RL(0,17)},{"00000000011101",RL(0,18)},{"00000000011100",RL(0,19)},{"00000000011011",RL(0,20)},{"00000000011010",RL(0,21)},{"00000000011001",RL(0,22)},{"00000000011000",RL(0,23)}, \
    {"00000000010111",RL(0,24)},{"00000000010110",RL(0,25)},{"00000000010101",RL(0,26)},{"00000000010100",RL(0,27)},{"00000000010011",RL(0,28)},{"00000000010010",RL(0,29)},{"00000000010001",RL(0,30)},{"00000000010000",RL(0,31)}, \
    {"000000000011000",RL(0,32)},{"000000000010111",RL(0,33)},{"000000000010110",RL(0,34)},{"000000000010101",RL(0,35)},{"000000000010100",RL(0,36)},{"000000000010011",RL(0,37)},{"000000000010010",RL(0,38)},{"000000000010001",RL(0,39)},{"000000000010000",RL(0,40)}, \
    {"000000000011111",RL(1,8)},{"000000000011110",RL(1,9)},{"000000000011101",RL(1,10)},{"000000000011100",RL(1,11)},{"000000000011011",RL(1,12)},{"000000000011010",RL(1,13)},{"000000000011001",RL(1,14)}, \
    {"0000000000010011",RL(1,15)},{"0000000000010010",RL(1,16)},{"0000000000010001",RL(1,17)},{"0000000000010000",RL(1,18)},{"0000000000010100",RL(6,3)},{"0000000000011010",RL(11,2)},{"0000000000011001",RL(12,2)},{"0000000000011000",RL(13,2)}, \
    {"0000000000010111",RL(14,2)},{"0000000000010110",RL(15,2)},{"0000000000010101",RL(16,2)},{"0000000000011111",RL(27,1)},{"0000000000011110",RL(28,1)},{"0000000000011101",RL(29,1)},{"0000000000011100",RL(30,1)},{"0000000000011011",RL(31,1)}, \
    {"000000011100",RL(3,3)},{"000000010010",RL(4,3)},{"000000011110",RL(6,2)},{"000000010101",RL(7,2)},{"000000010001",RL(8,2)},{"000000011111",RL(17,1)},{"000000011010",RL(18,1)},{"000000011001",RL(19,1)},{"000000010111",RL(20,1)},{"000000010110",RL(21,1)}
const Table<16> kZero({ LONG_CODES, {"10",END},{"11",RL(0,1)},{"011",RL(1,1)},{"0100",RL(0,2)},{"0101",RL(2,1)},{"00101",RL(0,3)},{"00111",RL(3,1)},{"00110",RL(4,1)},{"000110",RL(1,2)},{"000111",RL(5,1)},{"000101",RL(6,1)},{"000100",RL(7,1)},{"0000110",RL(0,4)},   // (B-14)
    {"0000100",RL(2,2)},{"0000111",RL(8,1)},{"0000101",RL(9,1)},{"000001",ESCAPE},{"00100110",RL(0,5)},{"00100001",RL(0,6)},{"00100101",RL(1,3)},{"00100100",RL(3,2)},{"00100111",RL(10,1)},{"00100011",RL(11,1)},{"00100010",RL(12,1)},{"00100000",RL(13,1)},
    {"0000001010",RL(0,7)},{"0000001100",RL(1,4)},{"0000001011",RL(2,3)},{"0000001111",RL(4,2)},{"0000001001",RL(5,2)},{"0000001110",RL(14,1)},{"0000001101",RL(15,1)},{"0000001000",RL(16,1)},
    {"000000011101",RL(0,8)},{"000000011000",RL(0,9)},{"000000010011",RL(0,10)},{"000000010000",RL(0,11)},{"000000011011",RL(1,5)},{"000000010100",RL(2,4)},{"0000000011010",RL(0,12)},{"0000000011001",RL(0,13)},{"0000000011000",RL(0,14)},{"0000000010111",RL(0,15)} });
const Table<16> kOne({ LONG_CODES, {"0110",END},{"10",RL(0,1)},{"010",RL(1,1)},{"110",RL(0,2)},{"00101",RL(2,1)},{"0111",RL(0,3)},{"00111",RL(3,1)},{"000110",RL(4,1)},{"00110",RL(1,2)},{"000111",RL(5,1)},{"0000110",RL(6,1)},{"0000100",RL(7,1)},{"11100",RL(0,4)},   // (B-15)
    {"0000111",RL(2,2)},{"0000101",RL(8,1)},{"1111000",RL(9,1)},{"000001",ESCAPE},{"11101",RL(0,5)},{"000101",RL(0,6)},{"1111001",RL(1,3)},{"00100110",RL(3,2)},{"1111010",RL(10,1)},{"00100001",RL(11,1)},{"00100101",RL(12,1)},{"00100100",RL(13,1)},{"000100",RL(0,7)},
    {"00100111",RL(1,4)},{"11111100",RL(2,3)},{"11111101",RL(4,2)},{"000000100",RL(5,2)},{"000000101",RL(14,1)},{"000000111",RL(15,1)},{"0000001101",RL(16,1)},{"1111011",RL(0,8)},{"1111100",RL(0,9)},{"00100011",RL(0,10)},{"00100010",RL(0,11)},{"00100000",RL(1,5)},
    {"0000001100",RL(2,4)},{"11111010",RL(0,12)},{"11111011",RL(0,13)},{"11111110",RL(0,14)},{"11111111",RL(0,15)} });
const u8 kZigzag[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };      // (7.3)
const u8 kAlternate[64] = { 0,8,16,24,1,9,2,10,17,25,32,40,48,56,57,49,41,33,26,18,3,11,4,12,19,27,34,42,50,58,35,43,51,59,20,28,5,13,6,14,21,29,36,44,52,60,37,45,53,61,22,30,7,15,23,31,38,46,54,62,39,47,55,63 };
const u8 kIntraMatrix[64] = { 8,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83 };      // (6.3.11)
const u8 kUneven[32] = { 0,1,2,3,4,5,6,7,8,10,12,14,16,18,20,22,24,28,32,36,40,44,48,52,56,64,72,80,88,96,104,112 };                      // (7-6)
// ---- the transform (Annex A), in floats: exact enough that rounding is all that is left
struct Wave { float c[8][8]; Wave() { for (int k = 0; k < 8; k++) for (int x = 0; x < 8; x++) c[k][x] = (float)((k ? 0.5 : std::sqrt(0.125)) * std::cos((2 * x + 1) * k * 3.14159265358979323846 / 16)); } }; const Wave kWave;
void transform(const s16* f, u32 rows /* bit k: row k is not empty */, s16* out) {
    alignas(32) float t[8][8], r[8][8]{};
    for (int i = 0; i < 8; i++) if (rows >> i & 1) { float* a = t[i]; for (int x = 0; x < 8; x++) a[x] = 0; for (int k = 0; k < 8; k++) if (const float v = f[i * 8 + k]; v != 0) for (int x = 0; x < 8; x++) a[x] += v * kWave.c[k][x]; }
    for (int i = 0; i < 8; i++) if (rows >> i & 1) for (int y = 0; y < 8; y++) { const float v = kWave.c[i][y]; for (int x = 0; x < 8; x++) r[y][x] += v * t[i][x]; }
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) out[y * 8 + x] = (s16)std::floor(r[y][x] + 0.5f);
}
inline u8 clip(s32 v) { return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }
// A block of w x h, moved by half samples (7.6.4). mean: the second of two predictions. What a damaged stream asks for outside of the picture is taken from its edge
void move(u8* to, u32 to_stride, const u8* from, u32 stride, s32 wide, s32 high, s32 x, s32 y, s32 vx, s32 vy, int w, int h, bool mean) {
    const s32 sx = x + (vx >> 1), sy = y + (vy >> 1); const int hx = vx & 1, hy = vy & 1; u8 edge[17 * 17]; const u8* s = from + (ptrdiff_t)sy * stride + sx; u32 step = stride;
    if (sx < 0 || sy < 0 || sx + w + hx > wide || sy + h + hy > high) { for (int j = 0; j <= h; j++) for (int i = 0; i <= w; i++) edge[j * 17 + i] = from[(size_t)std::clamp(sy + j, 0, high - 1) * stride + std::clamp(sx + i, 0, wide - 1)]; s = edge; step = 17; }
    for (int j = 0; j < h; j++, s += step, to += to_stride) {
        u8 p[16]; const u8* n = s + step;
        if (!hx && !hy) memcpy(p, s, w); else if (!hy) for (int i = 0; i < w; i++) p[i] = (u8)((s[i] + s[i + 1] + 1) >> 1); else if (!hx) for (int i = 0; i < w; i++) p[i] = (u8)((s[i] + n[i] + 1) >> 1); else for (int i = 0; i < w; i++) p[i] = (u8)((s[i] + s[i + 1] + n[i] + n[i + 1] + 2) >> 2);
        if (mean) for (int i = 0; i < w; i++) to[i] = (u8)(to[i] + p[i] + 1 >> 1); else memcpy(to, p, w);
    }
}
}
struct Decoder::Inner {
    typedef std::shared_ptr<Frame> Ref;
    Info seq; bool sequence = false, extended = false, second = false /* the second field of `now` comes */; u32 mbw = 0, mbh = 0; u8 intra[64], other[64];
    Ref before, after, now; bool now_is_reference = false, held = false /* `after` was not given out yet */; std::vector<Ref>* out = nullptr; bool bad = false;
    // the picture
    Info pic; u32 fcode[2][2]{}, dc_precision = 0, structure = 3; bool picture = false, one_way = false /* frame_pred_frame_dct */, hidden = false /* concealment vectors */, uneven = false, table_one = false, alternate = false;
    // the slice
    s32 dc[3]{}, pmv[2][2][2]{}; u32 scale = 0; u32 mb_flags = 0;

    void matrix(Bits& b, u8* to) { for (int i = 0; i < 64; i++) to[kZigzag[i]] = (u8)b.get(8); }
    void give(const Ref& f) { if (f && out) out->push_back(f); }
    void begin_picture(int64_t tag) {
        const bool pair = second && now && structure != 3 && now->info.structure != 3 && now->info.structure != structure && now_is_reference == (pic.type != 3); second = false;
        if (pair) { now->info.second_type = pic.type; now->info.second_vbv_delay = pic.vbv_delay; return; }      // the other field of the same picture; often a P after an I
        finish(); now = std::make_shared<Frame>(); now->tag = tag; for (int k = 0; k < 3; k++) { now->stride[k] = mbw * (k ? 8 : 16); now->lines[k] = mbh * (k ? 8 : 16); now->plane[k].assign((size_t)now->stride[k] * now->lines[k], k ? 128 : 16); }
        now->info = pic; now_is_reference = pic.type != 3; second = structure != 3;
        if (now_is_reference) { if (held) give(after); held = false; before = after; after = now; if (!before) before = now; }
        fresh = true;
    }
    bool fresh = false;
    void finish() { if (!now || !fresh) return; fresh = false; if (!now_is_reference) give(now); else if (seq.low_delay) give(now); else held = true; }      // a B picture is shown at once, another one when the next of its kind comes
    // ---- vectors (7.6.3)
    void vector(Bits& b, int r, int s, bool field, bool dual, s32* v, s32* extra) {
        for (int t = 0; t < 2; t++) {
            const u32 code = fcode[s][t]; const s32 f = 1 << (code - 1); s32 d = kMotion.read(b, bad); if (d) { const bool minus = b.get(1); if (f != 1) d = (d - 1) * f + (s32)b.get(code - 1) + 1; if (minus) d = -d; }
            if (dual) extra[t] = b.get(1) ? (b.get(1) ? -1 : 1) : 0;
            const bool half = field && t && structure == 3; s32 p = pmv[r][s][t]; if (half) p >>= 1; p += d; if (p < -16 * f) p += 32 * f; if (p > 16 * f - 1) p -= 32 * f; pmv[r][s][t] = half ? p * 2 : p; v[t] = p;
        }
    }
    // One prediction for the macroblock at mx, my. lines: 3 whole lines, 1 top field, 2 bottom field, both of the place to write and (from) of the place to read
    void part(const Frame& f, u32 to_field, u32 from_field, u32 mx, u32 my, int top, int h, const s32* v, bool mean) {
        for (int k = 0; k < 3; k++) {
            const int c = k ? 2 : 1, w = 16 / c; const bool field = to_field != 3; const u32 st = now->stride[k], mul = field ? 2 : 1; const s32 y = (s32)(my * (field && structure == 3 ? 8 : 16) + top) / c, x = (s32)mx * w;
            u8* to = &now->plane[k][0] + (to_field == 2 ? st : 0) + (size_t)y * st * mul + x; const u8* from = f.plane[k].data() + (from_field == 2 ? st : 0); const s32 vx = k ? v[0] / 2 : v[0], vy = k ? v[1] / 2 : v[1];
            move(to, st * mul, from, st * mul, (s32)st, (s32)(f.lines[k] / mul), x, y, vx, vy, w, h / c, mean);
        }
    }
    const Frame& field_of(int s, u32 field) const {                    // the second field of a P picture may look at the first one, which lies in the same frame
        if (s) return *after; if (!now_is_reference) return *before; return structure != 3 && !second && field != structure ? *now : *before;
    }
    enum Way { BY_FIELD = 1, BY_FRAME = 2, HALVES = 2, DUAL = 3 };
    s32 v[2][2][2]{}, extra[2]{}; u32 pick[2][2]{};
    void read_vectors(Bits& b, int s, u32 way) {
        const bool frame = structure == 3; const int count = way == (frame ? (u32)BY_FIELD : (u32)HALVES) ? 2 : 1; const bool field = !frame || way != BY_FRAME, dual = way == DUAL;
        for (int r = 0; r < count; r++) { if (field && !dual) pick[r][s] = b.get(1) + 1; vector(b, r, s, field, dual, v[r][s], extra); }
        if (count == 1) for (int t = 0; t < 2; t++) pmv[1][s][t] = pmv[0][s][t];
    }
    void predict(u32 flags, u32 way, u32 mx, u32 my) {
        const bool frame = structure == 3; bool mean = false;
        for (int s = 0; s < 2; s++) {
            if (!(flags & (s ? BACKWARD : FORWARD))) continue;
            if (frame && way == BY_FRAME) part(s ? *after : *before, 3, 3, mx, my, 0, 16, v[0][s], mean);
            else if (frame && way == BY_FIELD) for (u32 r = 0; r < 2; r++) part(s ? *after : *before, r + 1, pick[r][s], mx, my, 0, 8, v[r][s], mean);
            else if (!frame && way == BY_FIELD) part(field_of(s, pick[0][s]), structure, pick[0][s], mx, my, 0, 16, v[0][s], mean);
            else if (!frame && way == HALVES) for (u32 r = 0; r < 2; r++) part(field_of(s, pick[r][s]), structure, pick[r][s], mx, my, (int)r * 8, 8, v[r][s], mean);
            else if (way == DUAL) {                                    // the same field, and the other one with a vector derived from this one (7.6.3.6)
                const s32 *a = v[0][s]; auto other = [&](s32 m, s32 e, s32* o) { o[0] = (a[0] * m + (a[0] > 0) >> 1) + extra[0]; o[1] = (a[1] * m + (a[1] > 0) >> 1) + extra[1] + e; }; s32 o[2];
                if (frame) for (u32 r = 0; r < 2; r++) { part(*before, r + 1, r + 1, mx, my, 0, 8, a, false); other((pic.top_first ? 1 : 3) ^ (r ? 2 : 0), r ? 1 : -1, o); part(*before, r + 1, 2 - r, mx, my, 0, 8, o, true); }
                else { part(field_of(0, structure), structure, structure, mx, my, 0, 16, a, false); other(1, structure == 1 ? -1 : 1, o); part(field_of(0, 3 - structure), structure, 3 - structure, mx, my, 0, 16, o, true); }
            }
            mean = true;
        }
    }
    // ---- a block (7.2 to 7.5)
    void block(Bits& b, int n, bool is_intra, bool fields, u32 mx, u32 my) {
        alignas(32) s16 f[64]{}; s16 o[64]; const int k = n < 4 ? 0 : n - 3; int i = 0; s32 sum = 0; u32 rows = 0; const u8* scan = alternate ? kAlternate : kZigzag; const u8* w = is_intra ? intra : other;
        auto put = [&](int at, s32 x) { x = std::clamp(x, -2048, 2047); f[at] = (s16)x; sum += x; rows |= 1u << (at >> 3); };
        if (is_intra) { const s32 size = k ? kSizeC.read(b, bad) : kSizeY.read(b, bad); s32 d = 0; if (size) { d = (s32)b.get((u32)size); if (d < 1 << (size - 1)) d -= (1 << size) - 1; } dc[k] += d; put(0, dc[k] * (8 >> dc_precision)); i = 1; }
        const auto& t = is_intra && table_one ? kOne : kZero;
        for (bool first = !is_intra;; first = false) {
            s32 run, level;
            if (first && b.peek(1)) { b.skip(1); run = 0; level = b.get(1) ? -1 : 1; }
            else { const s32 x = t.read(b, bad); if (bad || x == END) break; if (x == ESCAPE) { run = (s32)b.get(6); level = (s32)b.get(12); if (level >= 2048) level -= 4096; if (!level) { bad = true; break; } } else { run = x >> 6; level = x & 63; if (b.get(1)) level = -level; } }
            i += run; if (i > 63) { bad = true; break; } const int at = scan[i++]; put(at, is_intra ? level * w[at] * (s32)scale / 16 : (2 * level + (level > 0 ? 1 : -1)) * w[at] * (s32)scale / 32);
        }
        if (bad) return; if (!(sum & 1)) { f[63] ^= 1; rows |= 128; } transform(f, rows, o);
        const u32 st = now->stride[k]; const bool apart = structure == 3 && fields && !k; u32 step = st * (structure != 3 || apart ? 2 : 1); const u32 x = mx * (k ? 8 : 16) + (k ? 0 : (n & 1) * 8), line = structure != 3 ? 2 : 1;
        size_t at = (size_t)my * (k ? 8 : 16) * line * st + x + (structure == 2 ? st : 0); if (!k && n >= 2) at += apart ? st : (size_t)8 * step; u8* p = &now->plane[k][at];
        for (int y = 0; y < 8; y++, p += step) for (int c = 0; c < 8; c++) p[c] = clip(is_intra ? o[y * 8 + c] : p[c] + o[y * 8 + c]);
    }
    void no_dc() { dc[0] = dc[1] = dc[2] = 1 << (7 + dc_precision); }
    void still(u32 mx, u32 my) { for (auto& x : v) for (auto& y : x) y[0] = y[1] = 0; pick[0][0] = structure; predict(FORWARD, structure == 3 ? BY_FRAME : BY_FIELD, mx, my); }      // nothing moves
    void slice(Bits& b, u32 row) {
        if (seq.height > 2800) row += b.get(3) << 7; const u32 rows = structure == 3 ? mbh : mbh / 2; if (row >= rows) { bad = true; return; }
        auto set = [&](u32 q) { scale = uneven ? kUneven[q] : q * 2; if (!q) bad = true; }; set(b.get(5)); if (b.peek(1)) { b.skip(9); while (b.peek(1) && !b.over) b.skip(9); } b.skip(1);
        no_dc(); memset(pmv, 0, sizeof pmv); u32 mx = 0; bool start = true; u32 flags = 0; const bool frame = structure == 3;
        while (!bad) {
            u32 step = 0; for (;;) { const s32 x = kIncrement.read(b, bad); if (bad || b.over) { bad = true; return; } if (x != ESCAPE) { step += (u32)x; break; } step += 33; }
            if (start) mx = step - 1; else {
                if (mx + step >= mbw + 1) { bad = true; return; }
                for (u32 k = 1; k < step; k++) {                       // left out (7.6.6)
                    mx++; no_dc(); if (pic.type == 1) { bad = true; return; } if (pic.type == 2) { memset(pmv, 0, sizeof pmv); still(mx, my_(row)); }
                    else { if (flags & INTRA) { bad = true; return; } for (int s = 0; s < 2; s++) { v[0][s][0] = pmv[0][s][0]; v[0][s][1] = pmv[0][s][1]; pick[0][s] = structure; } predict(flags, frame ? BY_FRAME : BY_FIELD, mx, row); }
                }
                mx++;
            }
            if (mx >= mbw) { bad = true; return; } start = false;
            flags = (u32)(pic.type == 1 ? kTypeI : pic.type == 2 ? kTypeP : kTypeB).read(b, bad); if (bad) return; const bool is_intra = flags & INTRA; u32 way = frame ? BY_FRAME : BY_FIELD; bool fields = false;
            if (flags & (FORWARD | BACKWARD) && !(frame && one_way)) { way = b.get(2); if (!way) { bad = true; return; } } if (frame && !one_way && flags & (INTRA | CODED)) fields = b.get(1); if (flags & QUANT) set(b.get(5));
            if (flags & FORWARD || is_intra && hidden) read_vectors(b, 0, is_intra ? (frame ? BY_FRAME : BY_FIELD) : way); if (flags & BACKWARD) read_vectors(b, 1, way);
            if (is_intra) { if (hidden) b.skip(1); else memset(pmv, 0, sizeof pmv); } else {
                no_dc(); if (pic.type == 2 && !(flags & FORWARD)) { memset(pmv, 0, sizeof pmv); still(mx, row); } else predict(flags, way, mx, row);
            }
            u32 pattern = is_intra ? 63 : flags & CODED ? (u32)kPattern.read(b, bad) : 0;
            for (int n = 0; n < 6 && !bad; n++) if (pattern >> (5 - n) & 1) block(b, n, is_intra, fields, mx, row);
            if (b.over) bad = true; if (!b.peek(23)) return;
        }
    }
    static u32 my_(u32 row) { return row; }
    // ---- headers (6.2)
    void size_changed() { const u32 w = seq.width + 15u >> 4, h = seq.progressive_sequence ? seq.height + 15u >> 4 : (seq.height + 31u >> 5) * 2; if (w != mbw || h != mbh) { if (mbw) { finish(); if (held) give(after); held = false; before = after = now = nullptr; second = false; } mbw = w; mbh = h; } }
    void no_sequence(bool& ok) { sequence = extended = picture = ok = false; }      // nothing counts until a new sequence header: another extension would make the size grow, and pictures went on with the old planes
    bool feed(const u8* d, size_t n, int64_t tag) {
        bool ok = true; size_t at = 0; auto next = [&](size_t from) { for (size_t i = from; i + 3 < n; i++) if (d[i + 2] > 1) i += 2; else if (!d[i] && !d[i + 1] && d[i + 2] == 1) return i; return n; };
        for (at = next(0); at < n;) {
            const u8 code = d[at + 3]; const size_t end = next(at + 4); Bits b{ d + at + 4, end - at - 4 }; at = end;
            if (code == 0xB3) {
                seq.width = (uint16_t)b.get(12); seq.height = (uint16_t)b.get(12); seq.aspect = (u8)b.get(4); seq.rate = (u8)b.get(4); b.skip(18 + 1 + 10 + 1); memcpy(intra, kIntraMatrix, 64); memset(other, 16, 64); if (b.get(1)) matrix(b, intra); if (b.get(1)) matrix(b, other);
                sequence = seq.width && seq.height; extended = false; picture = false;
            } else if (code == 0xB5) switch (b.get(4)) {
                case 1: { b.skip(8); seq.progressive_sequence = b.get(1); if (b.get(2) != 1) { no_sequence(ok); break; } seq.width |= (uint16_t)(b.get(2) << 12); seq.height |= (uint16_t)(b.get(2) << 12); b.skip(12 + 1 + 8); seq.low_delay = b.get(1); if (seq.width > 1920 || seq.height > 1088) { no_sequence(ok); break; } /* video.cpp shows nothing larger, and a picture of the 14 bits each way would take 400 MB */ if (sequence) { extended = true; size_changed(); } } break;
                case 2: seq.video_format = (u8)b.get(3); if ((seq.colours = b.get(1))) { seq.primaries = (u8)b.get(8); seq.transfer = (u8)b.get(8); seq.matrix = (u8)b.get(8); } break;
                case 3: if (b.get(1)) matrix(b, intra); if (b.get(1)) matrix(b, other); break;
                case 8: if (picture) {
                    for (auto& s : fcode) for (auto& t : s) t = b.get(4); dc_precision = b.get(2); structure = b.get(2); pic.top_first = b.get(1); one_way = b.get(1); hidden = b.get(1); uneven = b.get(1); table_one = b.get(1); alternate = b.get(1); pic.repeat_first = b.get(1); b.skip(1); pic.progressive = b.get(1); pic.structure = (u8)structure;
                    for (int s = 0; s < 2; s++) for (int t = 0; t < 2; t++) if (fcode[s][t] == 0 || fcode[s][t] > 9 && (s ? pic.type == 3 : pic.type != 1 || hidden)) { fcode[s][t] = 1; ok = false; } else if (fcode[s][t] > 9) fcode[s][t] = 1;
                    const bool can = extended && structure && (pic.type == 1 || (pic.type == 2 ? after != nullptr : before && after && (before != after || seq.closed)));      // B pictures at the head of a closed group look only at the picture behind them
                    if (!can) { picture = false; ok = false; break; } begin_picture(tag);
                } break;
            } else if (code == 0xB8) { seq.time_code = b.get(25); seq.closed = b.get(1); seq.broken = b.get(1); }
            else if (code == 0) { const Info s = seq; pic = s; pic.time_reference = (uint16_t)b.get(10); pic.type = (u8)b.get(3); pic.vbv_delay = (uint16_t)b.get(16); picture = extended && pic.type >= 1 && pic.type <= 3; structure = 3; if (!picture) ok = false; }
            else if (code >= 1 && code <= 0xAF) { if (!picture || !now) { ok = false; continue; } bad = false; slice(b, code - 1u); ok &= !bad; }
            else if (code == 0xB7) { finish(); if (held) give(after); held = second = false; }      // a field that stayed alone waits for no other: the next one went into a frame that was already given out
        }
        if (now && !(second && structure != 3)) finish(); return ok;
    }
};
Decoder::Decoder() : in(std::make_unique<Inner>()) {}
Decoder::~Decoder() = default;
bool Decoder::feed(const uint8_t* d, size_t n, int64_t tag, std::vector<std::shared_ptr<Frame>>& out) { in->out = &out; const bool ok = in->feed(d, n, tag); in->out = nullptr; return ok; }
void Decoder::drain(std::vector<std::shared_ptr<Frame>>& out) { in->out = &out; in->finish(); if (in->held) in->give(in->after); in->held = in->second = false; in->out = nullptr; }
void Decoder::reset() { in = std::make_unique<Inner>(); }
}
