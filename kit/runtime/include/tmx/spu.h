// The SPU as translated code sees it: registers, local store and one inline function per instruction.
//
// - A register is the 128-bit number, so its bytes are reversed: guest word 0 = host lane 3, guest byte 0 = host byte 15.
//   Local store keeps the console's byte order.
// - An instruction takes the values of its operands and returns the new value of its target; loads and stores take the local store too. The interpreter (spu_step)
//   and the exact ("plain") version of translated code are made of nothing else. Control flow is not here but in the generated code and in spu_run.cpp.
// - The "quick" version of translated code also uses the shorter forms in spu::quick and the scalar twins further down. Each has a condition under which it gives the same
//   as the instruction; the translator proves it or has it tested while the code runs. tests/spu/quick.cpp compares them with the instructions.
// - Code runs with MXCSR = truncate, flush to zero, denormals are zero (enter_spu_float_mode). Single precision has no infinity and no NaN on the
//   SPU, exponent 255 is an ordinary number: results the host cannot represent are computed again in double precision.
// - Compile with -clang:-frounding-math, or constants are folded with the wrong rounding.
#pragma once
#include <tmx/ppu.h>
#include <intrin.h>

namespace tmx {
struct Spu; struct SpuProgram;
using SpuFn = u32(Spu& c, u8* __restrict ls, u32 pc);                      // returns the local store address to go on at
constexpr u32 kSpuExit = 0xFFFFFFFF, kSpuDepth = 400;

struct SpuKept { u32 pc; u64 r[2]; };                              // a function, and the registers that are right when it returns: bit n % 64 of r[n / 64]
struct SpuRepair { u32 at, was, is; };                                       // a mistake of the game that the translation has put right: where in the image, the word there and the right one
struct SpuPart { u32 at, file, bytes; };                                      // a segment: place in local store, place in the image, length
struct SpuProgram {
    const char* name; u32 kind;                                             // 0 ELF, 1 job, 2 policy module
    u32 lo, hi, entry; bool relocatable;                                    // code range and entry as linked
    u32 guest, bytes;                                                       // where its image stands in the game's memory
    SpuFn* const* table;                                                    // per word of [lo, hi): function that can be entered there, or null
    u32 file, run_count; const u32 (*runs)[2];                              // where `lo` stands in the image; the pieces that are code
    u32 kept_count; const SpuKept* kept;                            // job programs: functions that leave rubbish in registers nobody reads. The others leave every register as the SPU would
    u32 repair_count = 0; const SpuRepair* repairs = nullptr;
    u32 part_count = 0; const SpuPart* parts = nullptr;                      // only of an ELF file with code in several segments: they stand closer together in the file than in local store, so `file` holds for one of them alone
};
struct SpuUntil { u32 pc; SpuUntil* outer; };                               // where the runs that are under way end; pc kNowhere: the code to go back to is gone
constexpr u32 kNowhere = 0xFFFFFFFE, kUnwind = 0xFFFFFFFD, kSpuNested = 64;  // no addresses of the local store; runs inside runs before all of them are given up
#define TMX_SPU_MFC 1
struct SpuMfc { u32 lsa, eah, eal, size, tag, tag_mask, tag_update, stalled, atomic_value; bool tag_ready, atomic_ready; };   // what channels 16 to 27 hold. stalled: a bit for every tag whose list has stopped at a mark
struct Spu {
    V r[128];
    u8* ls; u32 bias, depth, fpscr, srr0; bool int_enabled, opened;                // opened: interrupts were shut and an instruction has just let them in
    struct { const SpuProgram* program; u32 bias, lo, hi; u64 used; } loaded[16]; u32 loaded_count; u64 clock;   // lo, hi: what is left of it in local store, others may have overwritten its beginning or end
    SpuUntil* until; u32 nested, resume;                                    // runs inside the outermost; where that one goes on after kUnwind
    void* thread;                                                           // the runtime's own
    u32 at, wait; u64 interpreted; u32 interpreted_at, patience;            // last channel instruction; instructions that were not translated. wait, patience: loops that go
    SpuMfc mfc;                                                             // round in the plain version of a function before it tries the quick one again
};
static_assert(sizeof(Spu) == 2704 && offsetof(Spu, mfc) == 2656 && offsetof(Spu, interpreted) == 2640);   // the runtime and spu.lib may have been compiled at different times

// ---- provided by the runtime
u32 spu_read_channel(Spu& c, u8* ls, u32 channel);                          // blocks where the console would
u32 spu_channel_count(Spu& c, u8* ls, u32 channel);
void spu_write_channel(Spu& c, u8* ls, u32 channel, u32 value);
void spu_command(Spu& c, u8* ls, u32 op);                                   // channel 21
// The channels of transfers in translated code, where the channel is a constant: only storing and loading, no call. Anything out of the ordinary goes the long way
#ifdef TMX_SPU_EVERY_CHANNEL                                                // tests that stand in for the runtime and want to see every one
TM_INLINE void spu_out(Spu& c, u8* __restrict ls, u32 k, u32 x) { spu_write_channel(c, ls, k, x); }
TM_INLINE u32 spu_in(Spu& c, u8* __restrict ls, u32 k) { return spu_read_channel(c, ls, k); }
#else
TM_INLINE void spu_out(Spu& c, u8* __restrict ls, u32 k, u32 x) {
    switch (k) { case 16: c.mfc.lsa = x; return; case 17: c.mfc.eah = x; return; case 18: c.mfc.eal = x; return; case 19: c.mfc.size = x & 0x7FFF; return; case 20: c.mfc.tag = x; return; case 22: c.mfc.tag_mask = x; return; case 23: c.mfc.tag_update = x; c.mfc.tag_ready = true; return; case 21: spu_command(c, ls, x); return; }
    spu_write_channel(c, ls, k, x);
}
TM_INLINE u32 spu_in(Spu& c, u8* __restrict ls, u32 k) {
    if (k == 24 && c.mfc.tag_ready && !c.mfc.stalled) [[likely]] { c.mfc.tag_ready = false; return c.mfc.tag_mask; }
    if (k == 27 && c.mfc.atomic_ready) [[likely]] { c.mfc.atomic_ready = false; return c.mfc.atomic_value; }
    return spu_read_channel(c, ls, k);
}
#endif
u32 spu_stop(Spu& c, u8* ls, u32 signal, u32 next);                         // next address, or kSpuExit
[[noreturn]] void spu_bad(Spu& c, u32 pc, const char* what);
bool spu_event_due(Spu& c, bool window);                                    // an event the program has asked for is there; window: the program has just let interrupts in
// ---- spu_run.cpp and the generated interpreter
u32 spu_run(Spu& c, u8* ls, u32 pc, u32 until);                             // runs until that address or kSpuExit
u32 spu_step(Spu& c, u8* ls, u32 pc);                                       // interprets one instruction
u32 spu_odd(Spu& c, u8* ls, u32 pc);                                        // interprets one instruction because a value is not what the translation counts on
u32 spu_call_outside(Spu& c, u8* ls, u32 pc, u32 back);
u32 spu_interrupt(Spu& c, u32 next, bool window);                           // where the program goes on: `next`, or 0 when an interrupt comes in between. Whoever gets something else than `next` returns it, down to spu_run
void spu_load(Spu& c, const SpuProgram* p, u32 at, u32 from = 0, u32 to = 0x40000);   // tells the runner that this program is in local store now, or its part in [from, to)
int spu_repair(const SpuProgram& p, u32 k, u8* memory, u32& there);          // puts repair k into the image in the game's memory: 1 done, 0 it was there already, -1 something else stands there (`there`)
void spu_overwritten(Spu& c, u32 k, u32 from, u32 to);                      // other code came to [from, to) of c.loaded[k]; may remove that entry

#ifdef TMX_SPLIT
extern const SpuProgram* const* kSpuList; extern u32 kSpuProgramCount;       // filled when tmx_code.dll has been loaded
#else
extern const SpuProgram* const kSpuList[]; extern const u32 kSpuProgramCount;
#endif
// A game of several programs has the SPU programs of all of them in the list, and those of two programs may lie at the same addresses: only the ones of the program that runs count, and those of the libraries behind `shared`
struct SpuOwn { u32 from = 0, to = ~0u, shared = ~0u; }; inline SpuOwn spu_own; inline bool spu_is_ours(u32 i) { return (i >= spu_own.from && i < spu_own.to) || i >= spu_own.shared; }


// The translated programs are compiled twice, for AVX2 and for AVX-512 with VBMI; spu_programs.cpp picks one when the program starts. Whatever is compiled for both must not get
// one name, or the linker keeps either: that is what SPU_ISA is for
#ifdef __AVX512VBMI__
#define SPU_ISA wide
#else
#define SPU_ISA narrow
#endif
// AVX-512 F, DQ, BW, VL and VBMI, and a system that saves its registers
TM_INLINE bool spu_can_wide() {
    int r[4]; __cpuid(r, 0); if (r[0] < 7) return false; __cpuid(r, 1); if (!(r[2] >> 27 & 1)) return false;
    u32 low, high; __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0)); (void)high; if ((low & 0xE6) != 0xE6) return false;
    __cpuidex(r, 7, 0); constexpr u32 need = 1u << 16 | 1u << 17 | 1u << 30 | 1u << 31; return ((u32)r[1] & need) == need && r[2] >> 1 & 1;
}
namespace spu { inline namespace SPU_ISA {
TM_INLINE V i32(u32 x) { return _mm_set1_epi32((int)x); }
TM_INLINE V i16(u32 x) { return _mm_set1_epi16((short)x); }
TM_INLINE V i8(u32 x) { return _mm_set1_epi8((char)x); }
TM_INLINE V zero() { return _mm_setzero_si128(); }
#ifdef __AVX512VL__
TM_INLINE V hidden(V x) { __asm__("" : "+v"(x)); return x; }                // the same value, but the compiler does not know that any more (tools/spu/translate.py says why)
#else
TM_INLINE V hidden(V x) { __asm__("" : "+x"(x)); return x; }
#endif
TM_INLINE V ones() { return _mm_set1_epi32(-1); }
TM_INLINE V vnot(V x) { return _mm_xor_si128(x, ones()); }
TM_INLINE V quad(u64 high, u64 low) { return _mm_set_epi64x((s64)high, (s64)low); }
TM_INLINE bool same(V x, V y) { V d = _mm_xor_si128(x, y); return _mm_testz_si128(d, d); }
TM_INLINE V word0(u32 x) { return _mm_set_epi32((int)x, 0, 0, 0); }
TM_INLINE u32 w0(V x) { return (u32)_mm_extract_epi32(x, 3); }
TM_INLINE u32 w0(const Spu& c, u32 n) { return w0(c.r[n]); }
TM_INLINE u32 go(V x) { return w0(x) & 0x3FFFC; }                         // a branch target
constexpr u32 kLs = 0x3FFF0;

// ---- memory
TM_INLINE V load(const u8* ls, u32 at) { return rev(_mm_load_si128((const V*)(ls + (at & kLs)))); }
TM_INLINE void store(u8* ls, u32 at, V x) { _mm_store_si128((V*)(ls + (at & kLs)), rev(x)); }
TM_INLINE V lqd(const u8* ls, V a, s32 i) { return load(ls, w0(a) + i * 16); }
TM_INLINE V lqx(const u8* ls, V a, V b) { return load(ls, w0(a) + w0(b)); }
TM_INLINE V lqa(const u8* ls, u32 at) { return load(ls, at); }               // lqr too
TM_INLINE void stqd(u8* ls, V t, V a, s32 i) { store(ls, w0(a) + i * 16, t); }
TM_INLINE void stqx(u8* ls, V t, V a, V b) { store(ls, w0(a) + w0(b), t); }
TM_INLINE void stqa(u8* ls, V t, u32 at) { store(ls, at, t); }

// ---- byte and bit moves over the whole register. n: bytes
alignas(16) inline constexpr s8 kSlide[80] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
alignas(16) inline constexpr s8 kTurn[32] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
TM_INLINE V up_bytes(V x, u32 n) { return _mm_shuffle_epi8(x, _mm_loadu_si128((const V*)(kSlide + 32 - (n & 31)))); }
TM_INLINE V down_bytes(V x, u32 n) { return _mm_shuffle_epi8(x, _mm_loadu_si128((const V*)(kSlide + 32 + (n & 31)))); }
TM_INLINE V turn_bytes(V x, u32 n) { return _mm_shuffle_epi8(x, _mm_loadu_si128((const V*)(kTurn + (16 - (n & 15)) % 16))); }
TM_INLINE V up_bits(V x, u32 n) { return _mm_or_si128(_mm_slli_epi64(x, (int)n), _mm_srl_epi64(_mm_slli_si128(x, 8), _mm_cvtsi32_si128((int)(64 - n)))); }
TM_INLINE V down_bits(V x, u32 n) { return _mm_or_si128(_mm_srli_epi64(x, (int)n), _mm_sll_epi64(_mm_srli_si128(x, 8), _mm_cvtsi32_si128((int)(64 - n)))); }
TM_INLINE V turn_bits(V x, u32 n) { return _mm_or_si128(_mm_slli_epi64(x, (int)n), _mm_srl_epi64(_mm_shuffle_epi32(x, 0x4E), _mm_cvtsi32_si128((int)(64 - n)))); }
TM_INLINE V shlqby(V a, V b) { return up_bytes(a, w0(b)); }
TM_INLINE V shlqbyi(V a, s32 i) { return up_bytes(a, (u32)i); }
TM_INLINE V shlqbybi(V a, V b) { return up_bytes(a, w0(b) >> 3); }
TM_INLINE V rotqby(V a, V b) { return turn_bytes(a, w0(b)); }
TM_INLINE V rotqbyi(V a, s32 i) { return turn_bytes(a, (u32)i); }
TM_INLINE V rotqbybi(V a, V b) { return turn_bytes(a, w0(b) >> 3); }
TM_INLINE V rotqmby(V a, V b) { return down_bytes(a, 0u - w0(b)); }
TM_INLINE V rotqmbyi(V a, s32 i) { return down_bytes(a, 0u - (u32)i); }
TM_INLINE V rotqmbybi(V a, V b) { return down_bytes(a, 0u - (w0(b) >> 3)); }
TM_INLINE V shlqbi(V a, V b) { return up_bits(a, w0(b) & 7); }
TM_INLINE V shlqbii(V a, s32 i) { return up_bits(a, (u32)i & 7); }
TM_INLINE V rotqbi(V a, V b) { return turn_bits(a, w0(b) & 7); }
TM_INLINE V rotqbii(V a, s32 i) { return turn_bits(a, (u32)i & 7); }
TM_INLINE V rotqmbi(V a, V b) { return down_bits(a, (0u - w0(b)) & 7); }
TM_INLINE V rotqmbii(V a, s32 i) { return down_bits(a, (0u - (u32)i) & 7); }
#ifdef __AVX512VBMI__
TM_INLINE V shufb(V a, V b, V k) {
    V s = _mm_set_epi8(0, 0, 0, 0, 0, 0, 0, 0, (char)0x80, (char)0xFF, 0, 0, 0, 0, 0, 0);
    return _mm_mask_shuffle_epi8(_mm_permutex2var_epi8(a, _mm_xor_si128(k, i8(15)), b), _mm_movepi8_mask(k), s, _mm_and_si128(_mm_srli_epi16(k, 5), i8(7)));
}
#else
TM_INLINE V shufb(V a, V b, V k) {
    V x = k, low = _mm_xor_si128(_mm_and_si128(x, i8(15)), i8(15)), y = _mm_blendv_epi8(_mm_shuffle_epi8(a, low), _mm_shuffle_epi8(b, low), _mm_slli_epi16(x, 3));
    V s = _mm_shuffle_epi8(_mm_set_epi8(0, 0, 0, 0, 0, 0, 0, 0, (char)0x80, (char)0xFF, 0, 0, 0, 0, 0, 0), _mm_and_si128(_mm_srli_epi16(x, 5), i8(7)));
    return _mm_blendv_epi8(y, s, x);
}
#endif
struct Inserts { alignas(16) u8 x[4][16][16]; };                            // the shuffles that put an element of 1, 2, 4 or 8 bytes at a byte address
constexpr Inserts inserts() {
    Inserts o{}; for (u32 k = 0; k < 4; k++) for (u32 at = 0; at < 16; at++) { u32 n = 1u << k, p = 16 - n - (at & ~(n - 1)); for (u32 i = 0; i < 16; i++) o.x[k][at][i] = (u8)(i >= p && i < p + n ? (k == 0 ? 3 : k == 1 ? 3 - (i - p) : k == 2 ? 3 - (i - p) : 7 - (i - p)) : 31 - i); } return o;
}
inline constexpr Inserts kInserts = inserts();
TM_INLINE V insert_mask(u32 at, u32 size) { return _mm_load_si128((const V*)kInserts.x[size == 1 ? 0 : size == 2 ? 1 : size == 4 ? 2 : 3][at & 15]); }
TM_INLINE V cbd(V a, s32 i) { return insert_mask(w0(a) + i, 1); }
TM_INLINE V chd(V a, s32 i) { return insert_mask(w0(a) + i, 2); }
TM_INLINE V cwd(V a, s32 i) { return insert_mask(w0(a) + i, 4); }
TM_INLINE V cdd(V a, s32 i) { return insert_mask(w0(a) + i, 8); }
TM_INLINE V cbx(V a, V b) { return insert_mask(w0(a) + w0(b), 1); }
TM_INLINE V chx(V a, V b) { return insert_mask(w0(a) + w0(b), 2); }
TM_INLINE V cwx(V a, V b) { return insert_mask(w0(a) + w0(b), 4); }
TM_INLINE V cdx(V a, V b) { return insert_mask(w0(a) + w0(b), 8); }

// ---- constants
TM_INLINE V byte_mask(u32 m) { V bit = _mm_set1_epi64x((s64)0x8040201008040201ull); return _mm_cmpeq_epi8(_mm_and_si128(_mm_shuffle_epi8(_mm_cvtsi32_si128((int)m), _mm_set_epi64x(0x0101010101010101, 0)), bit), bit); }
TM_INLINE V il(s32 i) { return i32((u32)i); }
TM_INLINE V ilh(s32 i) { return i16((u32)i); }
TM_INLINE V ilhu(s32 i) { return i32((u32)i << 16); }
TM_INLINE V iohl(V t, s32 i) { return _mm_or_si128(t, i32((u32)i & 0xFFFF)); }
TM_INLINE V ila(s32 i) { return i32((u32)i); }
TM_INLINE V fsmbi(s32 i) { return byte_mask((u32)i & 0xFFFF); }
TM_INLINE V fsmb(V a) { return byte_mask(w0(a) & 0xFFFF); }
TM_INLINE V fsmh(V a) { V bit = _mm_set_epi16(128, 64, 32, 16, 8, 4, 2, 1); return _mm_cmpeq_epi16(_mm_and_si128(i16(w0(a)), bit), bit); }
TM_INLINE V fsm(V a) { V bit = _mm_set_epi32(8, 4, 2, 1); return _mm_cmpeq_epi32(_mm_and_si128(i32(w0(a)), bit), bit); }
TM_INLINE V gb(V a) { return word0((u32)_mm_movemask_ps(_mm_castsi128_ps(_mm_slli_epi32(a, 31)))); }
TM_INLINE V gbh(V a) { V x = _mm_slli_epi16(a, 15); return word0((u32)_mm_movemask_epi8(_mm_packs_epi16(x, zero())) & 0xFF); }
TM_INLINE V gbb(V a) { return word0((u32)_mm_movemask_epi8(_mm_slli_epi16(a, 7))); }

// ---- integers
TM_INLINE V low1(V x) { return _mm_and_si128(x, i32(1)); }
TM_INLINE V above_u32(V x, V y) { V s = i32(0x80000000); return _mm_cmpgt_epi32(_mm_xor_si128(x, s), _mm_xor_si128(y, s)); }
TM_INLINE V above_u16(V x, V y) { V s = i16(0x8000); return _mm_cmpgt_epi16(_mm_xor_si128(x, s), _mm_xor_si128(y, s)); }
TM_INLINE V above_u8(V x, V y) { V s = i8(0x80); return _mm_cmpgt_epi8(_mm_xor_si128(x, s), _mm_xor_si128(y, s)); }
TM_INLINE V ah(V a, V b) { return _mm_add_epi16(a, b); }
TM_INLINE V ahi(V a, s32 i) { return _mm_add_epi16(a, i16((u32)i)); }
// "a" is taken by the parameter, so the word forms carry a w
TM_INLINE V aw(V a, V b) { return _mm_add_epi32(a, b); }
TM_INLINE V ai(V a, s32 i) { return _mm_add_epi32(a, i32((u32)i)); }
TM_INLINE V sfh(V a, V b) { return _mm_sub_epi16(b, a); }
TM_INLINE V sfhi(V a, s32 i) { return _mm_sub_epi16(i16((u32)i), a); }
TM_INLINE V sf(V a, V b) { return _mm_sub_epi32(b, a); }
TM_INLINE V sfi(V a, s32 i) { return _mm_sub_epi32(i32((u32)i), a); }
TM_INLINE V addx(V a, V b, V t) { return _mm_add_epi32(_mm_add_epi32(a, b), low1(t)); }
TM_INLINE V sfx(V a, V b, V t) { return _mm_sub_epi32(_mm_sub_epi32(b, a), _mm_xor_si128(low1(t), i32(1))); }
TM_INLINE V cg(V a, V b) { return _mm_srli_epi32(above_u32(a, _mm_add_epi32(a, b)), 31); }
TM_INLINE V cgx(V a, V b, V t) { V x = _mm_add_epi32(a, b), y = _mm_add_epi32(x, low1(t)); return _mm_srli_epi32(_mm_or_si128(above_u32(a, x), above_u32(x, y)), 31); }
TM_INLINE V bg(V a, V b) { return _mm_add_epi32(above_u32(a, b), i32(1)); }
TM_INLINE V bgx(V a, V b, V t) { V eq = _mm_and_si128(_mm_cmpeq_epi32(a, b), low1(t)); return _mm_or_si128(eq, _mm_srli_epi32(above_u32(b, a), 31)); }
TM_INLINE V mpy(V a, V b) { V m = i32(0xFFFF); return _mm_madd_epi16(_mm_and_si128(a, m), _mm_and_si128(b, m)); }
TM_INLINE V mpyi(V a, s32 i) { V m = i32(0xFFFF); return _mm_madd_epi16(_mm_and_si128(a, m), i32((u32)i & 0xFFFF)); }
TM_INLINE V mpyu(V a, V b) { V m = i32(0xFFFF); return _mm_mullo_epi32(_mm_and_si128(a, m), _mm_and_si128(b, m)); }
TM_INLINE V mpyui(V a, s32 i) { return _mm_mullo_epi32(_mm_and_si128(a, i32(0xFFFF)), i32((u32)i & 0xFFFF)); }
TM_INLINE V mpya(V a, V b, V k) { V m = i32(0xFFFF); return _mm_add_epi32(_mm_madd_epi16(_mm_and_si128(a, m), _mm_and_si128(b, m)), k); }
TM_INLINE V mpyh(V a, V b) { return _mm_slli_epi32(_mm_mullo_epi16(_mm_srli_epi32(a, 16), b), 16); }
TM_INLINE V mpys(V a, V b) { V m = i32(0xFFFF); return _mm_srai_epi32(_mm_madd_epi16(_mm_and_si128(a, m), _mm_and_si128(b, m)), 16); }
TM_INLINE V mpyhh(V a, V b) { return _mm_madd_epi16(_mm_srli_epi32(a, 16), _mm_srli_epi32(b, 16)); }
TM_INLINE V mpyhha(V a, V b, V t) { return _mm_add_epi32(_mm_madd_epi16(_mm_srli_epi32(a, 16), _mm_srli_epi32(b, 16)), t); }
TM_INLINE V mpyhhu(V a, V b) { return _mm_mullo_epi32(_mm_srli_epi32(a, 16), _mm_srli_epi32(b, 16)); }
TM_INLINE V mpyhhau(V a, V b, V t) { return _mm_add_epi32(_mm_mullo_epi32(_mm_srli_epi32(a, 16), _mm_srli_epi32(b, 16)), t); }
TM_INLINE V clz(V a) { alignas(16) u32 x[4]; _mm_store_si128((V*)x, a); for (u32& y : x) y = _lzcnt_u32(y); return _mm_load_si128((V*)x); }
TM_INLINE V cntb(V a) { V m = i8(15), n = _mm_set_epi8(4, 3, 3, 2, 3, 2, 2, 1, 3, 2, 2, 1, 2, 1, 1, 0); return _mm_add_epi8(_mm_shuffle_epi8(n, _mm_and_si128(a, m)), _mm_shuffle_epi8(n, _mm_and_si128(_mm_srli_epi16(a, 4), m))); }
TM_INLINE V avgb(V a, V b) { return _mm_avg_epu8(a, b); }
TM_INLINE V absdb(V a, V b) { return _mm_or_si128(_mm_subs_epu8(a, b), _mm_subs_epu8(b, a)); }
TM_INLINE V sumb(V a, V b) { auto sum = [](V x) { V m = i16(0xFF); return _mm_madd_epi16(_mm_add_epi16(_mm_and_si128(x, m), _mm_srli_epi16(x, 8)), i16(1)); }; return _mm_or_si128(_mm_slli_epi32(sum(b), 16), sum(a)); }
TM_INLINE V xsbh(V a) { return _mm_srai_epi16(_mm_slli_epi16(a, 8), 8); }
TM_INLINE V xshw(V a) { return _mm_srai_epi32(_mm_slli_epi32(a, 16), 16); }
TM_INLINE V xswd(V a) { return _mm_cvtepi32_epi64(_mm_shuffle_epi32(a, 0x08)); }

// ---- logic
TM_INLINE V and_(V a, V b) { return _mm_and_si128(a, b); }
TM_INLINE V andc(V a, V b) { return _mm_andnot_si128(b, a); }
TM_INLINE V andbi(V a, s32 i) { return _mm_and_si128(a, i8((u32)i)); }
TM_INLINE V andhi(V a, s32 i) { return _mm_and_si128(a, i16((u32)i)); }
TM_INLINE V andi(V a, s32 i) { return _mm_and_si128(a, i32((u32)i)); }
TM_INLINE V or_(V a, V b) { return _mm_or_si128(a, b); }
TM_INLINE V orc(V a, V b) { return _mm_or_si128(a, vnot(b)); }
TM_INLINE V orbi(V a, s32 i) { return _mm_or_si128(a, i8((u32)i)); }
TM_INLINE V orhi(V a, s32 i) { return _mm_or_si128(a, i16((u32)i)); }
TM_INLINE V ori(V a, s32 i) { return _mm_or_si128(a, i32((u32)i)); }
TM_INLINE V orx(V a) { V x = _mm_or_si128(a, _mm_shuffle_epi32(a, 0x4E)); x = _mm_or_si128(x, _mm_shuffle_epi32(x, 0xB1)); return _mm_slli_si128(x, 12); }
TM_INLINE V xor_(V a, V b) { return _mm_xor_si128(a, b); }
TM_INLINE V xorbi(V a, s32 i) { return _mm_xor_si128(a, i8((u32)i)); }
TM_INLINE V xorhi(V a, s32 i) { return _mm_xor_si128(a, i16((u32)i)); }
TM_INLINE V xori(V a, s32 i) { return _mm_xor_si128(a, i32((u32)i)); }
TM_INLINE V nand(V a, V b) { return vnot(_mm_and_si128(a, b)); }
TM_INLINE V nor(V a, V b) { return vnot(_mm_or_si128(a, b)); }
TM_INLINE V eqv(V a, V b) { return vnot(_mm_xor_si128(a, b)); }
TM_INLINE V selb(V a, V b, V k) { return _mm_or_si128(_mm_and_si128(k, b), _mm_andnot_si128(k, a)); }

// ---- shifts by element. The right shifts take the negative count
TM_INLINE V sh16(V x, V n, int how) { // n: count per halfword, 0..31
    __m256i y = how == 2 ? _mm256_cvtepi16_epi32(x) : _mm256_cvtepu16_epi32(x), m = _mm256_cvtepu16_epi32(n);
    y = how == 0 ? _mm256_and_si256(_mm256_sllv_epi32(y, m), _mm256_set1_epi32(0xFFFF)) : how == 1 ? _mm256_srlv_epi32(y, m) : _mm256_and_si256(_mm256_srav_epi32(y, m), _mm256_set1_epi32(0xFFFF));
    return _mm_packus_epi32(_mm256_castsi256_si128(y), _mm256_extracti128_si256(y, 1));
}
TM_INLINE V minus16(V x) { return _mm_sub_epi16(zero(), x); }
TM_INLINE V minus32(V x) { return _mm_sub_epi32(zero(), x); }
TM_INLINE V shl(V a, V b) { return _mm_sllv_epi32(a, _mm_and_si128(b, i32(63))); }
TM_INLINE V shli(V a, s32 i) { return _mm_slli_epi32(a, i & 63); }
TM_INLINE V rotm(V a, V b) { return _mm_srlv_epi32(a, _mm_and_si128(minus32(b), i32(63))); }
TM_INLINE V rotmi(V a, s32 i) { return _mm_srli_epi32(a, -i & 63); }
TM_INLINE V rotma(V a, V b) { return _mm_srav_epi32(a, _mm_and_si128(minus32(b), i32(63))); }
TM_INLINE V rotmai(V a, s32 i) { return _mm_srai_epi32(a, -i & 63); }
TM_INLINE V rot(V a, V b) { V n = _mm_and_si128(b, i32(31)); return _mm_or_si128(_mm_sllv_epi32(a, n), _mm_srlv_epi32(a, _mm_sub_epi32(i32(32), n))); }
TM_INLINE V roti(V a, s32 i) { return _mm_or_si128(_mm_slli_epi32(a, i & 31), _mm_srli_epi32(a, 32 - (i & 31))); }
TM_INLINE V shlh(V a, V b) { return sh16(a, _mm_and_si128(b, i16(31)), 0); }
TM_INLINE V shlhi(V a, s32 i) { return _mm_slli_epi16(a, i & 31); }
TM_INLINE V rothm(V a, V b) { return sh16(a, _mm_and_si128(minus16(b), i16(31)), 1); }
TM_INLINE V rothmi(V a, s32 i) { return _mm_srli_epi16(a, -i & 31); }
TM_INLINE V rotmah(V a, V b) { return sh16(a, _mm_and_si128(minus16(b), i16(31)), 2); }
TM_INLINE V rotmahi(V a, s32 i) { return _mm_srai_epi16(a, -i & 31); }
TM_INLINE V roth(V a, V b) { V n = _mm_and_si128(b, i16(15)); return _mm_or_si128(sh16(a, n, 0), sh16(a, _mm_sub_epi16(i16(16), n), 1)); }
TM_INLINE V rothi(V a, s32 i) { return _mm_or_si128(_mm_slli_epi16(a, i & 15), _mm_srli_epi16(a, 16 - (i & 15))); }

// ---- comparisons
TM_INLINE V ceqb(V a, V b) { return _mm_cmpeq_epi8(a, b); }
TM_INLINE V ceqbi(V a, s32 i) { return _mm_cmpeq_epi8(a, i8((u32)i)); }
TM_INLINE V ceqh(V a, V b) { return _mm_cmpeq_epi16(a, b); }
TM_INLINE V ceqhi(V a, s32 i) { return _mm_cmpeq_epi16(a, i16((u32)i)); }
TM_INLINE V ceq(V a, V b) { return _mm_cmpeq_epi32(a, b); }
TM_INLINE V ceqi(V a, s32 i) { return _mm_cmpeq_epi32(a, i32((u32)i)); }
TM_INLINE V cgtb(V a, V b) { return _mm_cmpgt_epi8(a, b); }
TM_INLINE V cgtbi(V a, s32 i) { return _mm_cmpgt_epi8(a, i8((u32)i)); }
TM_INLINE V cgth(V a, V b) { return _mm_cmpgt_epi16(a, b); }
TM_INLINE V cgthi(V a, s32 i) { return _mm_cmpgt_epi16(a, i16((u32)i)); }
TM_INLINE V cgt(V a, V b) { return _mm_cmpgt_epi32(a, b); }
TM_INLINE V cgti(V a, s32 i) { return _mm_cmpgt_epi32(a, i32((u32)i)); }
TM_INLINE V clgtb(V a, V b) { return above_u8(a, b); }
TM_INLINE V clgtbi(V a, s32 i) { return above_u8(a, i8((u32)i)); }
TM_INLINE V clgth(V a, V b) { return above_u16(a, b); }
TM_INLINE V clgthi(V a, s32 i) { return above_u16(a, i16((u32)i)); }
TM_INLINE V clgt(V a, V b) { return above_u32(a, b); }
TM_INLINE V clgti(V a, s32 i) { return above_u32(a, i32((u32)i)); }
// halt if: translated code and the interpreter test the condition
TM_INLINE bool heq(V a, V b) { return w0(a) == w0(b); }
TM_INLINE bool hgt(V a, V b) { return (s32)w0(a) > (s32)w0(b); }
TM_INLINE bool hlgt(V a, V b) { return w0(a) > w0(b); }
TM_INLINE bool heqi(V a, s32 i) { return w0(a) == (u32)i; }
TM_INLINE bool hgti(V a, s32 i) { return (s32)w0(a) > i; }
TM_INLINE bool hlgti(V a, s32 i) { return w0(a) > (u32)i; }

// ---- single precision
TM_INLINE __m256d wide(V x) { // every bit pattern as the number the SPU sees
    __m256i y = _mm256_cvtepu32_epi64(x), m = _mm256_and_si256(y, _mm256_set1_epi64x(0x7FFFFFFF)), d = _mm256_add_epi64(_mm256_slli_epi64(m, 29), _mm256_set1_epi64x(896ll << 52));
    d = _mm256_and_si256(d, _mm256_cmpgt_epi64(m, _mm256_set1_epi64x(0x7FFFFF)));
    return _mm256_castsi256_pd(_mm256_or_si256(d, _mm256_slli_epi64(_mm256_srli_epi64(y, 31), 63)));
}
TM_INLINE V narrow(__m256d x) { // truncates; too small becomes +0, too large the largest number
    __m256i y = _mm256_castpd_si256(x), m = _mm256_and_si256(y, _mm256_set1_epi64x(0x7FFFFFFFFFFFFFFF)), s = _mm256_slli_epi64(_mm256_srli_epi64(y, 63), 31);
    __m256i r = _mm256_sub_epi64(_mm256_srli_epi64(m, 29), _mm256_set1_epi64x(896ll << 23)), big = _mm256_cmpgt_epi64(m, _mm256_set1_epi64x((1152ll << 52) - 1)), ok = _mm256_cmpgt_epi64(m, _mm256_set1_epi64x((897ll << 52) - 1));
    r = _mm256_and_si256(_mm256_or_si256(_mm256_blendv_epi8(r, _mm256_set1_epi64x(0x7FFFFFFF), big), s), ok);
    return _mm256_castsi256_si128(_mm256_permutevar8x32_epi32(r, _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6)));
}
__declspec(noinline) inline V exact_fma(V x, V y, V z) { return narrow(_mm256_fmadd_pd(wide(x), wide(y), wide(z))); }
__declspec(noinline) inline V exact_add(V x, V y) { return narrow(_mm256_add_pd(wide(x), wide(y))); }
__declspec(noinline) inline V exact_mul(V x, V y) { return narrow(_mm256_mul_pd(wide(x), wide(y))); }
TM_INLINE bool fits(__m128 r) { return !_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(_mm_and_si128(vi(r), i32(0x7FFFFFFF)), i32(0x7F7FFFFE)))); }
TM_INLINE V plus_zero(__m128 r) { return vi(_mm_and_ps(r, _mm_cmpneq_ps(r, _mm_setzero_ps()))); }
TM_INLINE V flip(V x) { return _mm_xor_si128(x, i32(0x80000000)); }
TM_INLINE V add(V x, V y) { __m128 r = _mm_add_ps(vf(x), vf(y)); if (fits(r)) [[likely]] return plus_zero(r); return exact_add(x, y); }
TM_INLINE V fused(V x, V y, V z) { __m128 r = _mm_fmadd_ps(vf(x), vf(y), vf(z)); if (fits(r)) [[likely]] return plus_zero(r); return exact_fma(x, y, z); }
TM_INLINE V fa(V a, V b) { return add(a, b); }
TM_INLINE V fs(V a, V b) { return add(a, flip(b)); }
TM_INLINE V fm(V a, V b) { __m128 r = _mm_mul_ps(vf(a), vf(b)); return fits(r) ? plus_zero(r) : exact_mul(a, b); }
TM_INLINE V fma(V a, V b, V k) { return fused(a, b, k); }
TM_INLINE V fms(V a, V b, V k) { return fused(a, b, flip(k)); }
TM_INLINE V fnms(V a, V b, V k) { return fused(flip(a), b, k); }
TM_INLINE V magnitude(V x) { V m = _mm_and_si128(x, i32(0x7FFFFFFF)); return _mm_and_si128(m, _mm_cmpgt_epi32(m, i32(0x7FFFFF))); }
TM_INLINE V order(V x) { V m = magnitude(x), s = _mm_srai_epi32(x, 31); return _mm_sub_epi32(_mm_xor_si128(m, s), s); }
TM_INLINE V fceq(V a, V b) { return _mm_cmpeq_epi32(order(a), order(b)); }
TM_INLINE V fcmeq(V a, V b) { return _mm_cmpeq_epi32(magnitude(a), magnitude(b)); }
TM_INLINE V fcgt(V a, V b) { return _mm_cmpgt_epi32(order(a), order(b)); }
TM_INLINE V fcmgt(V a, V b) { return _mm_cmpgt_epi32(magnitude(a), magnitude(b)); }
TM_INLINE V scale_down(__m128 x, u32 n) { V r = _mm_sub_epi32(vi(x), i32(n << 23)); V e = _mm_and_si128(vi(x), i32(0x7F800000)); return _mm_and_si128(r, _mm_cmpgt_epi32(e, i32(n << 23))); }
TM_INLINE V csflt(V a, s32 i) { return scale_down(_mm_cvtepi32_ps(a), (u32)(155 - i) & 127); }
TM_INLINE V cuflt(V a, s32 i) { __m256d d = _mm256_add_pd(_mm256_cvtepi32_pd(_mm_xor_si128(a, i32(0x80000000))), _mm256_set1_pd(2147483648.0)); return scale_down(_mm256_cvtpd_ps(d), (u32)(155 - i) & 127); }
TM_INLINE __m256d times2(V x, u32 n) { return _mm256_mul_pd(wide(x), _mm256_castsi256_pd(_mm256_set1_epi64x((s64)(1023 + n) << 52))); }
TM_INLINE V cflts(V a, s32 i) { __m256d d = times2(a, (u32)(173 - i) & 127); return _mm256_cvttpd_epi32(_mm256_max_pd(_mm256_min_pd(d, _mm256_set1_pd(2147483647.0)), _mm256_set1_pd(-2147483648.0))); }
TM_INLINE V cfltu(V a, s32 i) { __m256d d = _mm256_max_pd(_mm256_min_pd(times2(a, (u32)(173 - i) & 127), _mm256_set1_pd(4294967295.0)), _mm256_setzero_pd()); d = _mm256_round_pd(d, _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC); return _mm_xor_si128(_mm256_cvttpd_epi32(_mm256_sub_pd(d, _mm256_set1_pd(2147483648.0))), i32(0x80000000)); }

