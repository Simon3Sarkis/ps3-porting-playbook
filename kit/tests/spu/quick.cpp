// The shorter forms of spu.h (spu::quick, the scalar twins, holds_all) against the instructions they stand for, on operands that meet their conditions.
// quick ROUNDS SEED     quick.py compiles it for AVX2 and for AVX-512 and makes picks.h
#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
using namespace tmx; using namespace tmx::spu;
namespace tmx { extern const SpuProgram* const kSpuList[] = { nullptr }; extern const u32 kSpuProgramCount = 0; bool spu_event_due(Spu&, bool) { return false; } void spu_bad(Spu&, u32, const char*) { exit(3); } u32 spu_step(Spu&, u8*, u32) { exit(3); } }
struct Pick { u64 k[2], m[2], n[2], c[2]; }; 
#ifdef __AVX512VBMI__
static const char kTag[] = "wide";     // quick.py reads it
#else
static const char kTag[] = "narrow";
#endif
#include "picks.h"
static u64 seed; static u64 rnd() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static V inv(V x) { return spu::vnot(x); }
static V any16() { return quad(rnd(), rnd()); }
static u32 kinds, wrong_kinds; struct Test { const char* name; u64 n = 0, bad = 0; V x{}, y{}, a{}, b{}, k{}; int i = 0; };
static void show(const char* n, V x) { printf(" %s %08X %08X %08X %08X", n, _mm_extract_epi32(x, 3), _mm_extract_epi32(x, 2), _mm_extract_epi32(x, 1), _mm_extract_epi32(x, 0)); }
static void done(Test& t) { kinds++; if (!t.n) { printf("NOTHING TESTED %s\n", t.name); wrong_kinds++; } if (t.bad) { wrong_kinds++; printf("WRONG %s: %llu of %llu, i %d,", t.name, t.bad, t.n, t.i); show("exact", t.x); show("quick", t.y); show("a", t.a); show("b", t.b); show("k", t.k); puts(""); } }
static void see(Test& t, V x, V y, V a, V b = V{}, V k = V{}, int i = 0) { t.n++; if (!same(x, y) && !t.bad++) { t.x = x; t.y = y; t.a = a; t.b = b; t.k = k; t.i = i; } }
// A lane below 2^e: often at the edges, -0 and denormals too, which count as 0
static u32 lane(int e) {
    u32 r = (u32)rnd(), sign = r & 0x80000000, top = (u32)(e + 127) << 23; switch (rnd() % 9) { case 0: return sign; case 1: return sign | (top - 1); case 2: return sign | (r & 0x7FFFFF); case 3: return sign | 0x00800000 | (r & 3);
        case 4: return sign | (top - 1 - (r & 0xFFFFFF)); case 5: return sign | (top > (2u << 23) ? top - (1u << 23) : 0); default: { u32 x = 0x3F800000 + (r % 0x4000000) - 0x2000000; return sign | (x < top ? x : top - 1); } }
}
static V below(int e) { return _mm_set_epi32((int)lane(e), (int)lane(e), (int)lane(e), (int)lane(e)); }
static V blend(V x, V y) { return _mm_blendv_epi8(x, y, _mm_cmpgt_epi32(zero(), any16())); }   // whole words of either
static bool small(V x, u32 e) { return !any(large(size(x), e)); }
int main(int argc, char** argv) {
    u32 rounds = argc > 1 ? atoi(argv[1]) : 200000; seed = 0x9E3779B97F4A7C15ull * (argc > 2 ? atoi(argv[2]) : 1); if (sizeof(kTag) == 5 && !spu_can_wide()) { puts("no AVX-512"); return 0; } enter_spu_float_mode();
    // arithmetic whose operands leave the result below 2^128, its size, and what the exact form gives: never -0, never denormal
#define ARITH(op, limits, bound, exact, fast) { Test t{ #op }, s{ #op ", size" }, c{ #op ", canonical" }; for (u32 r = 0; r < rounds; r++) { int ea = (int)(rnd() % 160) - 32, eb = (int)(rnd() % 160) - 32, ek = (int)(rnd() % 160) - 32; if (rnd() & 1) eb = 128 - ea; if (ea > 127) ea = 127; if (eb > 127) eb = 127; if (ek > 127) ek = 127; if (!(limits)) continue; \
        V a = below(ea), b = below(eb), k = below(ek), x = exact, y = fast; see(t, x, canon(y), a, b, k); see(c, x, canon(x), a, b, k); int e = bound; if (e < -126) e = -126; see(s, small(y, (u32)e) ? ones() : zero(), ones(), a, b, k, e); } done(t); done(s); done(c); }
    auto top = [](int a, int b) { return a > b ? a : b; }; (void)top;
    ARITH(fa, top(ea, eb) + 1 <= 128, top(ea, eb) + 1, spu::fa(a, b), quick::fa(a, b)) ARITH(fs, top(ea, eb) + 1 <= 128, top(ea, eb) + 1, spu::fs(a, b), quick::fs(a, b)) ARITH(fm, ea + eb <= 128, ea + eb, spu::fm(a, b), quick::fm(a, b))
    ARITH(fma, top(ea + eb, ek) + 1 <= 128, top(ea + eb, ek) + 1, spu::fma(a, b, k), quick::fma(a, b, k)) ARITH(fms, top(ea + eb, ek) + 1 <= 128, top(ea + eb, ek) + 1, spu::fms(a, b, k), quick::fms(a, b, k)) ARITH(fnms, top(ea + eb, ek) + 1 <= 128, top(ea + eb, ek) + 1, spu::fnms(a, b, k), quick::fnms(a, b, k))
    // the same with any operands at all: right wherever the host's result is below 2^127
