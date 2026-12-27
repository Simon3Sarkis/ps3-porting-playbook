// The PS3 main processor (PPU) as translated code sees it: registers, memory access and one small function per
// instruction that is more than a line of C++.
//
// Conventions
//  - Guest memory is one block at `m`; a guest address is an offset (32 bits). Its contents stay big-endian.
//  - A vector register holds the 16 guest bytes in reverse, so lanes are ordinary little-endian numbers. Guest word 0 is
//    host lane 3, guest byte 0 is host byte 15.
//  - Condition register bits are kept one per byte, 0 or 1.
//  - The host thread runs with flush-to-zero and denormals-are-zero, as the console's vector unit does by default
//    (VSCR.NJ = 1). Loads and stores of floats keep every bit; scalar single results that would be denormal become 0.
#pragma once
#include <cmath>
#include <cstdint>
#include <csetjmp>
#include <cstring>
#include <immintrin.h>
#include <intrin.h>

namespace tmx {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = unsigned long long;
using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = long long;
using f32 = float; using f64 = double; using V = __m128i;
#define TM_INLINE static __forceinline

struct alignas(64) Ppu {
    u64 r[32];
    f64 f[32];
    V v[32];
    u64 lr, ctr;
    u8 cr[32];               // LT GT EQ SO of fields 0 to 7
    u8 ca, so, ov, pad0;
    u32 vrsave, fpscr;
    u32 res_addr;            // reservation: address, size in bytes (0 = none) and the value that was read
    u32 res_size;
    u64 res_value;
    void* thread;            // the runtime's own data
    u32 res_version;         // version of the reserved line when it was read
};
using Fn = void(Ppu& __restrict c, u8* __restrict m);
#define TM_FUNC(name) void name(tmx::Ppu& __restrict c, tmx::u8* __restrict m)

// ---- what the runtime provides
extern Fn** g_code;                                                   // host function per guest code word, never null
extern u32 g_code_begin, g_code_words;
void bad_call(Ppu& c, u8* m, u32 from, u32 target);                   // call or jump to an address without code
[[noreturn]] void bad_instruction(Ppu& c, u32 at, u32 word);
void trap(Ppu& c, u8* m, u32 at);
void import_call(Ppu& c, u8* m, u32 index);
void system_call(Ppu& c, u8* m);                                      // number in r11
u64 timebase();                                                       // 79.8 MHz
// Every 128-byte line of guest memory shares a version number with the lines 8 MB away. A conditional store, by PPU or SPU, makes it odd while it
// works and leaves the next even number, so a value that changed and changed back is noticed. Plain stores do not count: those are caught by value only.

#ifdef TMX_MODULE
extern u32* g_line;                                                   // in tmx_code.dll: the runtime's
#else
inline u32 g_line[0x10000];
#endif

TM_INLINE u32& line_version(u32 ea) { return g_line[ea >> 7 & 0xFFFF]; }
TM_INLINE u32 line_read(u32 ea) { u32 v; while ((v = *(volatile u32*)&line_version(ea)) & 1) _mm_pause(); _ReadWriteBarrier(); return v; }
bool store_conditional(Ppu& c, u8* m, u32 ea, u64 value, u32 size);
void* jump_buffer(Ppu& c, u32 guest_buffer);                          // the host's jmp_buf that belongs to a guest one
[[noreturn]] void long_jump(Ppu& c, u32 guest_buffer);
// After a longjmp the compiler must not trust any register value it kept in the host's.
#define TMX_SETJMP(j) do { tmx::Ppu* p_ = &c; (void)_setjmp(*(jmp_buf*)(j)); __asm__ volatile("" : "+r"(p_) : : "memory"); } while (0)

TM_INLINE void call(Ppu& __restrict c, u8* __restrict m, u32 from, u32 target) {
    u32 k = (target - g_code_begin) >> 2;
    if (k < g_code_words && !(target & 3)) [[likely]] g_code[k](c, m);
    else bad_call(c, m, from, target);
}

// ---- memory
TM_INLINE u8 ld8(const u8* p) { return *p; }
TM_INLINE u16 ld16(const u8* p) { u16 x; memcpy(&x, p, 2); return _byteswap_ushort(x); }
TM_INLINE u32 ld32(const u8* p) { u32 x; memcpy(&x, p, 4); return _byteswap_ulong(x); }
TM_INLINE u64 ld64(const u8* p) { u64 x; memcpy(&x, p, 8); return _byteswap_uint64(x); }
TM_INLINE void st8(u8* p, u64 x) { *p = (u8)x; }
TM_INLINE void st16(u8* p, u64 x) { u16 y = _byteswap_ushort((u16)x); memcpy(p, &y, 2); }
TM_INLINE void st32(u8* p, u64 x) { u32 y = _byteswap_ulong((u32)x); memcpy(p, &y, 4); }
TM_INLINE void st64(u8* p, u64 x) { u64 y = _byteswap_uint64(x); memcpy(p, &y, 8); }
TM_INLINE u64 d2u(f64 d) { u64 x; memcpy(&x, &d, 8); return x; }
TM_INLINE f64 u2d(u64 x) { f64 d; memcpy(&d, &x, 8); return d; }
TM_INLINE u32 f2u(f32 d) { u32 x; memcpy(&x, &d, 4); return x; }
TM_INLINE f32 u2f(u32 x) { f32 d; memcpy(&d, &x, 4); return d; }

// Compilers copy structures through float registers, so a load and a store must not change any bit pattern. The host's
// conversion would clear denormals and alter signalling NaNs; those go through integers.
static __declspec(noinline) f64 widen_slow(u32 x) {
    u64 s = (u64)(x >> 31) << 63; u32 e = x >> 23 & 255; u64 f = x & 0x7FFFFF;
    if (e == 255) return u2d(s | 0x7FFull << 52 | f << 29);
    if (!f) return u2d(s);
    int k = __builtin_clzll(f) - 40;                                  // f << k has its top bit at 23
    return u2d(s | (u64)(897 - k) << 52 | (f << k & 0x7FFFFF) << 29);
}
static __declspec(noinline) u32 narrow_slow(u64 x) {
    u32 s = (u32)(x >> 32) & 0x80000000; int e = (int)(x >> 52 & 2047); u64 f = x & 0xFFFFFFFFFFFFFull;
    if (e > 896 || !(x << 1)) return (u32)(x >> 32 & 0xC0000000) | (u32)(x >> 29 & 0x3FFFFFFF);
    if (e < 874) return s;                                            // below the smallest denormal: undefined, 0 here
    return s | (u32)((f | 1ull << 52) >> (926 - e));
}
TM_INLINE f64 widen(u32 x) {
    if ((((x >> 23) + 1) & 254) == 0) [[unlikely]] return x << 1 ? widen_slow(x) : u2d((u64)x << 32);
    return (f64)u2f(x);
}
TM_INLINE u32 narrow(f64 d) {                                         // stfs: takes bits, does not round
    u64 x = d2u(d); u32 e = (u32)(x >> 52) & 2047;
    if (e - 897 < 1150 || !(x << 1)) [[likely]] return (u32)(x >> 32 & 0xC0000000) | (u32)(x >> 29 & 0x3FFFFFFF);
    return narrow_slow(x);
}
TM_INLINE f64 ldf(const u8* p) { return widen(ld32(p)); }
TM_INLINE void stf(u8* p, f64 d) { st32(p, narrow(d)); }

// ---- integers
TM_INLINE u64 rot64(u64 x, u32 n) { return _rotl64(x, (int)n); }
TM_INLINE u64 rot32(u64 x, u32 n) { u64 y = _rotl((u32)x, (int)n); return y | y << 32; }   // the low word, twice
// What a function keeps for itself of the registers that nobody reads after it (tools/ppu/scratch.cpp)
struct Local { u8 cr[32]; u64 r0, r11, r12, ctr; f64 f0; V v0, v1; u8 ca, so; };
template <class C> TM_INLINE void cr_set(C& c, u32 f, bool lt, bool gt, bool eq) { c.cr[f * 4] = lt; c.cr[f * 4 + 1] = gt; c.cr[f * 4 + 2] = eq; c.cr[f * 4 + 3] = c.so; }
template <class C> TM_INLINE void cmp_s(C& c, u32 f, s64 a, s64 b) { cr_set(c, f, a < b, a > b, a == b); }
template <class C> TM_INLINE void cmp_u(C& c, u32 f, u64 a, u64 b) { cr_set(c, f, a < b, a > b, a == b); }
template <class C> TM_INLINE void rc0(C& c, u64 x) { cmp_s(c, 0, (s64)x, 0); }
template <class C> TM_INLINE void cmp_f(C& c, u32 f, f64 a, f64 b) { c.cr[f * 4] = a < b; c.cr[f * 4 + 1] = a > b; c.cr[f * 4 + 2] = a == b; c.cr[f * 4 + 3] = a != a || b != b; }
template <class C> TM_INLINE u64 add_c(C& c, u64 a, u64 b, u8 in) { u64 s; c.ca = _addcarry_u64(in, a, b, &s); return s; }
template <class C> TM_INLINE u64 sraw(C& c, u64 s, u32 n) {
    s32 x = (s32)s; n &= 63; if (n > 31) { c.ca = x < 0; return (u64)(s64)(x >> 31); }
    c.ca = x < 0 && (x & ((1u << n) - 1)); return (u64)(s64)(x >> n);
}
template <class C> TM_INLINE u64 srad(C& c, u64 s, u32 n) {
    s64 x = (s64)s; n &= 127; if (n > 63) { c.ca = x < 0; return (u64)(x >> 63); }
    c.ca = x < 0 && (x & ((1ull << n) - 1)); return (u64)(x >> n);
}
TM_INLINE u64 slw(u64 a, u32 n) { return n & 32 ? 0 : (u32)a << (n & 31); }
TM_INLINE u64 srw(u64 a, u32 n) { return n & 32 ? 0 : (u32)a >> (n & 31); }
TM_INLINE u64 sld(u64 a, u32 n) { return n & 64 ? 0 : a << (n & 63); }
TM_INLINE u64 srd(u64 a, u32 n) { return n & 64 ? 0 : a >> (n & 63); }
// Division by zero and overflow leave the result undefined on the console; the host would stop. 0 here.
TM_INLINE u64 divw(u64 a, u64 b) { s32 x = (s32)a, y = (s32)b; return !y || (y == -1 && x == INT32_MIN) ? 0 : (u32)(x / y); }
TM_INLINE u64 divwu(u64 a, u64 b) { return (u32)b ? (u32)a / (u32)b : 0; }
TM_INLINE u64 divd(u64 a, u64 b) { s64 x = (s64)a, y = (s64)b; return !y || (y == -1 && x == INT64_MIN) ? 0 : (u64)(x / y); }
TM_INLINE u64 divdu(u64 a, u64 b) { return b ? a / b : 0; }
TM_INLINE u32 get_cr(const Ppu& c) { u32 x = 0; for (int i = 0; i < 32; i++) x |= (u32)c.cr[i] << (31 - i); return x; }
TM_INLINE void set_cr(Ppu& c, u32 fields, u64 x) { for (u32 f = 0; f < 8; f++) if (fields >> (7 - f) & 1) for (u32 i = 0; i < 4; i++) c.cr[f * 4 + i] = (u8)((u32)x >> (31 - f * 4 - i) & 1); }
TM_INLINE bool cr_own(u32 field) { return field < 2 || field > 4; }
TM_INLINE u32 get_cr(const Local& l, const Ppu& c) { u32 x = 0; for (int i = 0; i < 32; i++) x |= (u32)(cr_own(i / 4) ? l.cr[i] : c.cr[i]) << (31 - i); return x; }
TM_INLINE void set_cr(Local& l, Ppu& c, u32 fields, u64 x) { for (u32 f = 0; f < 8; f++) if (fields >> (7 - f) & 1) for (u32 i = 0; i < 4; i++) (cr_own(f) ? l.cr : c.cr)[f * 4 + i] = (u8)((u32)x >> (31 - f * 4 - i) & 1); }
TM_INLINE u32 reserve32(Ppu& c, u8* m, u32 ea) { c.res_version = line_read(ea); u32 x = ld32(m + ea); _ReadWriteBarrier(); c.res_addr = ea; c.res_size = 4; c.res_value = x; return x; }
TM_INLINE u64 reserve64(Ppu& c, u8* m, u32 ea) { c.res_version = line_read(ea); u64 x = ld64(m + ea); _ReadWriteBarrier(); c.res_addr = ea; c.res_size = 8; c.res_value = x; return x; }
TM_INLINE void stcx(Ppu& c, u8* m, u32 ea, u64 x, u32 size) { bool ok = store_conditional(c, m, ea, x, size); cr_set(c, 0, false, false, ok); }
TM_INLINE void stcx(Local& l, Ppu& c, u8* m, u32 ea, u64 x, u32 size) { bool ok = store_conditional(c, m, ea, x, size); cr_set(l, 0, false, false, ok); }

// ---- scalar floating point
TM_INLINE f64 single(f64 x) { return (f64)(f32)x; }
// A fused result rounded to double and then to single is wrong only when the double lies exactly between two singles
// without being the exact result. Then the last bit is made sticky first.
static __declspec(noinline) f64 fmas_slow(f64 a, f64 b, f64 k) {
    u32 old = _mm_getcsr(); _mm_setcsr((old & ~0x3Fu) | 0x6000);
    volatile f64 x = a, y = b, z = k; volatile f64 r = _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(x), _mm_set_sd(y), _mm_set_sd(z)));
    u64 u = d2u(r) | (_mm_getcsr() >> 5 & 1);
    _mm_setcsr(old); return u2d(u);
}
TM_INLINE f64 fma64(f64 a, f64 b, f64 k) { return _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(a), _mm_set_sd(b), _mm_set_sd(k))); }
TM_INLINE f64 fma32(f64 a, f64 b, f64 k) {
    f64 r = fma64(a, b, k);
    if ((d2u(r) & 0x1FFFFFFF) == 0x10000000) [[unlikely]] r = fmas_slow(a, b, k);
    return single(r);
}
TM_INLINE f64 fneg(f64 x) { return u2d(d2u(x) ^ 1ull << 63); }
TM_INLINE f64 neg_result(f64 x) { return x != x ? x : fneg(x); }      // fnmadd and fnmsub leave a NaN's sign alone
TM_INLINE f64 fabs_(f64 x) { return u2d(d2u(x) & ~(1ull << 63)); }
TM_INLINE f64 fsel(f64 a, f64 t, f64 e) { return a >= 0.0 ? t : e; }
TM_INLINE f64 fsqrt_(f64 x) { return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x))); }
TM_INLINE f64 to_s32(f64 x, bool cut) {
    s32 i = cut ? _mm_cvttsd_si32(_mm_set_sd(x)) : _mm_cvtsd_si32(_mm_set_sd(x));
    if (i == INT32_MIN && x > 0) i = INT32_MAX;
    return u2d((u64)(s64)i);                                          // the architecture leaves the upper half open, but programs hand the result to fcfid as it is, and that reads all 64 bits: the sign goes on
}
TM_INLINE f64 to_s64(f64 x, bool cut) {
    s64 i = cut ? _mm_cvttsd_si64(_mm_set_sd(x)) : _mm_cvtsd_si64(_mm_set_sd(x));
    if (i == INT64_MIN && x > 0) i = INT64_MAX;
    return u2d((u64)i);
}