// Estimates: a 13-bit base and a 10-bit slope that fi multiplies with the low 19 bits of the operand. The ISA leaves the table to the
// processor. These are fitted lines, not the Cell's own values: results that use them can differ from a console in the last bits.
struct Estimates { alignas(64) u32 re[32], rsqrt[64], re2[32], rsqrt2[64]; };   // ..2: the base already where fi wants it
constexpr double root(double x) { double r = x; for (int n = 0; n < 60; n++) r = (r + x / r) / 2; return r; }
constexpr u32 line(double left, double middle, double right, bool upper) {
    double slope = (left - right) * 2 * 8192; u32 s = (u32)(slope + 0.5); if (s > 1023) s = 1023;
    double base = left - ((left + right) / 2 - middle) / 2 + (upper ? s / 16384.0 : 0.0); double n = (base - 1) * 8192 + 0.5; u32 k = n < 0 ? 0 : (u32)n; return (k > 8191 ? 8191 : k) << 10 | s;
}
constexpr Estimates fit() {
    Estimates e{};
    for (u32 n = 0; n < 32; n++) { auto g = [](double f) { return 2 / (1 + f); }; e.re[n] = line(g(n / 32.0), g((n + 0.5) / 32), g((n + 1) / 32.0), n & 1); }
    for (u32 n = 0; n < 64; n++) { double q = n & 32 ? 1 : 2; auto g = [q](double f) { return 2 / root(q * (1 + f)); }; u32 k = n & 31; e.rsqrt[n] = line(g(k / 32.0), g((k + 0.5) / 32), g((k + 1) / 32.0), k & 1); } // bit 5: odd exponent field, an even power of two
    for (u32 n = 0; n < 32; n++) e.re2[n] = e.re[n] >> 10 << 19 | (e.re[n] & 1023);
    for (u32 n = 0; n < 64; n++) e.rsqrt2[n] = e.rsqrt[n] >> 10 << 19 | (e.rsqrt[n] & 1023);
    return e;
}
inline constexpr Estimates kEstimates = fit();
#ifdef __AVX512VBMI__
TM_INLINE V look32(const u32* t, V n) { return _mm512_castsi512_si128(_mm512_permutex2var_epi32(_mm512_load_si512(t), _mm512_castsi128_si512(n), _mm512_load_si512(t + 16))); }   // by the low 5 bits of n
TM_INLINE V look64(const u32* t, V n) { return _mm_mask_blend_epi32(_mm_test_epi32_mask(n, i32(32)), look32(t, n), look32(t + 32, n)); }
#else
TM_INLINE V look32(const u32* t, V n) {
    __m256i k = _mm256_castsi128_si256(n); auto part = [&](u32 p) { return _mm256_castps256_ps128(_mm256_permutevar8x32_ps(_mm256_load_ps((const float*)t + 8 * p), k)); }; __m128 k3 = vf(_mm_slli_epi32(n, 28)), k4 = vf(_mm_slli_epi32(n, 27));
    return vi(_mm_blendv_ps(_mm_blendv_ps(part(0), part(1), k3), _mm_blendv_ps(part(2), part(3), k3), k4));
}
TM_INLINE V look64(const u32* t, V n) { n = _mm_and_si128(n, i32(63)); u64 x = (u64)_mm_cvtsi128_si64(n), y = (u64)_mm_extract_epi64(n, 1); return _mm_insert_epi32(_mm_insert_epi32(_mm_insert_epi32(_mm_cvtsi32_si128((int)t[(u32)x]), (int)t[x >> 32], 1), (int)t[(u32)y], 2), (int)t[y >> 32], 3); }
#endif
TM_INLINE V frest(V a) {
    V e = _mm_and_si128(a, i32(0x7F800000)), s = _mm_and_si128(a, i32(0x80000000)), r = _mm_or_si128(_mm_or_si128(s, _mm_sub_epi32(i32(253u << 23), e)), look32(kEstimates.re, _mm_srli_epi32(a, 18)));
    return _mm_blendv_epi8(_mm_andnot_si128(_mm_cmpgt_epi32(e, i32(252u << 23)), r), _mm_or_si128(s, i32(0x7F800000)), _mm_cmpeq_epi32(e, zero()));
}
TM_INLINE V frsqest(V a) {
    V e = _mm_and_si128(_mm_srli_epi32(a, 23), i32(255)), k = _mm_sub_epi32(i32(126), _mm_srai_epi32(_mm_sub_epi32(e, i32(127)), 1)), r = _mm_or_si128(_mm_slli_epi32(k, 23), look64(kEstimates.rsqrt, _mm_srli_epi32(a, 18)));
    return _mm_blendv_epi8(r, i32(0x7F800000), _mm_cmpeq_epi32(e, zero()));
}
TM_INLINE V fi(V a, V b) {
    V y = _mm_and_si128(a, i32(0x7FFFF)), base = _mm_slli_epi32(b, 9), step = _mm_and_si128(b, i32(0x3FF)); base = _mm_and_si128(base, i32(0xFFF80000));
    V p = _mm_mullo_epi32(step, y), f = _mm_sub_epi32(base, p), under = above_u32(p, base), e = _mm_add_epi32(_mm_and_si128(b, i32(0x7F800000)), _mm_and_si128(under, i32(0xFF800000)));
    f = _mm_srli_epi32(_mm_blendv_epi8(f, _mm_add_epi32(f, f), under), 9); V ok = _mm_and_si128(_mm_cmpgt_epi32(e, zero()), _mm_cmpgt_epi32(_mm_and_si128(b, i32(0x7F800000)), zero()));
    return _mm_and_si128(_mm_or_si128(_mm_or_si128(e, f), _mm_and_si128(b, i32(0x80000000))), ok);
}

