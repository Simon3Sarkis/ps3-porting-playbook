// MPEG-2 pictures (ISO/IEC 13818-2), for games whose films are plain .m2v streams. Written from the standard: tables B.1 to B.4, B.9, B.10, B.12 to B.15 and sections 6 and 7. No Windows, no library: the same on Windows and Linux.
// Known: whole progressive pictures (frame pictures with frame prediction and frame DCT), 4:2:0, both coefficient tables, both scans, own matrices, 8 to 11 bits of DC. Fields, 4:2:2 and concealment vectors are refused with their name.
// decode() takes one access unit (headers and one picture) and gives pictures in the order in which they are shown; end() gives the last one.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <emmintrin.h>

namespace mpeg2 {
using u8 = uint8_t; using s16 = int16_t; using u32 = uint32_t; using s32 = int32_t; using u64 = uint64_t;
struct Frame { u32 width = 0, height = 0, wide = 0, rows = 0; std::vector<u8> y, u, v; u64 tag = 0; char kind = 0; };   // wide, rows: in whole blocks of 16; the planes have that size, chroma half of it

// ---- the tables of the standard, as they are printed
struct Code { const char* bits; int a, b = 0; };
inline constexpr int END = 64, ESCAPE = 65;
inline const std::vector<Code>& increments() { static const std::vector<Code> t = {
    {"1",1},{"011",2},{"010",3},{"0011",4},{"0010",5},{"00011",6},{"00010",7},{"0000111",8},{"0000110",9},{"00001011",10},{"00001010",11},{"00001001",12},{"00001000",13},{"00000111",14},{"00000110",15},{"0000010111",16},{"0000010110",17},{"0000010101",18},{"0000010100",19},
    {"0000010011",20},{"0000010010",21},{"00000100011",22},{"00000100010",23},{"00000100001",24},{"00000100000",25},{"00000011111",26},{"00000011110",27},{"00000011101",28},{"00000011100",29},{"00000011011",30},{"00000011010",31},{"00000011001",32},{"00000011000",33},{"00000001000",ESCAPE} }; return t; }
enum : int { QUANT = 1, FORWARD = 2, BACKWARD = 4, PATTERN = 8, INTRA = 16 };
inline const std::vector<Code>& kinds(char picture) {
    static const std::vector<Code> i = { {"1",INTRA},{"01",INTRA|QUANT} }, p = { {"1",FORWARD|PATTERN},{"01",PATTERN},{"001",FORWARD},{"00011",INTRA},{"00010",FORWARD|PATTERN|QUANT},{"00001",PATTERN|QUANT},{"000001",INTRA|QUANT} },
        b = { {"10",FORWARD|BACKWARD},{"11",FORWARD|BACKWARD|PATTERN},{"010",BACKWARD},{"011",BACKWARD|PATTERN},{"0010",FORWARD},{"0011",FORWARD|PATTERN},{"00011",INTRA},{"00010",FORWARD|BACKWARD|PATTERN|QUANT},{"000011",FORWARD|PATTERN|QUANT},{"000010",BACKWARD|PATTERN|QUANT},{"000001",INTRA|QUANT} };
    return picture == 'I' ? i : picture == 'P' ? p : b;
}
inline const std::vector<Code>& patterns() { static const std::vector<Code> t = {
    {"111",60},{"1101",4},{"1100",8},{"1011",16},{"1010",32},{"10011",12},{"10010",48},{"10001",20},{"10000",40},{"01111",28},{"01110",44},{"01101",52},{"01100",56},{"01011",1},{"01010",61},{"01001",2},{"01000",62},{"001111",24},{"001110",36},{"001101",3},{"001100",63},
    {"0010111",5},{"0010110",9},{"0010101",17},{"0010100",33},{"0010011",6},{"0010010",10},{"0010001",18},{"0010000",34},{"00011111",7},{"00011110",11},{"00011101",19},{"00011100",35},{"00011011",13},{"00011010",49},{"00011001",21},{"00011000",41},{"00010111",14},{"00010110",50},{"00010101",22},{"00010100",42},
    {"00010011",15},{"00010010",51},{"00010001",23},{"00010000",43},{"00001111",25},{"00001110",37},{"00001101",26},{"00001100",38},{"00001011",29},{"00001010",45},{"00001001",53},{"00001000",57},{"00000111",30},{"00000110",46},{"00000101",54},{"00000100",58},
    {"000000111",31},{"000000110",47},{"000000101",55},{"000000100",59},{"000000011",27},{"000000010",39},{"000000001",0} }; return t; }
inline const std::vector<Code>& ways() { static const std::vector<Code> t = { {"1",0},{"01",1},{"001",2},{"0001",3},{"000011",4},{"0000101",5},{"0000100",6},{"0000011",7},{"000001011",8},{"000001010",9},{"000001001",10},{"0000010001",11},{"0000010000",12},{"0000001111",13},{"0000001110",14},{"0000001101",15},{"0000001100",16} }; return t; }      // without the sign that follows
inline const std::vector<Code>& dc_sizes(bool chroma) {
    static const std::vector<Code> l = { {"100",0},{"00",1},{"01",2},{"101",3},{"110",4},{"1110",5},{"11110",6},{"111110",7},{"1111110",8},{"11111110",9},{"111111110",10},{"111111111",11} },
        c = { {"00",0},{"01",1},{"10",2},{"110",3},{"1110",4},{"11110",5},{"111110",6},{"1111110",7},{"11111110",8},{"111111110",9},{"1111111110",10},{"1111111111",11} }; return chroma ? c : l;
}
// Run and level, without the sign. The longer codes are the same in both tables
inline std::vector<Code> coefficients(bool second) {
    std::vector<Code> t = {
        {"0000000011010",0,12},{"0000000011001",0,13},{"0000000011000",0,14},{"0000000010111",0,15} }; if (second) t.clear();
    static const std::vector<Code> one = { {"10",END,0},{"011",1,1},{"0100",0,2},{"0101",2,1},{"00101",0,3},{"00111",3,1},{"00110",4,1},{"000110",1,2},{"000111",5,1},{"000101",6,1},{"000100",7,1},{"0000110",0,4},{"0000100",2,2},{"0000111",8,1},{"0000101",9,1},
        {"00100110",0,5},{"00100001",0,6},{"00100101",1,3},{"00100100",3,2},{"00100111",10,1},{"00100011",11,1},{"00100010",12,1},{"00100000",13,1},{"0000001010",0,7},{"0000001100",1,4},{"0000001011",2,3},{"0000001111",4,2},{"0000001001",5,2},{"0000001110",14,1},{"0000001101",15,1},{"0000001000",16,1},
        {"000000011101",0,8},{"000000011000",0,9},{"000000010011",0,10},{"000000010000",0,11},{"000000011011",1,5},{"000000010100",2,4} },
    two = { {"0110",END,0},{"10",0,1},{"010",1,1},{"110",0,2},{"00101",2,1},{"0111",0,3},{"00111",3,1},{"000110",4,1},{"00110",1,2},{"000111",5,1},{"0000110",6,1},{"0000100",7,1},{"11100",0,4},{"0000111",2,2},{"0000101",8,1},{"1111000",9,1},{"11101",0,5},{"000101",0,6},{"1111001",1,3},{"00100110",3,2},{"1111010",10,1},
        {"00100001",11,1},{"00100101",12,1},{"00100100",13,1},{"000100",0,7},{"00100111",1,4},{"11111100",2,3},{"11111101",4,2},{"000000100",5,2},{"000000101",14,1},{"000000111",15,1},{"0000001101",16,1},{"1111011",0,8},{"1111100",0,9},{"00100011",0,10},{"00100010",0,11},{"00100000",1,5},{"0000001100",2,4},
        {"11111010",0,12},{"11111011",0,13},{"11111110",0,14},{"11111111",0,15} },
    both = { {"000001",ESCAPE,0},{"000000011100",3,3},{"000000010010",4,3},{"000000011110",6,2},{"000000010101",7,2},{"000000010001",8,2},{"000000011111",17,1},{"000000011010",18,1},{"000000011001",19,1},{"000000010111",20,1},{"000000010110",21,1},
        {"0000000010110",1,6},{"0000000010101",1,7},{"0000000010100",2,5},{"0000000010011",3,4},{"0000000010010",5,3},{"0000000010001",9,2},{"0000000010000",10,2},{"0000000011111",22,1},{"0000000011110",23,1},{"0000000011101",24,1},{"0000000011100",25,1},{"0000000011011",26,1},
        {"00000000011111",0,16},{"00000000011110",0,17},{"00000000011101",0,18},{"00000000011100",0,19},{"00000000011011",0,20},{"00000000011010",0,21},{"00000000011001",0,22},{"00000000011000",0,23},{"00000000010111",0,24},{"00000000010110",0,25},{"00000000010101",0,26},{"00000000010100",0,27},{"00000000010011",0,28},{"00000000010010",0,29},{"00000000010001",0,30},{"00000000010000",0,31},
        {"000000000011000",0,32},{"000000000010111",0,33},{"000000000010110",0,34},{"000000000010101",0,35},{"000000000010100",0,36},{"000000000010011",0,37},{"000000000010010",0,38},{"000000000010001",0,39},{"000000000010000",0,40},
        {"000000000011111",1,8},{"000000000011110",1,9},{"000000000011101",1,10},{"000000000011100",1,11},{"000000000011011",1,12},{"000000000011010",1,13},{"000000000011001",1,14},{"0000000000010011",1,15},{"0000000000010010",1,16},{"0000000000010001",1,17},{"0000000000010000",1,18},
        {"0000000000010100",6,3},{"0000000000011010",11,2},{"0000000000011001",12,2},{"0000000000011000",13,2},{"0000000000010111",14,2},{"0000000000010110",15,2},{"0000000000010101",16,2},{"0000000000011111",27,1},{"0000000000011110",28,1},{"0000000000011101",29,1},{"0000000000011100",30,1},{"0000000000011011",31,1} };
    const auto& own = second ? two : one; t.insert(t.end(), own.begin(), own.end()); t.insert(t.end(), both.begin(), both.end()); if (!second) t.push_back({ "11", 0, 1 }); return t;
}
inline constexpr u8 kZigzag[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
inline constexpr u8 kAlternate[64] = { 0,8,16,24,1,9,2,10,17,25,32,40,48,56,57,49,41,33,26,18,3,11,4,12,19,27,34,42,50,58,35,43,51,59,20,28,5,13,6,14,21,29,36,44,52,60,37,45,53,61,22,30,7,15,23,31,38,46,54,62,39,47,55,63 };
inline constexpr u8 kIntra[64] = { 8,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83 };
inline constexpr u8 kScale[32] = { 0,1,2,3,4,5,6,7,8,10,12,14,16,18,20,22,24,28,32,36,40,44,48,52,56,64,72,80,88,96,104,112 };

// ---- a table of codes, looked up by the next 16 bits
struct Lookup {
    struct Entry { u8 bits = 0, a = 0; s16 b = 0; }; std::vector<Entry> e{ 65536 }; bool clean = true;      // clean: no code is the beginning of another one
    explicit Lookup(const std::vector<Code>& t) { for (auto& c : t) { u32 n = (u32)strlen(c.bits), x = 0; for (u32 i = 0; i < n; i++) x = x << 1 | (c.bits[i] == '1'); x <<= 16 - n; for (u32 i = 0; i < 1u << (16 - n); i++) { auto& q = e[x + i]; if (q.bits) clean = false; q = { (u8)n, (u8)c.a, (s16)c.b }; } } }
};
struct Tables { Lookup inc{ increments() }, i{ kinds('I') }, p{ kinds('P') }, b{ kinds('B') }, pattern{ patterns() }, way{ ways() }, luma{ dc_sizes(false) }, chroma{ dc_sizes(true) }, one{ coefficients(false) }, two{ coefficients(true) }; };
inline const Tables& tables() { static const Tables t; return t; }

// ---- bits
struct Bits {
    const u8 *p, *end; u64 have = 0; u32 n = 0; bool over = false;      // the next bit is the highest one of `have`
    Bits(const u8* a, const u8* b) : p(a), end(b) { fill(); }
    void fill() { while (n <= 56) { u64 x = 0; if (p < end) x = *p++; else if (++past > 16) over = true; have |= x << (56 - n); n += 8; } }
    u32 look(u32 k) const { return k ? (u32)(have >> (64 - k)) : 0; }
    void skip(u32 k) { have <<= k; n -= k; if (n < 32) fill(); }
    u32 get(u32 k) { u32 x = look(k); skip(k); return x; }
    const Lookup::Entry* code(const Lookup& t) { const auto& e = t.e[look(16)]; if (!e.bits) return nullptr; skip(e.bits); return &e; }
private: u32 past = 0;
};

// ---- back from frequencies: 8 x 8, separable, in floats (the standard asks for the exactness of IEEE 1180)
inline void idct(const s16* in, s16* out) {
    static const auto C = [] { std::array<std::array<float, 8>, 8> c{}; for (int x = 0; x < 8; x++) for (int u = 0; u < 8; u++) c[u][x] = (float)(std::cos((2 * x + 1) * u * 3.14159265358979323846 / 16) * (u ? 0.5 : 0.35355339059327376)); return c; }();
    alignas(16) float t[64]; for (int r = 0; r < 8; r++) {
        __m128 lo = _mm_setzero_ps(), hi = lo; for (int u = 0; u < 8; u++) if (int q = in[r * 8 + u]) { __m128 k = _mm_set1_ps((float)q); lo = _mm_add_ps(lo, _mm_mul_ps(k, _mm_loadu_ps(&C[u][0]))); hi = _mm_add_ps(hi, _mm_mul_ps(k, _mm_loadu_ps(&C[u][4]))); } _mm_store_ps(t + r * 8, lo); _mm_store_ps(t + r * 8 + 4, hi); }
    for (int y = 0; y < 8; y++) { __m128 lo = _mm_setzero_ps(), hi = lo; for (int v = 0; v < 8; v++) { __m128 k = _mm_set1_ps(C[v][y]); lo = _mm_add_ps(lo, _mm_mul_ps(k, _mm_load_ps(t + v * 8))); hi = _mm_add_ps(hi, _mm_mul_ps(k, _mm_load_ps(t + v * 8 + 4))); } _mm_storeu_si128((__m128i*)(out + y * 8), _mm_packs_epi32(_mm_cvtps_epi32(lo), _mm_cvtps_epi32(hi))); }
}

struct Decoder {
    std::string wrong;      // why the last access unit could not be decoded, empty: it could
    bool decode(const u8* d, size_t size, u64 tag, const std::function<void(const Frame&)>& show) {
        wrong.clear(); bool drew = false; auto starts = [&](size_t i) { while (i + 3 < size && !(!d[i] && !d[i + 1] && d[i + 2] == 1)) i++; return i + 3 < size ? i : size; };
        for (size_t i = starts(0), next; i < size && wrong.empty(); i = next) {
            next = starts(i + 4); const u8 kind = d[i + 3], *a = d + i + 4, *e = d + next; if (kind >= 1 && kind <= 0xAF) { if (!drew) { if (!begin(tag)) break; drew = true; } slice(kind - 1, a, e); continue; }
            Bits b(a, e); if (kind == 0xB3) sequence(b); else if (kind == 0) picture(b); else if (kind == 0xB5) extension(b);      // user data, groups and the end of a sequence say nothing that is needed
        }
        if (!wrong.empty()) { now.reset(); if (!drew) return false; } if (!drew) { if (wrong.empty()) wrong = "no picture in it"; return false; }
        if (now) { if (kind_now == 'B') show(*now); else { if (newer) show(*newer); older = newer; newer = now; } } now.reset(); return wrong.empty();
    }
    void end(const std::function<void(const Frame&)>& show) { if (newer) show(*newer); forget(); }
    void forget() { older.reset(); newer.reset(); now.reset(); }      // the next picture has to be an I picture
private:
    u32 width = 0, height = 0, wide = 0, rows = 0; u8 intra[64], other[64]; bool progressive = false; std::shared_ptr<Frame> older, newer, now;
    char kind_now = 0; u32 code[2][2]{}, precision = 0; bool nonlinear = false, second = false, alternate = false, described = false;
    void sequence(Bits& b) {
        width = b.get(12); height = b.get(12); b.get(8); b.get(18); b.get(1); b.get(10); b.get(1); memcpy(intra, kIntra, 64); memset(other, 16, 64); if (b.get(1)) matrix(b, intra); if (b.get(1)) matrix(b, other); progressive = false;      // without the extension it is MPEG-1
    }
    static void matrix(Bits& b, u8* m) { for (u8 k : kZigzag) m[k] = (u8)b.get(8); }
    void picture(Bits& b) { b.get(10); u32 k = b.get(3); kind_now = k == 1 ? 'I' : k == 2 ? 'P' : k == 3 ? 'B' : 0; described = false; if (!kind_now) wrong = "a picture of an unknown kind"; }
    void extension(Bits& b) {
        switch (b.get(4)) {
        case 1: { b.get(8); progressive = b.get(1); if (b.get(2) != 1) wrong = "colours that are not 4:2:0"; width |= b.get(2) << 12; height |= b.get(2) << 12; wide = (width + 15) / 16; rows = (height + 15) / 16; if (!progressive) wrong = "pictures made of fields"; break; }
        case 3: if (b.get(1)) matrix(b, intra); if (b.get(1)) matrix(b, other); break;
        case 8: { for (auto& s : code) for (u32& t : s) t = b.get(4); precision = b.get(2); u32 whole = b.get(2); b.get(1); bool frames = b.get(1), conceal = b.get(1); nonlinear = b.get(1); second = b.get(1); alternate = b.get(1); described = true;
            if (whole != 3 || !frames) wrong = "pictures made of fields"; else if (conceal) wrong = "vectors for concealment"; break; }
        }
    }
    bool begin(u64 tag) {
        if (!wide || !rows || !described || !kind_now) { wrong = "a picture without its headers"; return false; } if (kind_now != 'I' && !newer) { wrong = "a picture that needs another one"; return false; } if (kind_now == 'B' && !older) older = newer;      /* a closed group at the start: its pictures only look forward in time */
        auto same = [&](auto& f) { return !f || (f->wide == wide * 16 && f->rows == rows * 16); }; if (kind_now != 'I' && (!same(newer) || !same(older))) { wrong = "a picture of another size than the one it needs"; return false; }
        now = std::make_shared<Frame>(); now->width = width; now->height = height; now->wide = wide * 16; now->rows = rows * 16; now->tag = tag; now->kind = kind_now; const Frame* from = kind_now == 'I' ? nullptr : newer.get();
        size_t n = (size_t)now->wide * now->rows; if (from) now->y = from->y, now->u = from->u, now->v = from->v; else now->y.assign(n, 16), now->u.assign(n / 4, 128), now->v.assign(n / 4, 128); return true;      // what a damaged stream leaves out shows the last picture
    }
    // ---- one row (or a part of it)
    struct Way { s32 x = 0, y = 0; };
    void slice(u32 row, const u8* a, const u8* e) {
        const Tables& T = tables(); Bits b(a, e); if (row >= rows) { wrong = "a row below the picture"; return; } u32 q = b.get(5); auto scale = [&](u32 k) { return nonlinear ? kScale[k] : k * 2; }; u32 qs = scale(q); while (b.get(1)) b.get(8);
        s32 at = (s32)(row * wide) - 1; const s32 last = (s32)((row + 1) * wide); s32 dc[3]; auto fresh = [&] { dc[0] = dc[1] = dc[2] = 1 << (7 + precision); }; fresh(); Way way[2]{}; int before = 0; bool first = true;
        const Lookup& K = kind_now == 'I' ? T.i : kind_now == 'P' ? T.p : T.b; const auto bad = [&](const char* t) { wrong = t; };
        do {
            s32 step = 0; for (;;) { auto* c = b.code(T.inc); if (!c) return bad("a step that is no code"); if (c->a != ESCAPE) { step += c->a; break; } step += 33; }
            for (s32 k = 1; k < step && !first; k++) {      // blocks that are left out
                if (++at >= last) return bad("more blocks than a row has"); fresh(); if (kind_now == 'I') return bad("an I picture with a hole"); if (kind_now == 'P') { way[0] = {}; predict(at, FORWARD, way); } else { if (before & INTRA) return bad("a hole behind a block that has no way"); predict(at, before, way); } }
            if (first) { at += step; first = false; } else at++; if (at >= last) return bad("more blocks than a row has");
            auto* k = b.code(K); if (!k) return bad("a kind of block that is no code"); const int kind = k->a; if (kind & QUANT) qs = scale(b.get(5));
            if (kind & FORWARD) if (!vector(b, 0, way[0])) return bad("a way that is no code"); if (kind & BACKWARD) if (!vector(b, 1, way[1])) return bad("a way that is no code");
            u32 pattern = kind & INTRA ? 63 : 0; if (kind & PATTERN) { auto* c = b.code(T.pattern); if (!c) return bad("a pattern that is no code"); pattern = c->a; }
            if (kind & INTRA) way[0] = way[1] = {}; else { fresh(); if (kind_now == 'P' && !(kind & FORWARD)) way[0] = {}; predict(at, kind_now == 'P' ? FORWARD : kind & (FORWARD | BACKWARD), way); }
            for (u32 n = 0; n < 6; n++) if (pattern & 32 >> n) {
                alignas(16) s16 f[64]{}; if (const char* t = kind & INTRA ? inside(b, n, dc[n < 4 ? 0 : n - 3], qs, f) : between(b, qs, f)) return bad(t); alignas(16) s16 r[64]; idct(f, r); put(at, n, r, kind & INTRA);
            }
            before = kind; if (b.over) return bad("a row that ends too early");
        } while (b.look(23));
    }
    bool vector(Bits& b, int s, Way& w) {      // B.4 and 7.6.3.1
        const Lookup& W = tables().way; for (int t = 0; t < 2; t++) {
            u32 r = code[s][t] - 1; if (r > 8) return false; auto* c = b.code(W); if (!c) return false; s32 v = c->a; if (v) { bool minus = b.get(1); s32 rest = r ? (s32)b.get(r) : 0; v = ((v - 1) << r) + rest + 1; if (minus) v = -v; }
            s32& p = t ? w.y : w.x; const s32 f = 16 << r; p += v; if (p < -f) p += 2 * f; if (p > f - 1) p -= 2 * f;
        } return true;
    }
    const char* inside(Bits& b, u32 n, s32& dc, u32 qs, s16* f) {
        const Tables& T = tables(); auto* c = b.code(n < 4 ? T.luma : T.chroma); if (!c) return "a DC length that is no code"; s32 v = 0; if (u32 k = c->a) { v = (s32)b.get(k); if (v < 1 << (k - 1)) v -= (1 << k) - 1; } dc += v; if (dc < 0 || dc >= 1 << (8 + precision)) return "a DC value out of its range"; f[0] = (s16)(dc << (3 - precision));
        return rest(b, second ? T.two : T.one, 1, true, qs, f, f[0]);
    }
    const char* between(Bits& b, u32 qs, s16* f) {
        if (b.look(1)) { s32 v = b.get(2) & 1 ? -1 : 1; s32 x = v * 3 * other[0] * (s32)qs / 32; f[0] = (s16)std::clamp(x, -2048, 2047); return rest(b, tables().one, 1, false, qs, f, f[0]); }      // the first code of a block: 1 is the pair 0, 1
        return rest(b, tables().one, 0, false, qs, f, 0);
    }
    const char* rest(Bits& b, const Lookup& t, u32 at, bool in, u32 qs, s16* f, s32 sum) {
        const u8 *scan = alternate ? kAlternate : kZigzag, *m = in ? intra : other;
        for (;;) {
            auto* c = b.code(t); if (!c) return "a coefficient that is no code"; if (c->a == END) break; s32 v; if (c->a == ESCAPE) { at += b.get(6); v = (s32)b.get(12); if (v & 2048) v -= 4096; if (!(v & 2047)) return "a level that is not allowed"; } else { at += c->a; v = b.get(1) ? -c->b : c->b; }
            if (at > 63) return "more coefficients than a block has"; const u32 k = scan[at++]; s32 x = in ? v * m[k] * (s32)qs / 16 : (2 * v + (v > 0 ? 1 : -1)) * m[k] * (s32)qs / 32; x = std::clamp(x, -2048, 2047); f[k] = (s16)x; sum += x; if (b.over) return "a block that ends too early";
        }
        if (!(sum & 1)) f[63] ^= 1; return nullptr;      // 7.4.4
    }
    void put(s32 at, u32 n, const s16* r, bool alone) {
        const u32 mx = at % wide, my = at / wide, w = n < 4 ? wide * 16 : wide * 8; u8* o = n < 4 ? &now->y[(size_t)(my * 16 + (n >> 1) * 8) * w + mx * 16 + (n & 1) * 8] : &(n == 4 ? now->u : now->v)[(size_t)my * 8 * w + mx * 8]; const __m128i zero = _mm_setzero_si128();
        for (int y = 0; y < 8; y++, o += w, r += 8) { __m128i x = _mm_loadu_si128((const __m128i*)r); if (!alone) x = _mm_adds_epi16(x, _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i*)o), zero)); _mm_storel_epi64((__m128i*)o, _mm_packus_epi16(x, x)); }
    }
    // ---- pictures out of others, in steps of half a dot
    static void fetch(const std::vector<u8>& from, u32 w, u32 h, s32 x, s32 y, s32 vx, s32 vy, u32 n, u8* to) {
        s32 ax = x + (vx >> 1), ay = y + (vy >> 1); const bool hx = vx & 1, hy = vy & 1; u8 edge[17 * 17]; const u8* p; u32 step = w;
        if (ax < 0 || ay < 0 || ax + (s32)n + hx > (s32)w || ay + (s32)n + hy > (s32)h) { for (u32 j = 0; j < n + hy; j++) for (u32 i = 0; i < n + hx; i++) edge[j * 17 + i] = from[(size_t)std::clamp(ay + (s32)j, 0, (s32)h - 1) * w + std::clamp(ax + (s32)i, 0, (s32)w - 1)]; p = edge; step = 17; }      // ways out of the picture are not allowed: a damaged stream only
        else p = &from[(size_t)ay * w + ax];
        for (u32 j = 0; j < n; j++, p += step, to += n) for (u32 i = 0; i < n; i++) to[i] = !hx && !hy ? p[i] : hx && hy ? (u8)((p[i] + p[i + 1] + p[i + step] + p[i + step + 1] + 2) >> 2) : (u8)((p[i] + p[i + (hx ? 1 : step)] + 1) >> 1);
    }
    void predict(s32 at, int kind, const Way* way) {
        const u32 mx = at % wide, my = at / wide; const Frame* f[2] = { kind_now == 'P' ? newer.get() : older.get(), newer.get() };
        for (int plane = 0; plane < 3; plane++) {
            const u32 n = plane ? 8 : 16, w = wide * n, h = rows * n; u8 a[2][256]; int used = 0; auto of = [&](const Frame& x) -> const std::vector<u8>& { return plane == 0 ? x.y : plane == 1 ? x.u : x.v; };
            for (int s = 0; s < 2; s++) if (kind & (s ? BACKWARD : FORWARD)) { s32 vx = way[s].x, vy = way[s].y; if (plane) vx /= 2, vy /= 2; fetch(of(*f[s]), w, h, mx * n, my * n, vx, vy, n, a[used++]); }
            u8* o = &(plane == 0 ? now->y : plane == 1 ? now->u : now->v)[(size_t)my * n * w + mx * n];
            for (u32 j = 0; j < n; j++, o += w) if (used == 2) for (u32 i = 0; i < n; i++) o[i] = (u8)((a[0][j * n + i] + a[1][j * n + i] + 1) >> 1); else memcpy(o, a[0] + j * n, n);
        }
    }
};
}