TM_INLINE void set_fpscr(Ppu& c, u32 fields, f64 x) {                 // only the rounding mode has an effect
    u32 k = 0; for (u32 i = 0; i < 8; i++) if (fields >> i & 1) k |= 15u << (4 * i);
    c.fpscr = (c.fpscr & ~k) | ((u32)d2u(x) & k);
    static const u32 mode[4] = { 0, 0x6000, 0x4000, 0x2000 };         // nearest, zero, up, down
    _mm_setcsr((_mm_getcsr() & ~0x6000u) | mode[c.fpscr & 3]);
}

// ---- vectors
TM_INLINE __m128 vf(V x) { return _mm_castsi128_ps(x); }
TM_INLINE V vi(__m128 x) { return _mm_castps_si128(x); }
TM_INLINE V iota() { return _mm_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15); }
TM_INLINE V rev(V x) { return _mm_shuffle_epi8(x, _mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)); }
TM_INLINE V ldv(const u8* m, u32 ea) { return rev(_mm_load_si128((const V*)(m + (ea & ~15u)))); }
TM_INLINE void stv(u8* m, u32 ea, V x) { _mm_store_si128((V*)(m + (ea & ~15u)), rev(x)); }
TM_INLINE V bytes_left(V x, u32 n) { return _mm_shuffle_epi8(x, _mm_sub_epi8(iota(), _mm_set1_epi8((char)n))); }          // n 0 to 16, zeros come in
TM_INLINE V bytes_right(V x, u32 n) { return _mm_shuffle_epi8(x, _mm_add_epi8(iota(), _mm_set1_epi8((char)(0x70 + n)))); }
TM_INLINE V lvlx(const u8* m, u32 ea) { return bytes_left(ldv(m, ea), ea & 15); }
TM_INLINE V lvrx(const u8* m, u32 ea) { return ea & 15 ? bytes_right(ldv(m, ea), 16 - (ea & 15)) : _mm_setzero_si128(); }
TM_INLINE void stvlx(u8* m, u32 ea, V x) { alignas(16) u8 b[16]; _mm_store_si128((V*)b, rev(x)); memcpy(m + ea, b, 16 - (ea & 15)); }
TM_INLINE void stvrx(u8* m, u32 ea, V x) { alignas(16) u8 b[16]; _mm_store_si128((V*)b, rev(x)); u32 n = ea & 15; memcpy(m + (ea & ~15u), b + 16 - n, n); }
TM_INLINE void stve8(u8* m, u32 ea, V x) { alignas(16) u8 b[16]; _mm_store_si128((V*)b, x); m[ea] = b[15 - (ea & 15)]; }
TM_INLINE void stve16(u8* m, u32 ea, V x) { alignas(16) u16 b[8]; _mm_store_si128((V*)b, x); st16(m + (ea & ~1u), b[7 - (ea >> 1 & 7)]); }
TM_INLINE void stve32(u8* m, u32 ea, V x) { alignas(16) u32 b[4]; _mm_store_si128((V*)b, x); st32(m + (ea & ~3u), b[3 - (ea >> 2 & 3)]); }
TM_INLINE V lvsl(u32 ea) { return _mm_sub_epi8(_mm_set1_epi8((char)((ea & 15) + 15)), iota()); }
TM_INLINE V lvsr(u32 ea) { return _mm_sub_epi8(_mm_set1_epi8((char)(31 - (ea & 15))), iota()); }