// ---- Shorter forms for what the translator knows about the operands (tools/spu/translate.py). Each gives the same as the instruction above when its condition
// holds; tests/spu/run.py compares them.
// "raw": the register's value is canon(x). A result -0 of the host stands for the SPU's 0; whoever looks at the bits calls canon first. No lane is denormal.
TM_INLINE V canon(V x) { return vi(_mm_add_ps(vf(x), _mm_setzero_ps())); }  // -0 + 0 is 0 when rounding towards zero
TM_INLINE V lined(V r, u32 s) { return _mm_add_epi32(r, _mm_set1_epi32((int)(s - w0(r)))); }   // all words moved on by as much as the first, which is s now
TM_INLINE u32 w0_raw(V x) { u32 y = w0(x); return y == 0x80000000 ? 0 : y; }
TM_INLINE V size(V x) { return _mm_and_si128(x, i32(0x7FFFFFFF)); }
TM_INLINE V worst(V x, V y) { return _mm_max_epi32(x, y); }                 // of sizes
TM_INLINE V large(V x, u32 e) { return _mm_cmpgt_epi32(x, i32(((e + 127) << 23) - 1)); }   // a lane of size 2^e or more
TM_INLINE bool any(V x) { return !_mm_testz_si128(x, x); }
namespace quick {
// operands, raw or not, with exponents that leave the result below 2^128; the result is raw
TM_INLINE V fa(V a, V b) { return vi(_mm_add_ps(vf(a), vf(b))); }
TM_INLINE V fs(V a, V b) { return vi(_mm_sub_ps(vf(a), vf(b))); }
TM_INLINE V fm(V a, V b) { return vi(_mm_mul_ps(vf(a), vf(b))); }
TM_INLINE V fma(V a, V b, V k) { return vi(_mm_fmadd_ps(vf(a), vf(b), vf(k))); }
TM_INLINE V fms(V a, V b, V k) { return vi(_mm_fmsub_ps(vf(a), vf(b), vf(k))); }
TM_INLINE V fnms(V a, V b, V k) { return vi(_mm_fnmadd_ps(vf(a), vf(b), vf(k))); }
// operands, raw or not, below 2^128
TM_INLINE __m128 fabs(V x) { return vf(size(x)); }
TM_INLINE V fceq(V a, V b) { return vi(_mm_cmpeq_ps(vf(a), vf(b))); }
TM_INLINE V fcmeq(V a, V b) { return vi(_mm_cmpeq_ps(fabs(a), fabs(b))); }
TM_INLINE V fcgt(V a, V b) { return vi(_mm_cmpgt_ps(vf(a), vf(b))); }
TM_INLINE V fcmgt(V a, V b) { return vi(_mm_cmpgt_ps(fabs(a), fabs(b))); }
TM_INLINE V csflt(V a, s32 i) { __m128 x = _mm_cvtepi32_ps(a); return vi(i == 155 ? x : _mm_mul_ps(x, _mm_castsi128_ps(i32((u32)(127 - (155 - i)) << 23)))); }   // i from 29 to 155
TM_INLINE V cflts(V a, s32 i) { __m128 x = _mm_mul_ps(vf(a), _mm_castsi128_ps(i32((u32)(127 + (173 - i)) << 23))); return _mm_xor_si128(_mm_cvttps_epi32(x), vi(_mm_cmpge_ps(x, _mm_set1_ps(2147483648.0f)))); }   // i from 46 to 173
TM_INLINE V cflts_small(V a, s32 i) { return _mm_cvttps_epi32(_mm_mul_ps(vf(a), _mm_castsi128_ps(i32((u32)(127 + (173 - i)) << 23)))); }   // and the result below 2^31
TM_INLINE V selb(V a, V b, V k) { return _mm_blendv_epi8(a, b, k); }        // every byte of k is 0 or 255
// every byte of k is below 128, or from 128 to 191 (that gives zero)
#ifdef __AVX512VBMI__
TM_INLINE V shufb(V a, V b, V k) { return _mm_maskz_permutex2var_epi8(_mm_testn_epi8_mask(k, i8(-128)), a, _mm_xor_si128(k, i8(15)), b); }
TM_INLINE V shufb_low(V a, V b, V k) { return _mm_permutex2var_epi8(a, _mm_xor_si128(k, i8(15)), b); }   // all below 128
#else
TM_INLINE V shufb(V a, V b, V k) { V n = _mm_xor_si128(k, i8(15)); return _mm_blendv_epi8(_mm_shuffle_epi8(a, n), _mm_shuffle_epi8(b, n), _mm_slli_epi16(k, 3)); }
TM_INLINE V shufb_low(V a, V b, V k) { return shufb(a, b, k); }
#endif
}
// "a, b known": what the translator makes of a constant mask: m, n take bytes from a and b by host number, 128: zero
namespace quick {
TM_INLINE V pick(V a, V m) { return _mm_shuffle_epi8(a, m); }
TM_INLINE V pick(V a, V b, V m, V n) { return _mm_or_si128(_mm_shuffle_epi8(a, m), _mm_shuffle_epi8(b, n)); }
// fi(a, frest(a)) and fi(a, frsqest(a)), a raw or not and below 2^125, when the result is below 2^60: larger ones are also larger here, by which they are noticed. The difference
// of the base and the slope's share is never negative for these tables (tests/spu/run.py goes through all of them), so fi has nothing to shift
TM_INLINE V line_at(V a, V t) { return _mm_srli_epi32(_mm_sub_epi32(_mm_and_si128(t, i32(0xFFF80000)), _mm_mullo_epi32(_mm_and_si128(t, i32(0x3FF)), _mm_and_si128(a, i32(0x7FFFF)))), 9); }
TM_INLINE V rest_fi(V a) { return _mm_add_epi32(_mm_sub_epi32(i32(253u << 23), _mm_and_si128(a, i32(0xFF800000))), line_at(a, look32(kEstimates.re2, _mm_srli_epi32(a, 18)))); }
TM_INLINE V rsqest_fi(V a) { V k = _mm_sub_epi32(i32(126), _mm_srai_epi32(_mm_sub_epi32(_mm_and_si128(_mm_srli_epi32(a, 23), i32(255)), i32(127)), 1)); return _mm_add_epi32(_mm_slli_epi32(k, 23), line_at(a, look64(kEstimates.rsqrt2, _mm_srli_epi32(a, 18)))); }
#ifdef __AVX512VBMI__
TM_INLINE V cuflt(V a, s32 i) { __m128 x = _mm_cvtepu32_ps(a); return vi(i == 155 ? x : _mm_mul_ps(x, _mm_castsi128_ps(i32((u32)(127 - (155 - i)) << 23)))); }   // i from 29 to 155
TM_INLINE V cfltu(V a, s32 i) { return _mm_cvttps_epu32(_mm_max_ps(_mm_mul_ps(vf(a), _mm_castsi128_ps(i32((u32)(127 + (173 - i)) << 23))), _mm_setzero_ps())); }   // i from 46 to 173, a raw or not, below 2^128
#else
TM_INLINE V cuflt(V a, s32 i) { // both halves are exact, the sum is rounded once
    __m128 h = _mm_cvtepi32_ps(_mm_srli_epi32(a, 16)), l = _mm_cvtepi32_ps(_mm_blend_epi16(a, zero(), 0xAA)), x = _mm_fmadd_ps(h, _mm_set1_ps(65536.0f), l); return vi(i == 155 ? x : _mm_mul_ps(x, _mm_castsi128_ps(i32((u32)(127 - (155 - i)) << 23))));
}
TM_INLINE V cfltu(V a, s32 i) {
    __m128 x = _mm_max_ps(_mm_mul_ps(vf(a), _mm_castsi128_ps(i32((u32)(127 + (173 - i)) << 23))), _mm_setzero_ps()); V t = _mm_cvttps_epi32(x), u = _mm_cvttps_epi32(_mm_sub_ps(x, _mm_set1_ps(2147483648.0f)));
    return _mm_or_si128(_mm_or_si128(t, _mm_and_si128(u, _mm_srai_epi32(t, 31))), vi(_mm_cmpge_ps(x, _mm_set1_ps(4294967296.0f))));
}
#endif
TM_INLINE V cfltu_small(V a, s32 i) { return _mm_cvttps_epi32(_mm_max_ps(_mm_mul_ps(vf(a), _mm_castsi128_ps(i32((u32)(127 + (173 - i)) << 23))), _mm_setzero_ps())); }   // and the result below 2^31
}
// The first word alone, for addresses, counters and branch conditions
TM_INLINE u32 ai(u32 a, s32 i) { return a + (u32)i; }
TM_INLINE u32 aw(u32 a, u32 b) { return a + b; }
TM_INLINE u32 sf(u32 a, u32 b) { return b - a; }
TM_INLINE u32 sfi(u32 a, s32 i) { return (u32)i - a; }
TM_INLINE u32 and_(u32 a, u32 b) { return a & b; }
TM_INLINE u32 andc(u32 a, u32 b) { return a & ~b; }
TM_INLINE u32 andi(u32 a, s32 i) { return a & (u32)i; }
TM_INLINE u32 andbi(u32 a, s32 i) { return a & (u32)(i & 255) * 0x01010101; }
TM_INLINE u32 or_(u32 a, u32 b) { return a | b; }
TM_INLINE u32 ori(u32 a, s32 i) { return a | (u32)i; }
TM_INLINE u32 xor_(u32 a, u32 b) { return a ^ b; }
TM_INLINE u32 xori(u32 a, s32 i) { return a ^ (u32)i; }
TM_INLINE u32 selb(u32 a, u32 b, u32 k) { return (b & k) | (a & ~k); }
TM_INLINE u32 shli(u32 a, s32 i) { return (u32)((u64)a << (i & 63)); }
TM_INLINE u32 rotmi(u32 a, s32 i) { return (u32)((u64)a >> (-i & 63)); }
TM_INLINE u32 rotmai(u32 a, s32 i) { return (u32)((s64)(s32)a >> (-i & 63)); }
TM_INLINE u32 ceq(u32 a, u32 b) { return 0u - (a == b); }
TM_INLINE u32 ceqi(u32 a, s32 i) { return 0u - (a == (u32)i); }
TM_INLINE u32 cgt(u32 a, u32 b) { return 0u - ((s32)a > (s32)b); }
TM_INLINE u32 cgti(u32 a, s32 i) { return 0u - ((s32)a > i); }
TM_INLINE u32 clgt(u32 a, u32 b) { return 0u - (a > b); }
TM_INLINE u32 clgti(u32 a, s32 i) { return 0u - (a > (u32)i); }
TM_INLINE u32 mpyi(u32 a, s32 i) { return (u32)((s16)a * i); }
TM_INLINE u32 mpy(u32 a, u32 b) { return (u32)((s16)a * (s16)b); }
TM_INLINE u32 mpyu(u32 a, u32 b) { return (a & 0xFFFF) * (b & 0xFFFF); }
TM_INLINE u32 mpya(u32 a, u32 b, u32 k) { return (u32)((s16)a * (s16)b) + k; }
TM_INLINE u32 mpyh(u32 a, u32 b) { return (a >> 16) * (b & 0xFFFF) << 16; }
TM_INLINE u32 xshw(u32 a) { return (u32)(s16)a; }
TM_INLINE u32 word_at(const u8* ls, u32 at) { return (u32)ld32(ls + (at & kLs)); }

