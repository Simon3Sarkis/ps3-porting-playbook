// Which translated program stands in local store? code_arrives and its helpers, cut out of runtime/src by arrives.py, on made-up transfers. After every one the bytes of every program that counts as loaded must stand there.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t; constexpr u32 LS = 0x40000, kNowhere = 0xFFFFFFFF;
struct SpuProgram { const char* name; u32 lo, hi, guest, file, bytes; bool relocatable; const u32 (*runs)[2]; u32 run_count, entry; }; struct Loaded { const SpuProgram* program; u32 bias, lo, hi, used; }; struct SpuUntil { u32 pc; SpuUntil* outer; };
struct Spu { Loaded loaded[16]; u32 loaded_count, clock; SpuUntil* until; }; struct SpuThread { Spu c; u8* ls; const char* name; u64 code_map[4]; };
static const u32 kSpuProgramCount = 24; static SpuProgram P[kSpuProgramCount]; static const SpuProgram* kSpuList[kSpuProgramCount]; static u32 R[kSpuProgramCount][6][2]; static u8 g[8 << 20]; static char names[kSpuProgramCount][8]; static u64 bad_calls;
static u32 spu_place(const SpuProgram& p) { return p.guest; }      // places.h: in 1.06 the image lies where its number says
static void log(const char*, ...) {} [[noreturn]] static void stop(const char* t, ...) { printf("stop: %s\n", t); exit(3); } static void spu_bad(Spu&, u32, const char*) { bad_calls++; }
namespace fresh {
#include "arrives.inl"
}
static u64 x = 88172645463325252ull; static u32 rnd(u32 n) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (u32)((x >> 11) % n); }
// as transfer() in spu_threads.cpp does it: GATE is its own condition, cut out of the source
static void move(SpuThread& t, u32 lsa, u32 ea, u32 n) { using namespace fresh; if (GATE) code_arrives(t, lsa, ea, n); memcpy(t.ls + lsa, g + ea, n); }
// Whole and untouched, but nobody knows it: then it is interpreted, which is right and slow
static bool knows(const SpuThread& t, const SpuProgram& p, u32 bias) { for (u32 k = 0; k < t.c.loaded_count; k++) if (auto& l = t.c.loaded[k]; l.program == &p && l.bias == bias) { bool all = true; for (u32 i = 0; i < p.run_count; i++) all &= p.runs[i][0] == p.runs[i][1] || (l.lo <= p.runs[i][0] + bias && l.hi >= p.runs[i][1] + bias); if (all) return true; } return false; }
static u32 false_programs(const SpuThread& t) { u32 f = 0; for (u32 k = 0; k < t.c.loaded_count; k++) { auto& l = t.c.loaded[k]; const SpuProgram& p = *l.program; bool ok = l.lo < l.hi && l.lo >= p.lo + l.bias && l.hi <= p.hi + l.bias; for (u32 i = 0; i < p.run_count; i++) { u32 a = std::max(l.lo, p.runs[i][0] + l.bias), b = std::min(l.hi, p.runs[i][1] + l.bias); if (a < b && memcmp(t.ls + a, g + p.guest + p.file + (a - l.bias - p.lo), b - a)) ok = false; } f += !ok; } return f; }
int main(int n, char** a) {
    const u64 N = n > 1 ? strtoull(a[1], 0, 10) : 3000000; for (u8& b : g) b = (u8)rnd(4);           // few different bytes: equal pieces by chance too
    for (u32 i = 0; i < kSpuProgramCount; i++) { SpuProgram& p = P[i]; bool job = i % 3 == 0; u32 size = 16 * (8 + rnd(rnd(3) ? 400 : 2500)); p.relocatable = job; p.lo = job ? 0 : 128 * (32 + rnd(5) * (i % 3 == 1 ? 0 : 60)); p.hi = p.lo + size; p.file = 128 * rnd(4); p.guest = 0x100000 + i * 0x20000; p.bytes = p.file + size + 256; p.run_count = 1 + rnd(4); u32 at = p.lo; for (u32 k = 0; k < p.run_count; k++) { u32 b = std::min(p.hi, at + 4 * rnd(size / 4 / p.run_count + 1)); R[i][k][0] = std::min(at + 4 * rnd(20), b); R[i][k][1] = b; at = b; } p.runs = R[i]; sprintf(names[i], "p%u", i); p.name = names[i]; kSpuList[i] = &p; }
    for (u32 i = 1; i < kSpuProgramCount; i += 4) { u32 m = std::min(P[i].hi - P[i].lo, P[i - 1].hi - P[i - 1].lo) / 2 & ~127u; memcpy(g + P[i].guest + P[i].file, g + P[i - 1].guest + P[i - 1].file, m); }      // programs that begin alike
    static u8 store[LS + 0x8000]; static SpuThread t{ {}, store, "SPU" }; static SpuUntil callers[3]; fresh::begin(); u64 moves = 0, wrong = 0, whole = 0, unknown = 0, sum = 0, small = 0;
    for (u64 k = 0; k < N; k++) {
        if (k % 5000 == 0) { memset(&t.c, 0, sizeof t.c); memset(t.code_map, 0, 32); memset(store, 0, LS); for (u32 i = 0; i < 3; i++) callers[i] = { 4 * rnd(LS / 4), i ? &callers[i - 1] : nullptr }; t.c.until = &callers[2]; }
        static u32 image, bias, left, from; u32 at, ea, size; bool ended = false; if (k % 5000 == 0) left = 0; u32 how = rnd(20);
        if (left && how < 14) { size = std::min(left, 16 * (1 + rnd(rnd(2) ? 0x400 : 40))); if (rnd(4) == 0) size = std::min(left, 0x4000u); at = from; ea = P[image].guest + P[image].file + (from - bias - P[image].lo); from += size; left -= size; ended = !left && from >= P[image].hi + bias; }        // the next piece of a program
        else if (how < 17) { if (left) continue; image = rnd(kSpuProgramCount); auto& p = P[image]; bias = p.relocatable ? 16 * rnd((LS - p.hi) / 16) : rnd(15) ? 0 : 16 * rnd(200); if (p.relocatable && rnd(2)) bias = 128 * (300 + rnd(6) * 40); u32 skip = 0; from = p.lo + bias + skip; left = p.hi - p.lo - skip; if (rnd(9) == 0) left += 16 * rnd(16); if (from + left > LS) left = 0; continue; }
        else if (how == 17) { size = 16 * (1 + rnd(0x400)); at = 16 * rnd((LS - size) / 16); ea = 0x500000 + 16 * rnd((sizeof g - 0x500000 - size) / 16); }                                                                          // anything from anywhere
        else if (how == 18 && t.c.loaded_count) { auto& l = t.c.loaded[rnd(t.c.loaded_count)]; size = 16 * (4 + rnd(60)); at = l.lo + 16 * rnd(std::max(1u, (l.hi - l.lo) / 16)) & ~15u; if (at + size > LS) continue; memcpy(g + 0x10000, store + at, size); if (rnd(2)) g[0x10000 + rnd(size)] ^= 1; ea = 0x10000; }      // the same bytes again from another place, or one bit different
        else { size = rnd(4) ? 1u << rnd(6) : 48; at = size < 16 ? size * rnd((LS - size) / size) : 16 * rnd((LS - size) / 16); if (t.c.loaded_count && rnd(3)) { auto& l = t.c.loaded[rnd(t.c.loaded_count)]; at = std::min(l.lo + size * rnd(std::max(1u, (l.hi - l.lo) / size)), LS - size); at -= at % std::min(size, 16u); } ea = 0x500000 + 16 * rnd(0x10000) + at % 16; small++; }     // under 64 bytes nobody looks: only counted
        if (ea + size > sizeof g || at + size > LS) continue; moves++; move(t, at, ea, size); sum += t.c.loaded_count;
        if (ended && (!bias || P[image].relocatable) && !((at - P[image].lo - bias) >> 31)) { whole++; unknown += !knows(t, P[image], bias) && !memcmp(store + P[image].lo + bias, g + P[image].guest + P[image].file, P[image].hi - P[image].lo); }
        if (u32 f = false_programs(t)) { if (wrong++ < 3) printf("%u programs count as loaded whose bytes are not there (transfer %llu: %X bytes from %X to %X)\n", f, k, size, ea, at); k += 5000 - k % 5000 - 1; }
    }
    printf("%llu transfers, %llu of them under 64 bytes, %.1f programs loaded on average; %llu times a program was there whole, %llu times nobody knew it; %llu times one counted as loaded whose bytes were gone\n", moves, small, (double)sum / moves, whole, unknown, wrong);
    // Unknown for a good reason, rarely: a byte was changed and then came back alone
    return wrong || whole < N / 50 || unknown * 100 > whole || small < N / 100;
}