TM_INLINE V vperm(V a, V b, V k) {
    V i = _mm_andnot_si128(k, _mm_set1_epi8(15));
    return _mm_blendv_epi8(_mm_shuffle_epi8(a, i), _mm_shuffle_epi8(b, i), _mm_slli_epi16(k, 3));
}
TM_INLINE V vsel(V a, V b, V k) { return _mm_or_si128(_mm_and_si128(b, k), _mm_andnot_si128(k, a)); }
TM_INLINE V vnot(V a) { return _mm_xor_si128(a, _mm_set1_epi32(-1)); }
TM_INLINE V bias8(V a) { return _mm_xor_si128(a, _mm_set1_epi8(-128)); }
TM_INLINE V bias16(V a) { return _mm_xor_si128(a, _mm_set1_epi16(-32768)); }
TM_INLINE V bias32(V a) { return _mm_xor_si128(a, _mm_set1_epi32(INT32_MIN)); }

template <class C> TM_INLINE void cr6(C& c, V r) { int k = _mm_movemask_epi8(r); c.cr[24] = k == 0xFFFF; c.cr[25] = 0; c.cr[26] = k == 0; c.cr[27] = 0; }
template <class C> TM_INLINE void cr6_bounds(C& c, V r) { c.cr[24] = 0; c.cr[25] = 0; c.cr[26] = _mm_testz_si128(r, r) != 0; c.cr[27] = 0; }