#define RESULT(op, exact, fast) { Test t{ #op ", by its result" }; u64 large_ones = 0; for (u32 r = 0; r < rounds; r++) { V a = rnd() & 1 ? any16() : below(127), b = rnd() & 1 ? any16() : below(127), k = rnd() & 1 ? any16() : below(127); if (!(rnd() & 7)) k = flip(spu::fm(a, b)); V x = exact, y = fast, ok = inv(large(size(y), 127)); if (any(inv(ok))) large_ones++; see(t, and_(x, ok), and_(canon(y), ok), a, b, k); } done(t); if (!large_ones) { puts("no large results"); wrong_kinds++; } }
    RESULT(fa, spu::fa(a, b), quick::fa(a, b)) RESULT(fs, spu::fs(a, b), quick::fs(a, b)) RESULT(fm, spu::fm(a, b), quick::fm(a, b)) RESULT(fma, spu::fma(a, b, k), quick::fma(a, b, k)) RESULT(fms, spu::fms(a, b, k), quick::fms(a, b, k)) RESULT(fnms, spu::fnms(a, b, k), quick::fnms(a, b, k))
#define ORDER(op) { Test t{ #op }; for (u32 r = 0; r < rounds; r++) { V a = below(128), b = rnd() & 3 ? below(128) : flip(a); if (rnd() & 1) b = blend(a, b); see(t, spu::op(a, b), quick::op(a, b), a, b); } done(t); }
    ORDER(fceq) ORDER(fcmeq) ORDER(fcgt) ORDER(fcmgt)
    { Test s{ "cflts" }, u{ "cfltu" }, s2{ "cflts_small" }, u2{ "cfltu_small" }; for (u32 r = 0; r < rounds; r++) { int i = 46 + (int)(rnd() % 128), e = rnd() & 1 ? 128 : (int)(rnd() % 12) + 25 - (173 - i); if (e > 128) e = 128; if (e < -100) e = -100; V a = below(e); see(s, spu::cflts(a, i), quick::cflts(a, i), a, V{}, V{}, i); see(u, spu::cfltu(a, i), quick::cfltu(a, i), a, V{}, V{}, i); if (e + 173 - i <= 31) { see(s2, spu::cflts(a, i), quick::cflts_small(a, i), a, V{}, V{}, i); see(u2, spu::cfltu(a, i), quick::cfltu_small(a, i), a, V{}, V{}, i); } } done(s); done(u); done(s2); done(u2); }
    { Test s{ "csflt" }, u{ "cuflt" }, w{ "cuflt without the top bit" }; for (u32 r = 0; r < rounds; r++) { int i = 29 + (int)(rnd() % 127); V a = any16(); if (rnd() & 1) a = _mm_srlv_epi32(a, and_(any16(), i32(31))); if (!(rnd() & 7)) a = ones(); if (!(rnd() & 7)) a = _mm_slli_epi32(ones(), 24 + (int)(rnd() & 7)); see(s, spu::csflt(a, i), quick::csflt(a, i), a, V{}, V{}, i); see(u, spu::cuflt(a, i), quick::cuflt(a, i), a, V{}, V{}, i); a = _mm_srli_epi32(a, 1); see(w, spu::cuflt(a, i), quick::csflt(a, i), a, V{}, V{}, i); } done(s); done(u); done(w); }
    { Test t{ "selb" }, s{ "shufb" }, l{ "shufb_low" }; for (u32 r = 0; r < rounds; r++) { V a = any16(), b = any16(), k = _mm_cmpgt_epi8(zero(), any16()); see(t, spu::selb(a, b, k), quick::selb(a, b, k), a, b, k); k = and_(any16(), i8(0xBF)); see(s, spu::shufb(a, b, k), quick::shufb(a, b, k), a, b, k); k = and_(k, i8(0x7F)); see(l, spu::shufb(a, b, k), quick::shufb_low(a, b, k), a, b, k); } done(t); done(s); done(l); }
    { Test t{ "pick" }; for (const Pick& p : kPicks) for (u32 r = 0; r < 8; r++) { V a = any16(), b = any16(), k = quad(p.k[0], p.k[1]), m = quad(p.m[0], p.m[1]), n = quad(p.n[0], p.n[1]), c = quad(p.c[0], p.c[1]), none = i8(128); see(t, spu::shufb(a, b, k), or_(quick::pick(a, b, m, n), c), a, b, k); if (same(n, none)) see(t, spu::shufb(a, b, k), or_(quick::pick(a, m), c), a, b, k); if (same(m, none)) see(t, spu::shufb(a, b, k), or_(quick::pick(b, n), c), a, b, k); } done(t); }
    // the estimates with fi, every sign, exponent and table entry and a part of the low bits: the step is odd
    { Test t{ "rest_fi" }, u{ "rsqest_fi" }, c{ "rest_fi, large is noticed" }, d{ "rsqest_fi, large is noticed" }; u32 step = rounds >= 4000000 ? 1 : 0x7FFFFFFF / rounds | 1; for (u64 x = seed & 1023; x < 0x100000000ull; x += 4ull * step) { V a = _mm_add_epi32(i32((u32)x), _mm_set_epi32((int)step * 3, (int)step * 2, (int)step, 0)), small_a = inv(large(size(a), 125)); a = and_(a, small_a);
        V p = spu::fi(a, spu::frest(a)), q = quick::rest_fi(a), o = inv(large(size(q), 60)); see(t, and_(p, o), and_(q, o), a); see(c, and_(large(size(p), 60), o), zero(), a); p = spu::fi(a, spu::frsqest(a)); q = quick::rsqest_fi(a); o = inv(large(size(q), 60)); see(u, and_(p, o), and_(q, o), a); see(d, and_(large(size(p), 60), o), zero(), a); } done(t); done(u); done(c); done(d); }
    { Test t{ "canon" }, u{ "w0_raw" }, l{ "lined" }, z{ "size, worst, large, any" }; for (u32 r = 0; r < rounds; r++) { V a = below(128), e = magnitude(a); e = _mm_blendv_epi8(a, zero(), _mm_cmpeq_epi32(e, zero())); see(t, e, canon(a), a); a = _mm_blendv_epi8(a, i32(0x80000000), _mm_cmpgt_epi32(i32(3), and_(any16(), i32(15)))); V raw = canon(a); raw = or_(raw, and_(_mm_cmpeq_epi32(raw, zero()), i32(rnd() & 1 ? 0x80000000 : 0))); see(u, word0(w0(canon(raw))), word0(w0_raw(raw)), raw);
        s32 i = (s32)rnd() >> 20, n = (s32)(rnd() % 5); V b = any16(), x = b; u32 s = w0(b); for (s32 y = 0; y < n; y++) { x = spu::ai(x, i); s = spu::ai(s, i); } see(l, x, lined(b, s), b, V{}, V{}, i); b = rnd() & 1 ? any16() : below(64); int g = (int)(rnd() % 254) - 125; bool much = false; for (V q : { a, b }) { alignas(16) u32 w[4]; _mm_store_si128((V*)w, q); for (u32 m : w) much |= (m & 0x7FFFFFFF) >= (u32)(g + 127) << 23; } see(z, i32(much), i32(any(large(worst(size(a), size(b)), (u32)g))), a, b, V{}, g); } done(t); done(u); done(l); done(z); }
    // the first word alone