// ---- double precision: IEEE with the rounding of FPSCR, operands below the normal range are zero. FPSCR's flags are not kept
constexpr u32 kSpuMxcsr = 0x1F80 | 0x6000 | 0x8000 | 0x0040;
inline void enter_spu_float_mode() { _mm_setcsr(kSpuMxcsr); }
TM_INLINE V clean(__m128d r) { return vi(_mm_castpd_ps(_mm_blendv_pd(r, _mm_castsi128_pd(_mm_set1_epi64x(0x7FF8000000000000)), _mm_cmpunord_pd(r, r)))); }
TM_INLINE __m128d vd(V x) { return _mm_castsi128_pd(x); }
template <class Op> __declspec(noinline) V as_double(u32 fpscr, u32 extra, V x, V y, V z, Op op) { // each half has a rounding mode of its own
    constexpr u32 how[4] = { 0, 0x6000, 0x4000, 0x2000 }; u32 first = how[fpscr >> 10 & 3], second = how[fpscr >> 8 & 3];
    _mm_setcsr(0x1F80 | 0x0040 | extra | second); V r = op(x, y, z);
    if (first != second) { _mm_setcsr(0x1F80 | 0x0040 | extra | first); r = _mm_blend_epi16(r, op(x, y, z), 0xF0); }
    enter_spu_float_mode(); return r;
}
#define SPU_D3(e, ...) as_double(fpscr, 0, a, __VA_ARGS__, [](V x, V y, V z) __declspec(noinline) { (void)y; (void)z; return clean(e); })
TM_INLINE V dfa(V a, V b, u32 fpscr) { return SPU_D3(_mm_add_pd(vd(x), vd(y)), b, b); }
TM_INLINE V dfs(V a, V b, u32 fpscr) { return SPU_D3(_mm_sub_pd(vd(x), vd(y)), b, b); }
TM_INLINE V dfm(V a, V b, u32 fpscr) { return SPU_D3(_mm_mul_pd(vd(x), vd(y)), b, b); }
TM_INLINE V dfma(V a, V b, V t, u32 fpscr) { return SPU_D3(_mm_fmadd_pd(vd(x), vd(y), vd(z)), b, t); }
TM_INLINE V dfms(V a, V b, V t, u32 fpscr) { return SPU_D3(_mm_fmsub_pd(vd(x), vd(y), vd(z)), b, t); }
TM_INLINE V dfnms(V a, V b, V t, u32 fpscr) { return SPU_D3(_mm_xor_pd(_mm_fmsub_pd(vd(x), vd(y), vd(z)), _mm_set1_pd(-0.0)), b, t); }
TM_INLINE V dfnma(V a, V b, V t, u32 fpscr) { return SPU_D3(_mm_xor_pd(_mm_fmadd_pd(vd(x), vd(y), vd(z)), _mm_set1_pd(-0.0)), b, t); }
TM_INLINE V fesd(V a, u32 fpscr) { return SPU_D3(_mm_cvtps_pd(vf(_mm_shuffle_epi32(x, 0x0D))), a, a); }
TM_INLINE V frds(V a, u32 fpscr) { return as_double(fpscr, 0x8000, a, a, a, [](V x, V, V) __declspec(noinline) { __m128 r = _mm_cvtpd_ps(vd(x)); r = _mm_blendv_ps(r, _mm_castsi128_ps(i32(0x7FC00000)), _mm_cmpunord_ps(r, r)); return _mm_unpacklo_epi32(zero(), vi(r)); }); }
TM_INLINE V fscrrd(u32 fpscr) { return word0(fpscr); }
TM_INLINE void fscrwr(Spu& c, V a) { c.fpscr = w0(a) & 0xF00; }