// Lane by lane, for everything the host has no single instruction for. T: element of the inputs and the result.
template <class T, class F> TM_INLINE V each(V a, V b, F f) {
    constexpr int n = 16 / sizeof(T); alignas(16) T x[n], y[n];
    _mm_store_si128((V*)x, a); _mm_store_si128((V*)y, b);
    for (int i = 0; i < n; i++) x[i] = (T)f(x[i], y[i]);
    return _mm_load_si128((V*)x);
}
template <class T> TM_INLINE T clamp_to(s64 x, s64 lo, s64 hi) { return (T)(x < lo ? lo : x > hi ? hi : x); }
TM_INLINE s32 sat32(s64 x) { return clamp_to<s32>(x, INT32_MIN, INT32_MAX); }
TM_INLINE u32 satu32(s64 x) { return clamp_to<u32>(x, 0, UINT32_MAX); }
TM_INLINE s16 sat16(s64 x) { return clamp_to<s16>(x, -32768, 32767); }

TM_INLINE V vadduws(V a, V b) { V s = _mm_add_epi32(a, b); return _mm_or_si128(s, _mm_cmpgt_epi32(bias32(a), bias32(s))); }
TM_INLINE V vsubuws(V a, V b) { return _mm_sub_epi32(_mm_max_epu32(a, b), b); }
TM_INLINE V vaddsws(V a, V b) { return each<s32>(a, b, [](s64 x, s64 y) { return sat32(x + y); }); }
TM_INLINE V vsubsws(V a, V b) { return each<s32>(a, b, [](s64 x, s64 y) { return sat32(x - y); }); }
TM_INLINE V vaddcuw(V a, V b) { return _mm_srli_epi32(_mm_cmpgt_epi32(bias32(a), bias32(_mm_add_epi32(a, b))), 31); }
TM_INLINE V vsubcuw(V a, V b) { return _mm_srli_epi32(_mm_cmpeq_epi32(_mm_max_epu32(a, b), a), 31); }

