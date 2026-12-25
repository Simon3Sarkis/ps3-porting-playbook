// What the native versions of the game's SPU picture programs share.
//
// - A native version replaces a whole SPURS job: it takes the job's context (r3) and descriptor (r4) like the program itself, reads and writes the pictures in
//   the console's memory directly and leaves local store and registers alone. It returns false when it meets something it was not written for; nothing has been
//   written then, and the translated program does the job.
// - The numbers are the same bit for bit. Kernels are templates over the arithmetic: `Fast` is the host's (truncating, denormals are zero, as enter_spu_float_mode
//   sets it), `Exact` the SPU's, which has no infinity and goes on to 2^129. The host's sticky flags tell after each row whether the two could differ
//   (overflow, invalid, division by zero); then the row is done again with Exact. Numbers that come in as floats are checked for exponent 255, which sets no flag.
// - Vectors hold pixels in the order of memory, eight at a time. be(x) turns the console's byte order.
#pragma once
#include <tmx/spu.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <malloc.h>
namespace tmx {
SpuNative* spu_native(const SpuProgram& p);                                 // the native version of this program or null. effects_native.cpp
struct SpuNativeEntry { const char* name; u64 sum; SpuNative* f; SpuNativeEntry* next; SpuNativeEntry(const char* n, u64 s, SpuNative* f); };   // name as in kSpuList, sum of the program's bytes: content_sum
u64 content_sum(const u8* p, u32 bytes);
bool native_wanted(const char* name);                                       // by TMX_NATIVE; name begins with the program's number
#define SPU_NATIVE(fn, name, sum) static bool fn(Spu& c, u8* ls); static SpuNativeEntry fn##_entry(name, sum, fn); static bool fn([[maybe_unused]] Spu& c, [[maybe_unused]] u8* ls)
namespace rt { extern u8* g; }                                              // guest address 0

namespace fx {
using F = __m256; using I = __m256i;
TM_INLINE F f(I x) { return _mm256_castsi256_ps(x); }
TM_INLINE I i(F x) { return _mm256_castps_si256(x); }
TM_INLINE I all(u32 x) { return _mm256_set1_epi32((int)x); }
TM_INLINE F all(float x) { return _mm256_set1_ps(x); }
TM_INLINE I be(I x) { return _mm256_shuffle_epi8(x, _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); }
TM_INLINE I load(const void* p) { return _mm256_loadu_si256((const I*)p); }
TM_INLINE void save(void* p, I x) { _mm256_storeu_si256((I*)p, x); }
TM_INLINE F sel(F no, F yes, F mask) { return _mm256_blendv_ps(no, yes, mask); }    // masks are whole lanes
TM_INLINE F and_(F a, F b) { return _mm256_and_ps(a, b); }
TM_INLINE F or_(F a, F b) { return _mm256_or_ps(a, b); }
TM_INLINE F plus_zero(F x) { return and_(x, _mm256_cmp_ps(x, _mm256_setzero_ps(), _CMP_NEQ_UQ)); }    // the SPU has no -0 as a result; needed where bits are stored. UQ: exponent 255 is a number too
TM_INLINE bool wild(I x) { I m = all(0x7F800000u); return !_mm256_testz_si256(_mm256_cmpeq_epi32(_mm256_and_si256(x, m), m), all(~0u)); }    // exponent 255 somewhere
inline bool wild(float x) { return (std::bit_cast<u32>(x) & 0x7F800000) == 0x7F800000; }

struct Fast {
    TM_INLINE F add(F a, F b) { return _mm256_add_ps(a, b); }
    TM_INLINE F sub(F a, F b) { return _mm256_sub_ps(a, b); }
    TM_INLINE F mul(F a, F b) { return _mm256_mul_ps(a, b); }
    TM_INLINE F fma(F a, F b, F c) { return _mm256_fmadd_ps(a, b, c); }     // a * b + c
    TM_INLINE F fms(F a, F b, F c) { return _mm256_fmsub_ps(a, b, c); }     // a * b - c
    TM_INLINE F fnms(F a, F b, F c) { return _mm256_fnmadd_ps(a, b, c); }   // c - a * b
    TM_INLINE F gt(F a, F b) { return _mm256_cmp_ps(a, b, _CMP_GT_OQ); }
    TM_INLINE F max0(F a) { return _mm256_max_ps(a, _mm256_setzero_ps()); }  // 0 > a ? 0 : a
    TM_INLINE F min1(F a) { return _mm256_min_ps(all(1.0f), a); }            // a > 1 ? 1 : a
    TM_INLINE F min(F a, F b) { return _mm256_min_ps(b, a); }                // a > b ? b : a
    TM_INLINE F max(F a, F b) { return _mm256_max_ps(a, b); }                // a > b ? a : b
};
struct Exact { // through double precision, whose results are truncated a second time without harm (as spu.h does it)
    template <class Op> TM_INLINE F each(F a, F b, F c, Op op) {
        auto wide = [](V x) { I y = _mm256_cvtepu32_epi64(x), m = _mm256_and_si256(y, _mm256_set1_epi64x(0x7FFFFFFF)), d = _mm256_add_epi64(_mm256_slli_epi64(m, 29), _mm256_set1_epi64x(896ll << 52));
            d = _mm256_and_si256(d, _mm256_cmpgt_epi64(m, _mm256_set1_epi64x(0x7FFFFF))); return _mm256_castsi256_pd(_mm256_or_si256(d, _mm256_slli_epi64(_mm256_srli_epi64(y, 31), 63))); };
        auto narrow = [](__m256d x) { I y = _mm256_castpd_si256(x), m = _mm256_and_si256(y, _mm256_set1_epi64x(0x7FFFFFFFFFFFFFFF)), s = _mm256_slli_epi64(_mm256_srli_epi64(y, 63), 31);
            I r = _mm256_sub_epi64(_mm256_srli_epi64(m, 29), _mm256_set1_epi64x(896ll << 23)), big = _mm256_cmpgt_epi64(m, _mm256_set1_epi64x((1152ll << 52) - 1)), ok = _mm256_cmpgt_epi64(m, _mm256_set1_epi64x((897ll << 52) - 1));
            r = _mm256_and_si256(_mm256_or_si256(_mm256_blendv_epi8(r, _mm256_set1_epi64x(0x7FFFFFFF), big), s), ok); return _mm256_castsi256_si128(_mm256_permutevar8x32_epi32(r, _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6))); };
        V r[2]; for (int k = 0; k < 2; k++) { auto half = [&](F x) { return wide(k ? _mm256_extracti128_si256(i(x), 1) : _mm256_castsi256_si128(i(x))); }; r[k] = narrow(op(half(a), half(b), half(c))); }
        return f(_mm256_inserti128_si256(_mm256_castsi128_si256(r[0]), r[1], 1));
    }
    TM_INLINE I order(F a) { I x = i(a), m = _mm256_and_si256(x, all(0x7FFFFFFFu)), s = _mm256_srai_epi32(x, 31); m = _mm256_and_si256(m, _mm256_cmpgt_epi32(m, all(0x7FFFFFu))); return _mm256_sub_epi32(_mm256_xor_si256(m, s), s); }
    static F add(F a, F b) { return each(a, b, a, [](__m256d x, __m256d y, __m256d) { return _mm256_add_pd(x, y); }); }
    static F sub(F a, F b) { return each(a, b, a, [](__m256d x, __m256d y, __m256d) { return _mm256_sub_pd(x, y); }); }
    static F mul(F a, F b) { return each(a, b, a, [](__m256d x, __m256d y, __m256d) { return _mm256_mul_pd(x, y); }); }
    static F fma(F a, F b, F c) { return each(a, b, c, [](__m256d x, __m256d y, __m256d z) { return _mm256_fmadd_pd(x, y, z); }); }
    static F fms(F a, F b, F c) { return each(a, b, c, [](__m256d x, __m256d y, __m256d z) { return _mm256_fmsub_pd(x, y, z); }); }
    static F fnms(F a, F b, F c) { return each(a, b, c, [](__m256d x, __m256d y, __m256d z) { return _mm256_fnmadd_pd(x, y, z); }); }
    TM_INLINE F gt(F a, F b) { return f(_mm256_cmpgt_epi32(order(a), order(b))); }
    static F max0(F a) { return sel(a, _mm256_setzero_ps(), gt(_mm256_setzero_ps(), a)); }
    static F min1(F a) { return min(a, all(1.0f)); }
    static F min(F a, F b) { return sel(a, b, gt(a, b)); }
    static F max(F a, F b) { return sel(b, a, gt(a, b)); }
};

// ---- the SPU's estimates followed by fi: the same table and the same whole numbers as frest, frsqest and fi in spu.h
template <int N> TM_INLINE I pick(const u32* t, I at) { // t[at], N = 32 or 64 entries
    auto row = [&](int k) { return _mm256_castsi256_ps(_mm256_permutevar8x32_epi32(load(t + 8 * k), at)); }; F b3 = f(_mm256_slli_epi32(at, 28)), b4 = f(_mm256_slli_epi32(at, 27));
    auto four = [&](int k) { return _mm256_blendv_ps(_mm256_blendv_ps(row(k), row(k + 1), b3), _mm256_blendv_ps(row(k + 2), row(k + 3), b3), b4); };
    if constexpr (N == 32) return i(four(0)); else return i(_mm256_blendv_ps(four(0), four(4), f(_mm256_slli_epi32(at, 26))));
}
TM_INLINE F step(I x, I est) { // fi
    I base = _mm256_and_si256(_mm256_slli_epi32(est, 9), all(0xFFF80000u)), p = _mm256_mullo_epi32(_mm256_and_si256(est, all(0x3FFu)), _mm256_and_si256(x, all(0x7FFFFu))), r = _mm256_sub_epi32(base, p);
    I under = _mm256_cmpgt_epi32(_mm256_xor_si256(p, all(0x80000000u)), _mm256_xor_si256(base, all(0x80000000u))), had = _mm256_and_si256(est, all(0x7F800000u)), e = _mm256_add_epi32(had, _mm256_and_si256(under, all(0xFF800000u)));
    r = _mm256_srli_epi32(_mm256_sllv_epi32(r, _mm256_srli_epi32(under, 31)), 9); I ok = _mm256_and_si256(_mm256_cmpgt_epi32(e, _mm256_setzero_si256()), _mm256_cmpgt_epi32(had, _mm256_setzero_si256()));
    return f(_mm256_and_si256(_mm256_or_si256(_mm256_or_si256(e, r), _mm256_and_si256(est, all(0x80000000u))), ok));
}
TM_INLINE F recip(F a) { // fi(a, frest(a)): about 1 / a
    I x = i(a), e = _mm256_and_si256(x, all(0x7F800000u)), s = _mm256_and_si256(x, all(0x80000000u)), t = pick<32>(spu::kEstimates.re, _mm256_srli_epi32(x, 18));
    I r = _mm256_or_si256(_mm256_sub_epi32(all(253u << 23), e), t); r = _mm256_andnot_si256(_mm256_cmpgt_epi32(e, all(252u << 23)), _mm256_or_si256(r, s));
    r = _mm256_blendv_epi8(r, _mm256_or_si256(s, all(0x7F800000u)), _mm256_cmpeq_epi32(e, _mm256_setzero_si256())); return step(x, r);
}
TM_INLINE F rsqrt(F a) { // fi(a, frsqest(a)): about 1 / sqrt(|a|)
    I x = i(a), e = _mm256_and_si256(_mm256_srli_epi32(x, 23), all(255u)), t = pick<64>(spu::kEstimates.rsqrt, _mm256_srli_epi32(x, 18));
    I r = _mm256_or_si256(_mm256_slli_epi32(_mm256_sub_epi32(all(126u), _mm256_srai_epi32(_mm256_sub_epi32(e, all(127u)), 1)), 23), t);
    return step(x, _mm256_blendv_epi8(r, all(0x7F800000u), _mm256_cmpeq_epi32(e, _mm256_setzero_si256())));
}
inline float first(F x) { return _mm256_cvtss_f32(x); }

// ---- running a row: fast, and again if the flags say that it could be wrong
extern std::atomic<u64> again;                                              // rows done with Exact, for the tests
template <class Quick, class Slow> TM_INLINE bool row(bool exact, Quick quick, Slow slow) {
    if (!exact) { _mm_setcsr(spu::kSpuMxcsr); quick(); if (!(_mm_getcsr() & (_MM_EXCEPT_INVALID | _MM_EXCEPT_OVERFLOW | _MM_EXCEPT_DIV_ZERO))) [[likely]] return false; }
    again.fetch_add(1, std::memory_order_relaxed); slow(); _mm_setcsr(spu::kSpuMxcsr); return true;
}

// ---- a job of SPURS' job queue
TM_INLINE u32 u(const u8* p) { return (u32)ld32(p); }
TM_INLINE float fl(const u8* p) { return std::bit_cast<float>((u32)ld32(p)); }
struct JobIn {
    const u8 *io, *cache[4], *user;                                         // in local store: the input list's data, the four cached blocks, the program's own part of the descriptor
    JobIn(Spu& c, u8* ls) {
        const u8 *x = ls + (spu::w0(c, 3) & spu::kLs), *d = ls + (spu::w0(c, 4) & spu::kLs); io = ls + (u(x) & spu::kLs); for (int k = 0; k < 4; k++) cache[k] = ls + (u(x + 4 + 4 * k) & spu::kLs);
        user = d + 48 + (((u32)d[10] << 8 | d[11]) + u(d + 36) & ~7u);
    }
};
constexpr u32 kWork = 1 << 17;                                              // floats: 512 KB for the rows of one job, one such room per thread that needs it
inline float* workspace() { struct Room { float* p = nullptr; ~Room() { _aligned_free(p); } }; static thread_local Room r; if (!r.p) r.p = (float*)_aligned_malloc(kWork * 4, 4096); return r.p; }
// the program's way to divide: estimate, product, one correction. b is wanted as 1.0 or, in most programs, as 1.0000001
inline F over(F a, F b, F one) { F r = recip(b), q = Exact::mul(a, r); return Exact::fma(Exact::fnms(b, r, one), q, q); }
inline F over_exact(F a, F b) { F r = recip(b), q = Exact::mul(a, r); return Exact::fma(Exact::fnms(q, b, a), r, q); }    // the other form: the rest of a goes through the estimate
TM_INLINE F almost_one() { return f(all(0x3F800001u)); }
TM_INLINE bool in_memory(u32 ea, u32 pitch, u32 rows, u32 bytes) { return ea >= 0x10000 && !(ea & 15) && (u64)ea + (u64)pitch * rows + bytes < 0xD0000000ull; }
// ---- the pictures of light: four bytes M, a, b, c, light = abc / 256 * M. (On the console the first byte is alpha, then red, green, blue.)
TM_INLINE I light(I v, I m, int k) { return _mm256_madd_epi16(m, _mm256_and_si256(_mm256_srli_epi32(v, 8 + 8 * k), all(255u))); }    // M * byte, m = v & 255
TM_INLINE I encode(F a, F b, F c) { // light to bytes, as all programs do it: M = the next whole number above the largest, the rest divided by it with the estimate. Light below 2^23
    auto whole = [](F x) { return _mm256_cvttps_epi32(x); }; F zero = _mm256_setzero_ps(), most = f(all(0x3F7FFFFFu)); I n = _mm256_add_epi32(whole(_mm256_max_ps(_mm256_max_ps(_mm256_max_ps(a, b), c), zero)), all(1u)); F r = recip(_mm256_cvtepi32_ps(n));
    auto byte = [&](F x) { return whole(_mm256_mul_ps(_mm256_max_ps(_mm256_min_ps(_mm256_mul_ps(x, r), most), zero), all(256.0f))); };
    return _mm256_or_si256(_mm256_or_si256(_mm256_min_epi32(n, all(255u)), _mm256_slli_epi32(byte(a), 8)), _mm256_or_si256(_mm256_slli_epi32(byte(b), 16), _mm256_slli_epi32(byte(c), 24)));
}
// a row of a half-size picture, decoded (M * rgb, whole numbers) and drawn out to full width: 3 of the nearer pixel, 1 of the other. w: full width; from[0]: the pixel before the part
inline void widen(const u8* from, u32 w, bool first, bool last, s32* to, u32 stride) {
    alignas(32) s32 rgb[3][656]; u32 n = w / 2; for (u32 x = 0; x < n + 8; x += 8) { I v = load(from + 4 * x), m = _mm256_and_si256(v, all(255u)); for (int k = 0; k < 3; k++) _mm256_store_si256((I*)(rgb[k] + x), _mm256_madd_epi16(m, _mm256_and_si256(_mm256_srli_epi32(v, 8 + 8 * k), all(255u)))); }
    for (int k = 0; k < 3; k++, to += stride) {
        s32* s = rgb[k] + 4; if (first) s[-1] = s[0]; if (last) s[n] = s[n - 1];
        for (u32 x = 0; x < n; x += 8) { I v = _mm256_loadu_si256((const I*)(s + x)); I t = _mm256_add_epi32(v, _mm256_slli_epi32(v, 1)), a = _mm256_add_epi32(t, _mm256_loadu_si256((const I*)(s + x - 1))), b = _mm256_add_epi32(t, _mm256_loadu_si256((const I*)(s + x + 1))), lo = _mm256_unpacklo_epi32(a, b), hi = _mm256_unpackhi_epi32(a, b); _mm256_storeu_si256((I*)(to + 2 * x), _mm256_permute2x128_si256(lo, hi, 0x20)); _mm256_storeu_si256((I*)(to + 2 * x + 8), _mm256_permute2x128_si256(lo, hi, 0x31)); }
    }
}
}
}