#define TWIN2(op) { Test t{ #op ", first word" }; for (u32 r = 0; r < rounds / 8 + 9; r++) { V a = rnd() & 1 ? any16() : i32((u32)rnd() & 0x8000FFFF), b = rnd() & 3 ? any16() : a; see(t, word0(w0(spu::op(a, b))), word0(spu::op(w0(a), w0(b))), a, b); } done(t); }
#define TWIN3(op, last) { Test t{ #op ", first word" }; for (u32 r = 0; r < rounds / 8 + 9; r++) { V a = any16(), b = any16(), k = any16(); see(t, word0(w0(spu::op(a, b, last(k)))), word0(spu::op(w0(a), w0(b), w0(k))), a, b, k); } done(t); }
#define TWINI(op, low, high) { Test t{ #op ", first word" }; for (u32 r = 0; r < rounds / 8 + 9; r++) { int i = (low) + (int)(rnd() % ((high) - (low) + 1)); V a = rnd() & 1 ? any16() : i32((u32)i + (u32)(rnd() % 3) - 1); see(t, word0(w0(spu::op(a, i))), word0(spu::op(w0(a), i)), a, V{}, V{}, i); } done(t); }
    TWIN2(aw) TWIN2(sf) TWIN2(and_) TWIN2(andc) TWIN2(or_) TWIN2(xor_) TWIN2(ceq) TWIN2(cgt) TWIN2(clgt) TWIN2(mpy) TWIN2(mpyu) TWIN2(mpyh) TWIN3(selb, ) TWIN3(mpya, )
    TWINI(ai, -512, 511) TWINI(sfi, -512, 511) TWINI(andi, -512, 511) TWINI(andbi, -512, 511) TWINI(ori, -512, 511) TWINI(xori, -512, 511) TWINI(ceqi, -512, 511) TWINI(cgti, -512, 511) TWINI(clgti, -512, 511) TWINI(mpyi, -512, 511) TWINI(shli, -64, 63) TWINI(rotmi, -64, 63) TWINI(rotmai, -64, 63)
    { Test t{ "xshw, first word" }; for (u32 r = 0; r < rounds; r++) { V a = any16(); see(t, word0(w0(spu::xshw(a))), word0(spu::xshw(w0(a))), a); } done(t); }
    // what an entry in the middle of a function asks of the registers
    { Test t{ "holds_all" }; u64 yes = 0; static V r[128]; for (u32 n = 0; n < rounds; n++) { u32 g = (u32)(rnd() & 127); V x = rnd() & 1 ? below(128) : rnd() & 1 ? any16() : rnd() & 1 ? _mm_srai_epi32(any16(), 31) : rnd() & 1 ? _mm_srai_epi16(any16(), 15) : _mm_cmpgt_epi8(zero(), any16()); r[g] = x; alignas(16) u64 b[2]; _mm_store_si128((V*)b, x); u64 f = rnd() & rnd() & rnd(), h = rnd() & rnd() & rnd();
        Need q{ g, (u32)(rnd() & 1 ? 0 : 1 << rnd() % 3), (u32)(rnd() & rnd() & 1), rnd() & 1 ? 200 : (int)(rnd() % 254) - 125, { ~b[0] & f, ~b[1] & h }, { b[0] & h, b[1] & f } }; if (!(rnd() & 7)) q.kz[rnd() & 1] |= 1ull << (rnd() & 63); if (!(rnd() & 7)) q.ko[rnd() & 1] |= 1ull << (rnd() & 63);
        bool ok = !(b[0] & q.kz[0]) && !(b[1] & q.kz[1]) && !(q.ko[0] & ~b[0]) && !(q.ko[1] & ~b[1]); const u8* c = (const u8*)b; if (q.lane) for (u32 p = 0; p < 16; p++) if (c[p] != (c[p / q.lane * q.lane] & 1 ? 255 : 0)) ok = false; const u32* w = (const u32*)b; for (u32 p = 0; p < 4; p++) { u32 m = w[p] & 0x7FFFFFFF; if (q.canon && w[p] && m < 0x800000) ok = false; if (q.e < 200 && m >= (u32)(q.e + 127) << 23) ok = false; }
        yes += ok; see(t, i32(ok), i32(holds_all(r, &q, 1)), x, quad(q.kz[1], q.kz[0]), quad(q.ko[1], q.ko[0]), q.e); } done(t); if (!yes || yes == t.n) { puts("holds_all: one answer only"); wrong_kinds++; } }
    printf("%s: %u forms, %u wrong\n", kTag, kinds, wrong_kinds); return wrong_kinds != 0;
}