template <class T> TM_INLINE V vrl(V a, V b) { constexpr u32 w = sizeof(T) * 8; return each<T>(a, b, [](T x, T y) { u32 n = y & (w - 1); return n ? (T)(x << n | x >> (w - n)) : x; }); }
template <class T> TM_INLINE V vsl_e(V a, V b) { constexpr u32 w = sizeof(T) * 8; return each<T>(a, b, [](T x, T y) { return (T)(x << (y & (w - 1))); }); }
template <class T> TM_INLINE V vsr_e(V a, V b) { constexpr u32 w = sizeof(T) * 8; return each<T>(a, b, [](T x, T y) { return (T)(x >> (y & (w - 1))); }); }
TM_INLINE V vslw(V a, V b) { return _mm_sllv_epi32(a, _mm_and_si128(b, _mm_set1_epi32(31))); }
TM_INLINE V vsrw(V a, V b) { return _mm_srlv_epi32(a, _mm_and_si128(b, _mm_set1_epi32(31))); }
TM_INLINE V vsraw(V a, V b) { return _mm_srav_epi32(a, _mm_and_si128(b, _mm_set1_epi32(31))); }
TM_INLINE V vsl(V a, V b) { int n = _mm_cvtsi128_si32(b) & 7; return _mm_or_si128(_mm_sll_epi64(a, _mm_cvtsi32_si128(n)), _mm_srl_epi64(_mm_slli_si128(a, 8), _mm_cvtsi32_si128(64 - n))); }
TM_INLINE V vsr(V a, V b) { int n = _mm_cvtsi128_si32(b) & 7; return _mm_or_si128(_mm_srl_epi64(a, _mm_cvtsi32_si128(n)), _mm_sll_epi64(_mm_srli_si128(a, 8), _mm_cvtsi32_si128(64 - n))); }
TM_INLINE V vslo(V a, V b) { return bytes_left(a, _mm_cvtsi128_si32(b) >> 3 & 15); }
TM_INLINE V vsro(V a, V b) { return bytes_right(a, _mm_cvtsi128_si32(b) >> 3 & 15); }