// ---- channels and the rest
TM_INLINE V rdch(Spu& c, u8* ls, u32 pc, u32 n) { c.at = pc; return word0(spu_in(c, ls, n)); }
TM_INLINE V rchcnt(Spu& c, u8* ls, u32 pc, u32 n) { c.at = pc; return word0(spu_channel_count(c, ls, n)); }
TM_INLINE void wrch(Spu& c, u8* ls, u32 pc, u32 n, V t) { c.at = pc; spu_out(c, ls, n, w0(t)); }
#ifdef TMX_SPU_DOUBT                                                      // tools/spu/translate.py, DOUBT: only for tests/spu/replay, which has <cstdio> put before it (-FIcstdio): this header goes to the players, and their compiler has no such file
inline u64 spu_doubts, spu_doubted;
inline V rubbish(u32 r) { static u32 x = 0x9E3779B9; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return _mm_set_epi32((int)x, (int)(x * 3), (int)(x ^ r), (int)~x); }
inline void stays(Spu& c, u32 pc, u32 r, V x) { spu_doubted++; if (_mm_movemask_epi8(_mm_cmpeq_epi8(c.r[r], x)) != 0xFFFF && spu_doubts++ < 20) { alignas(16) u32 a[4], b[4]; _mm_store_si128((V*)a, c.r[r]); _mm_store_si128((V*)b, x); printf("  after the call at %X r%u is another one: %08X %08X %08X %08X, was %08X %08X %08X %08X\n", pc, r, a[3], a[2], a[1], a[0], b[3], b[2], b[1], b[0]); } }
#define SPU_STAYS(pc, r, x) spu::stays(c, pc, r, x);
#endif
#define SPU_SYNC(ls) __asm__ volatile("" : "+r"(ls) : : "memory")   // naming ls matters: it is __restrict, and without it the compiler may still move reads across
TM_INLINE void interrupts(Spu& c, u32 de) { if (de & 0x20) c.int_enabled = false; else if (de & 0x10 && !c.int_enabled) c.int_enabled = c.opened = true; }
} }