// Packing: a holds the first half of the result (host upper half).
TM_INLINE V vpkuhum(V a, V b) { V k = _mm_set1_epi16(255); return _mm_packus_epi16(_mm_and_si128(b, k), _mm_and_si128(a, k)); }
TM_INLINE V vpkuwum(V a, V b) { V k = _mm_set1_epi32(65535); return _mm_packus_epi32(_mm_and_si128(b, k), _mm_and_si128(a, k)); }
TM_INLINE V vpkuhus(V a, V b) { V k = _mm_set1_epi16(255); return _mm_packus_epi16(_mm_min_epu16(b, k), _mm_min_epu16(a, k)); }
TM_INLINE V vpkuwus(V a, V b) { V k = _mm_set1_epi32(65535); return _mm_packus_epi32(_mm_min_epu32(b, k), _mm_min_epu32(a, k)); }
TM_INLINE V vpkpx(V a, V b) {
    auto one = [](V x) { return _mm_or_si128(_mm_or_si128(_mm_and_si128(_mm_srli_epi32(x, 9), _mm_set1_epi32(0xFC00)), _mm_and_si128(_mm_srli_epi32(x, 6), _mm_set1_epi32(0x3E0))), _mm_and_si128(_mm_srli_epi32(x, 3), _mm_set1_epi32(0x1F))); };
    return _mm_packus_epi32(one(b), one(a));
}
TM_INLINE V unpack_pixels(V x) { // four 16-bit pixels in the low half: sign, 5, 5, 5
    V w = _mm_cvtepi16_epi32(x), k = _mm_set1_epi32(31);
    return _mm_or_si128(_mm_and_si128(w, _mm_set1_epi32((int)0xFF000000)), _mm_or_si128(_mm_slli_epi32(_mm_and_si128(_mm_srli_epi32(w, 10), k), 16), _mm_or_si128(_mm_slli_epi32(_mm_and_si128(_mm_srli_epi32(w, 5), k), 8), _mm_and_si128(w, k))));
}
TM_INLINE V high(V x) { return _mm_unpackhi_epi64(x, x); }

// Products of the even or odd elements. Guest element 0 is the highest host lane, so even means the odd host lanes.
TM_INLINE V vmulesh(V a, V b) { return _mm_mullo_epi32(_mm_srai_epi32(a, 16), _mm_srai_epi32(b, 16)); }
TM_INLINE V vmulosh(V a, V b) { auto o = [](V x) { return _mm_srai_epi32(_mm_slli_epi32(x, 16), 16); }; return _mm_mullo_epi32(o(a), o(b)); }
TM_INLINE V vmuleuh(V a, V b) { return _mm_mullo_epi32(_mm_srli_epi32(a, 16), _mm_srli_epi32(b, 16)); }
TM_INLINE V vmulouh(V a, V b) { V k = _mm_set1_epi32(65535); return _mm_mullo_epi32(_mm_and_si128(a, k), _mm_and_si128(b, k)); }
TM_INLINE V vmulesb(V a, V b) { return _mm_mullo_epi16(_mm_srai_epi16(a, 8), _mm_srai_epi16(b, 8)); }
TM_INLINE V vmulosb(V a, V b) { auto o = [](V x) { return _mm_srai_epi16(_mm_slli_epi16(x, 8), 8); }; return _mm_mullo_epi16(o(a), o(b)); }
TM_INLINE V vmuleub(V a, V b) { return _mm_mullo_epi16(_mm_srli_epi16(a, 8), _mm_srli_epi16(b, 8)); }
TM_INLINE V vmuloub(V a, V b) { V k = _mm_set1_epi16(255); return _mm_mullo_epi16(_mm_and_si128(a, k), _mm_and_si128(b, k)); }

// Sums of products and sums across. A, B: element types; the accumulator is 32 bits.
template <class A, class B> TM_INLINE V msum(V a, V b, V k, s64 lo, s64 hi) {
    constexpr int n = 4 / sizeof(A); alignas(16) A x[4 * n]; alignas(16) B y[4 * n]; alignas(16) u32 z[4];
    _mm_store_si128((V*)x, a); _mm_store_si128((V*)y, b); _mm_store_si128((V*)z, k);
    for (int i = 0; i < 4; i++) {
        s64 s = hi == INT32_MAX ? (s64)(s32)z[i] : (s64)z[i];
        for (int j = 0; j < n; j++) s += (s64)x[i * n + j] * y[i * n + j];
        z[i] = (u32)(hi && s > hi ? hi : hi && s < lo ? lo : s);
    }
    return _mm_load_si128((V*)z);
}
template <int round> TM_INLINE V vmhadd(V a, V b, V k) {
    alignas(16) s16 x[8], y[8], z[8]; _mm_store_si128((V*)x, a); _mm_store_si128((V*)y, b); _mm_store_si128((V*)z, k);
    for (int i = 0; i < 8; i++) z[i] = sat16((((s32)x[i] * y[i] + round) >> 15) + z[i]);
    return _mm_load_si128((V*)z);
}
template <class T, int group, bool is_signed> TM_INLINE V vsum(V a, V b) { // `group` elements of a and the last word of the same part of b
    constexpr int n = 16 / sizeof(T), parts = n / group, words = 4 / parts;
    alignas(16) T x[n]; alignas(16) u32 y[4], z[4] = {}; _mm_store_si128((V*)x, a); _mm_store_si128((V*)y, b);
    for (int p = 0; p < parts; p++) {
        s64 s = is_signed ? (s64)(s32)y[p * words] : (s64)y[p * words];
        for (int j = 0; j < group; j++) s += x[p * group + j];
        z[p * words] = is_signed ? (u32)sat32(s) : satu32(s);
    }
    return _mm_load_si128((V*)z);
}

TM_INLINE V vmaddfp(V a, V k, V b) { return vi(_mm_fmadd_ps(vf(a), vf(k), vf(b))); }
TM_INLINE V vnmsubfp(V a, V k, V b) { return vi(_mm_xor_ps(_mm_fmsub_ps(vf(a), vf(k), vf(b)), _mm_set1_ps(-0.0f))); }
TM_INLINE V vmaxfp(V a, V b) { __m128 x = vf(a), y = vf(b), r = _mm_and_ps(_mm_max_ps(x, y), _mm_max_ps(y, x)); return vi(_mm_blendv_ps(r, _mm_add_ps(x, y), _mm_cmpunord_ps(x, y))); }
TM_INLINE V vminfp(V a, V b) { __m128 x = vf(a), y = vf(b); return vi(_mm_or_ps(_mm_min_ps(x, y), _mm_min_ps(y, x))); } // a NaN stays one under OR
TM_INLINE V vcmpbfp(V a, V b) {
    __m128 x = vf(a), y = vf(b), n = _mm_xor_ps(y, _mm_set1_ps(-0.0f));
    return _mm_or_si128(_mm_and_si128(vi(_mm_cmpnle_ps(x, y)), _mm_set1_epi32(INT32_MIN)), _mm_and_si128(vi(_mm_cmpnge_ps(x, n)), _mm_set1_epi32(0x40000000)));
}
// Estimates. The console's have about 12 good bits and come from tables that are not published; these are exact.
TM_INLINE V vrefp(V b) { return vi(_mm_div_ps(_mm_set1_ps(1), vf(b))); }
TM_INLINE V vrsqrtefp(V b) { return vi(_mm_div_ps(_mm_set1_ps(1), _mm_sqrt_ps(vf(b)))); }
template <class F> TM_INLINE V each_float(V a, F f) { alignas(16) f32 x[4]; _mm_store_ps(x, vf(a)); for (f32& e : x) e = f(e); return vi(_mm_load_ps(x)); }
TM_INLINE V vexptefp(V b) { return each_float(b, [](f32 x) { return ::exp2f(x); }); }
TM_INLINE V vlogefp(V b) { return each_float(b, [](f32 x) { return ::log2f(x < 0x1p-126f && x > -0x1p-126f ? 0.0f : x); }); }      // a denormal counts as 0 here, and log2f looks at the bits itself
TM_INLINE __m128 scale(u32 n) { return _mm_set1_ps(u2f((127 + n) << 23)); }
TM_INLINE __m128 unscale(u32 n) { return _mm_set1_ps(u2f((127 - n) << 23)); }
TM_INLINE V vcfsx(V b, u32 n) { return vi(_mm_mul_ps(_mm_cvtepi32_ps(b), unscale(n))); }
TM_INLINE V vcfux(V b, u32 n) { alignas(16) u32 x[4]; alignas(16) f32 y[4]; _mm_store_si128((V*)x, b); for (int i = 0; i < 4; i++) y[i] = (f32)x[i]; return vi(_mm_mul_ps(_mm_load_ps(y), unscale(n))); }
TM_INLINE V vctsxs(V b, u32 n) { // cut, saturate, NaN gives 0
    __m128 x = _mm_mul_ps(vf(b), scale(n)); V i = _mm_cvttps_epi32(x);
    i = _mm_xor_si128(i, vi(_mm_cmpge_ps(x, _mm_set1_ps(2147483648.0f)))); return _mm_and_si128(i, vi(_mm_cmpord_ps(x, x)));
}
TM_INLINE V vctuxs(V b, u32 n) {
    __m128 x = _mm_max_ps(_mm_mul_ps(vf(b), scale(n)), _mm_setzero_ps()), half = _mm_set1_ps(2147483648.0f); // NaN and negatives give 0
    __m128 big = _mm_cmpge_ps(x, half); V i = _mm_cvttps_epi32(_mm_sub_ps(x, _mm_and_ps(big, half)));
    i = _mm_xor_si128(i, _mm_and_si128(vi(big), _mm_set1_epi32(INT32_MIN))); return _mm_or_si128(i, vi(_mm_cmpge_ps(x, _mm_set1_ps(4294967296.0f))));
}