namespace spu {
// What a register must be like for a place in the translated code: kz, ko: bits that are 0 and 1; lane: bytes per all-or-nothing group; canon: no -0 and nothing denormal; e: size below 2^e, 200: any
struct Need { u32 r, lane, canon; s32 e; u64 kz[2], ko[2]; };
bool holds_all(const V* r, const Need* need, u32 count);                    // spu_run.cpp
template <u32 N> TM_INLINE bool holds(Spu& c, const Need (&need)[N]) {
    if (holds_all(c.r, need, N)) [[likely]] { c.patience = 0; return true; }
    c.wait = c.patience = c.patience < 60 ? 2 * c.patience + 1 : 60; return false;    // whatever it is may last for the whole loop
}
}
// ---- control flow of translated code
TM_INLINE SpuFn* spu_find(const SpuProgram& p, u32 bias, u32 pc) { u32 n = (pc - bias - p.lo) >> 2; return n < (p.hi - p.lo) >> 2 ? p.table[n] : nullptr; }
TM_INLINE u32 spu_call(Spu& c, u8* __restrict ls, SpuFn* f, u32 pc) { // too deep: unwind to spu_run, which goes on at pc. Every return address can be entered
    if (c.depth >= kSpuDepth) [[unlikely]] return pc;
    c.depth++; u32 n = f(c, ls, pc); c.depth--; return n;
}
TM_INLINE u32 spu_call_at(Spu& c, u8* __restrict ls, const SpuProgram& p, u32 bias, u32 pc, u32 back) { SpuFn* f = spu_find(p, bias, pc); return f ? spu_call(c, ls, f, pc) : spu_call_outside(c, ls, pc, back); }
#ifdef TMX_SPU_COUNT                                                        // for tests: how often the quick version of a function gives up, and where
void spu_count(const SpuProgram& p, u32 pc);
extern u32 spu_count_why;
#define SPU_COUNT(p, pc) spu_count(p, pc);
struct SpuSite { const char *program, *who; u32 r; u64 n, huge; SpuSite* next; }; extern SpuSite* spu_sites;
struct SpuSize { const char* program; u32 pc, r; u32 n[64]; SpuSize* next; bool in; }; extern SpuSize* spu_sizes;
template <class T> void spu_listed(T*& list, T& q) { q.next = __atomic_load_n(&list, __ATOMIC_ACQUIRE); while (!__atomic_compare_exchange_n(&list, &q.next, &q, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {} }      // several SPUs come here at once: each place gets into the list one time
inline void spu_size(SpuSize& q, V x) { if (!q.in && !__atomic_exchange_n(&q.in, true, __ATOMIC_ACQ_REL)) spu_listed(spu_sizes, q); alignas(16) u32 y[4]; _mm_store_si128((V*)y, x); u32 m = 0; for (u32 z : y) if ((z >> 23 & 255) > m) m = z >> 23 & 255; q.n[m >> 2]++; }
#define SPU_SIZE(p, pc, r, x) { static SpuSize q_{ p, pc, r }; spu_size(q_, x); }
struct SpuHit { const char* program; u32 pc, count, plain; u64 n; SpuHit* next; }; extern SpuHit* spu_hits;
#define SPU_HIT(p, pc, count, plain) { static SpuHit q_{ p, pc, count, plain }; if (!__atomic_fetch_add(&q_.n, 1, __ATOMIC_RELAXED)) spu_listed(spu_hits, q_); }
#define SPU_LOOK(p, who, r, x, e) { static SpuSite q_{ p, who, r }; if (!__atomic_fetch_add(&q_.n, 1, __ATOMIC_RELAXED)) spu_listed(spu_sites, q_); if (spu::any(spu::large(spu::size(x), e))) { q_.huge++; spu_count_why = r << 4 | 5; } }
#define SPU_SAME(p, who, x) { static SpuSite q_{ p, who, 128 }; if (!__atomic_fetch_add(&q_.n, 1, __ATOMIC_RELAXED)) spu_listed(spu_sites, q_); if (spu::any(x)) { q_.huge++; spu_count_why = 6; } }
#else
#define SPU_COUNT(p, pc)
#define SPU_HIT(p, pc, count, plain)
#define SPU_SIZE(p, pc, r, x)
#define SPU_LOOK(p, who, r, x, e)
#define SPU_SAME(p, who, x)
#endif
// ---- native versions of programs and loops (runtime/src/effects_*.cpp). They put themselves in here; null where they are not linked or are turned off (TMX_NATIVE)
using SpuNative = bool(Spu& c, u8* ls);                                     // does a whole job at its entry; false: it did nothing, the program has to run
inline SpuNative* (*spu_natives)(const SpuProgram& p) = nullptr;            // asked by spu_run
// Loops, whole functions and pieces of programs: build/made/spu_natives.inc has them from the game's natives.txt (tools/game_file.py). The translated code calls them by their name, so without the list it does not compile
#if __has_include("spu_natives.inc")
#define LOOP(name, ...) inline void (*name)(u8* ls, u32 bias, __VA_ARGS__) = nullptr;
#define WHOLE(name) inline u32 (*name)(Spu& c, u8* ls) = nullptr;
#define PIECE(name, ...) inline bool (*name)(Spu& c, u8* ls, __VA_ARGS__) = nullptr;
#include "spu_natives.inc"
#undef LOOP
#endif
#define SPU_FN(name) tmx::u32 name([[maybe_unused]] tmx::Spu& __restrict c, [[maybe_unused]] tmx::u8* __restrict ls, [[maybe_unused]] tmx::u32 pc)
}