// Changes of the game that an option turns on while it runs (the game's patches.txt): one byte per group, 0 = the original instructions run. code_hook is the runtime's.
enum PatchGroup : u32 { FPS, TEST, ALWAYS, RING, PATCH_GROUPS };            // ALWAYS: mistakes of the game itself, at every rate. RING: a longer ring of sound (TMX_SOUND_RING=16)
struct CodeState { u8 on[PATCH_GROUPS]; double part; u32 number; bool tick; };    // part: the time of this picture as a part of the 1/30 s the game was made for, at most 1; number: whole 1/30 s so far; tick: a new one began with this picture
#ifdef TMX_MODULE
extern CodeState* code_states; TM_INLINE CodeState& code_state() { return *code_states; }   // in tmx_code.dll: the runtime's
#else
inline CodeState code_own{ { 0, 0, 1 }, 1, 0, true }; TM_INLINE CodeState& code_state() { return code_own; }
#endif
void code_hook(Ppu& c, u8* m, u32 at);
// Registers of a raw SPU, reached by the instructions that patches.txt marks with `device`. m goes along so that no load or store of the game moves across the call
u64 device_load(Ppu& c, u8* m, u32 ea, u32 size); void device_store(Ppu& c, u8* m, u32 ea, u64 value, u32 size);
extern u32 code_marks[];                                              // only in test builds (ppu --marks)
inline double rate_part(double x) { return (double)(float)(x * code_state().part); }
inline double rate_keep(double x) { return x <= 0 ? x : (double)::exp2f((float)code_state().part * ::log2f((float)x)); }   // exp2f and log2f: tmx_code.dll has them, pow it has not
inline double rate_mix(double x) { return x <= 0 || x >= 1 ? x : (double)(1 - ::exp2f((float)code_state().part * ::log2f((float)(1 - x)))); }
inline void rate_step(auto& c) { c.f[3] = rate_mix(c.f[3]); c.f[4] = rate_part(c.f[4]); }
inline V rate_each(V v, double (*f)(double)) { alignas(16) float x[4]; _mm_store_ps(x, _mm_castsi128_ps(v)); for (float& y : x) y = (float)f(y); return _mm_castps_si128(_mm_load_ps(x)); }
inline V rate_part(V v) { return rate_each(v, rate_part); } inline V rate_keep(V v) { return rate_each(v, rate_keep); } inline V rate_mix(V v) { return rate_each(v, rate_mix); }
inline u64 rate_count(u32 n) { return n <= 1 || n > 100000 ? n : (u64)(n / code_state().part + 0.5); }
inline u64 rate_number(u32) { return code_state().number; }

// The state every thread that runs game code needs.
TM_INLINE void enter_guest_float_mode() { _mm_setcsr(0x1F80 | 0x8000 | 0x0040); }

#define TM_BARRIER __asm__ volatile("" : "+r"(m) : : "memory")        // m must be named: it is __restrict, and without it reads may still move across
// Loads inside loops that may wait for another thread (the translator picks them): read again every time, in order
TM_INLINE u8 ldv8(const u8* p) { return *(const volatile u8*)p; }
TM_INLINE u16 ldv16(const u8* p) { typedef u16 __unaligned T; return _byteswap_ushort(*(const volatile T*)p); }
TM_INLINE u32 ldv32(const u8* p) { typedef u32 __unaligned T; return _byteswap_ulong(*(const volatile T*)p); }
TM_INLINE u64 ldv64(const u8* p) { typedef u64 __unaligned T; return _byteswap_uint64(*(const volatile T*)p); }
TM_INLINE f64 ldvf(const u8* p) { return widen(ldv32(p)); }
} // namespace tmx
