// replay FILE [ROUNDS]     plays a recording (record.cpp) with the SPU programs this is linked with: every value and every block the program sends must be the recorded one. Says how long it took.
// TMX_REPLAY_PLAIN=1: no translated program, everything interpreted
#include "log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csetjmp>
#include <cstdarg>
#include <vector>
#ifdef _WIN32
#include <malloc.h>
static void* aligned_alloc(size_t to, size_t n) { return _aligned_malloc(n, to); }
#else
#include <csignal>
#include <dlfcn.h>
#include <sys/time.h>
#include <ucontext.h>
#endif
static std::vector<u8> all; static const u8* at; static u32 quiet, wrong; static u64 dues, polls, polls_off, commands, reads, writes, moved; static jmp_buf out; static Dma dma; static bool blocked, proving; static bool plain = getenv("TMX_REPLAY_PLAIN");
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
template <class T> static T get() { T x; memcpy(&x, at, sizeof x); at += sizeof x; return x; }
static size_t place() { return at - all.data(); }
[[noreturn]] static void over(int why) { longjmp(out, why); }
static void differs(Spu& c, const char* what, u64 is, u64 was) { printf("  DIFFERENT at %X, byte %zu of the recording: %s %llX, recorded %llX (link %X, pc of the last channel %X)\n", c.at, place(), what, is, was, spu::w0(c.r[0]) & 0x3FFFF, c.at); wrong++; over(2); }
static u8 next_kind(Spu& c, u8 want) {   // steps over looks for interrupts that this build did not make
    while (*at == QUIET || quiet) { if (!quiet) { at++; quiet = get<u32>(); } polls_off += quiet; quiet = 0; } u8 k = *at; if (k == END) over(1); if (k != want) differs(c, "a step of kind", want, k); at++; return k; }
static void table(Spu& c) { u32 n = get<u32>(); c.loaded_count = n; for (u32 i = 0; i < n; i++) { Loaded l = get<Loaded>(); c.loaded[i].program = kSpuList[l.program]; c.loaded[i].bias = l.bias; c.loaded[i].lo = l.lo; c.loaded[i].hi = l.hi; } if (plain) c.loaded_count = 0; }
static void effects(Spu& c) { for (;;) switch (get<u8>()) {
    case LOAD: { u32 p = get<u32>(), a = get<u32>(); if (!plain) spu_load(c, kSpuList[p], a); break; } case GONE: { u32 k = get<u32>(), a = get<u32>(), b = get<u32>(); if (!plain) spu_overwritten(c, k, a, b); break; } case TABLE: table(c); break;
    case DATA: { u32 a = get<u32>(), n = get<u32>(); memcpy(c.ls + a, at, n); at += n; moved += n; break; } case DONE: return; default: printf("the recording is broken at %zu\n", place()); exit(3); } }
namespace tmx {
void spu_bad(Spu& c, u32 pc, const char* what) { printf("  %s at %X, byte %zu of the recording (link %X)\n", what, pc, place(), spu::w0(c.r[0])); wrong++; over(2); }
u32 spu_read_channel(Spu& c, u8*, u32 k) { next_kind(c, READ); reads++; u32 was = get<u8>(); if (k != was) differs(c, "reads channel", k, was); return get<u32>(); }
u32 spu_channel_count(Spu& c, u8*, u32 k) { next_kind(c, COUNT); reads++; u32 was = get<u8>(); if (k != was) differs(c, "asks for channel", k, was); return get<u32>(); }
static void snap(Spu& c) {   // TMX_REPLAY_SNAP=file: every 2,999th command the registers, the local store and what is loaded, for calls.cpp
    static FILE* f = [] { const char* e = getenv("TMX_REPLAY_SNAP"); return e ? fopen(e, "wb") : nullptr; }(); static u32 n; if (!f || n++ % 2999) return;
    Loaded l[16]{}; u32 k = c.loaded_count; for (u32 i = 0; i < k; i++) { u32 p = 0; while (kSpuList[p] != c.loaded[i].program) p++; l[i] = { p, c.loaded[i].bias, c.loaded[i].lo, c.loaded[i].hi }; } fwrite(c.r, sizeof c.r, 1, f); fwrite(c.ls, LS, 1, f); fwrite(&k, 4, 1, f); fwrite(l, sizeof l, 1, f); fflush(f);
}
void spu_command(Spu& c, u8*, u32 op) { snap(c); next_kind(c, COMMAND); commands++; u32 was = get<u8>(); if ((op & 255) != was) differs(c, "command", op & 255, was); u64 h = 0, w = get<u64>(); pieces_of(c.ls, dma, op, [&](u32 a, u32 n, bool send) { if (send) { h = h * 31 + hash_of(c.ls + a, n); moved += n; } }); if (h != w) { printf("  command %X, local store %X, %X bytes\n", op, dma.lsa, dma.size); differs(c, "what it sends", h, w); } effects(c); }
void spu_write_channel(Spu& c, u8* ls, u32 k, u32 x) { if (k == 21) return spu_command(c, ls, x); next_kind(c, WRITE); writes++; u32 wk = get<u8>(), wx = get<u32>(); if (k != wk) differs(c, "writes channel", k, wk); if (x != wx) { printf("  channel %u\n", k); differs(c, "value", x, wx); } dma.write(k, x); if (k == 14) c.srr0 = x & 0x3FFFC; if (k == 26) effects(c); }
u32 spu_stop(Spu& c, u8*, u32 s, u32) { next_kind(c, STOP); u32 was = get<u32>(); if (s != was) differs(c, "signal", s, was); return get<u32>(); }
static bool unplugged;                                                   // a function runs on made-up input: it gets nothing of the recording
// TMX_REPLAY_BREAK=N: at one of N places where an interrupt could come, one comes that does nothing: at address 0 stands only the instruction that goes back. All registers then go through the memory they are kept in,
// and nothing that follows may be different: this finds every register that translated code does not write back before such a place or does not read again after it
static const u64 breaks = [] { const char* e = getenv("TMX_REPLAY_BREAK"); return e ? strtoull(e, nullptr, 10) : 0ull; }(); static u64 broken_off, chance = 0x9E3779B97F4A7C15; static bool in_break; static u8 at_zero[4];
static bool looks(Spu& c, bool window);
bool spu_event_due(Spu& c, bool window) {
    if (!breaks || unplugged) return looks(c, window); if (in_break) { in_break = false; memcpy(c.ls, at_zero, 4); if (window) c.opened = false; return false; }
    bool r = looks(c, window); if (r) return true; chance ^= chance << 13; chance ^= chance >> 7; chance ^= chance << 17; if ((chance >> 20) % breaks) return false;
    in_break = true; broken_off++; memcpy(at_zero, c.ls, 4); st32(c.ls, 0x35400000 | 1u << 18); return true;      // iret, interrupts on again
}
static bool looks(Spu& c, bool window) {
    if (unplugged) { if (window) c.opened = false; return false; }
    polls++; if (!quiet) { if (*at == QUIET) { at++; quiet = get<u32>(); } else if (*at == DUE) { at++; dues++; blocked = false; return true; } else if (*at == END) over(1); else { polls_off++; if (window) c.opened = false; return false; } } quiet--; if (window) c.opened = false; return false; }
}
// TMX_REPLAY_PROFILE=file: where the time goes, one sample a millisecond of processor time (addresses in this program, the innermost first; replay_prof.py names them)
#ifndef _WIN32
static std::vector<u64> samples; static const u8* own_base;
static void sample(int, siginfo_t*, void* x) { auto& r = ((ucontext_t*)x)->uc_mcontext.gregs; if (samples.size() + 8 > samples.capacity()) return; samples.push_back((u64)r[REG_RIP] - (u64)own_base); u64 bp = (u64)r[REG_RBP], sp = (u64)r[REG_RSP]; for (int i = 0; i < 6; i++) { if (bp < sp || bp > sp + (1 << 20) || bp & 7) break; samples.push_back(((u64*)bp)[1] - (u64)own_base); bp = ((u64*)bp)[0]; } samples.push_back(0); }
static void profile_start() { Dl_info i; dladdr((void*)&sample, &i); own_base = (const u8*)i.dli_fbase; samples.reserve(8 << 20); struct sigaction s{}; s.sa_sigaction = sample; s.sa_flags = SA_SIGINFO | SA_RESTART; sigaction(SIGPROF, &s, nullptr); itimerval t{ { 0, 1000 }, { 0, 1000 } }; setitimer(ITIMER_PROF, &t, nullptr); }
static void profile_end(const char* file) { itimerval t{}; setitimer(ITIMER_PROF, &t, nullptr); if (FILE* f = fopen(file, "w")) { for (u64 x : samples) x ? fprintf(f, "%llx ", x) : fprintf(f, "\n"); fclose(f); } }
#else
static void profile_start() {} static void profile_end(const char*) {}
#endif
static bool native(Spu& c, u8*) { while (*at == QUIET || quiet) { if (!quiet) { at++; quiet = get<u32>(); } polls_off += quiet; quiet = 0; } if (*at != NATIVE) return false; at++; if (!get<u8>()) return false; memcpy(c.r, at, sizeof c.r); at += sizeof c.r; effects(c); return true; }
// Native versions of whole functions (runtime/src/effects_sound.cpp). The first round proves them: each call runs natively on a copy and translated for real, then the results, the kept registers and the local store
// above the stack pointer are compared. A call in which an interrupt comes stays translated. The other rounds run natively and leave out the looks for interrupts that the translated function made.
namespace tmx { namespace rt { void log(const char* t, ...) { va_list v; va_start(v, t); vprintf(t, v); va_end(v); printf("\n"); } [[noreturn]] void stop(const char* t, ...) { va_list v; va_start(v, t); vprintf(t, v); va_end(v); printf("\n"); exit(4); } } bool native_wanted(const char*) { const char* s = getenv("TMX_NATIVE"); return !s || *s != '0'; } }
#include "p38.h"
struct Native { const char* name; SpuFunction** hook; SpuFn* translated; u32 pc; bool tail; SpuFunction* real; u64 calls, same, bad, broken, refused, made_up, made_bad, made_refused, made_begun; };
static Native natives[] = { { "subbands", &spu_subbands, SPU_ISA::p38_12D50, 0x12D50, false }, { "huffman", &spu_huffman, SPU_ISA::p38_13A00, 0x13A00, false }, { "scale", &spu_scale, SPU_ISA::p38_14000, 0x14000, true }, { "mix", &spu_mix, SPU_ISA::p38_15000, 0x15000, true }, { "louder", &spu_louder, SPU_ISA::p38_14980, 0x14980, false },
    { "resample", &spu_resample, SPU_ISA::p38_14380, 0x14380, true }, { "together", &spu_together, SPU_ISA::p38_16000, 0x16000, true }, { "apart", &spu_apart, SPU_ISA::p38_16100, 0x16100, true },
    { "slots", &spu_slots, SPU_ISA::p38_0ED20, 0xED20, false }, { "neighbours", &spu_neighbours, SPU_ISA::p38_14200, 0x14200, true } };
// words that nobody reads: a local variable of the caller has 16 bytes of its own, only the first four count, the rest is what the lanes beside it happened to give
static bool unused(int k, const V* r, u32 a) { auto of = [&](int i) { return (a & ~15u) == (spu::w0(r[i]) & 0x3FFF0) && a & 15; }; return (!strcmp(natives[k].name, "huffman") && (of(6) || of(8) || of(9))) || (!strcmp(natives[k].name, "apart") && a >= 0x20B70 && a < 0x20B80); }
static bool nothing(int k) { return !strcmp(natives[k].name, "together") || k >= 8; }   // returns nothing
static void noticed(const char* name, const char* how);
// The loop that clears
static SpuClear* real_clear; static u64 cleared, clears;
static void clear(u8* ls, u32 bias, V& r3, V r4, V r5, V r126) {
    if (blocked) return; u32 a = spu::w0(r3), b = spu::w0(r4), n = b > a ? (b - a + 15) / 16 - 1 : 0;   // the translated loop looks for no interrupts
    static int shown; if (n && shown++ < 3) printf("  clear: from %X to %X, base %X, with %08X, %u rounds\n", a, b, spu::w0(r126), spu::w0(r5), n);
    real_clear(ls, bias, r3, r4, r5, r126); u32 did = (spu::w0(r3) - a) / 16; if (did && did != n) { printf("  clear: %u rounds of %u\n", did, n); wrong++; noticed("clear", "recorded"); } clears += did != 0; cleared += did;
    if (proving) for (u32 k = 0; k < 16 * did; k++) if (ls[(a + spu::w0(r126) + k) & (LS - 1)] != ((u8*)&r5)[15 - k % 16]) { printf("  clear: wrong at %X\n", k); wrong++; break; } }
static std::vector<u32> made; static size_t next_made; constexpr u32 kBroken = ~0u;
// TMX_REPLAY_RANDOM=N: at every recorded call the same function runs on made-up input too, until each has had N cases: the arrays it reads (silence, full scale, denormals, wild exponents, single peaks), lengths, volumes, speeds,
// missing channels; TMX_REPLAY_SEED: others). Tables, stack and places stay those of the game. The translated function runs up to the end, because the return address leads nowhere. A case the native one refuses must leave everything as it was, and does not count
static const u64 want_random = [] { const char* e = getenv("TMX_REPLAY_RANDOM"); return e ? strtoull(e, nullptr, 10) : 0ull; }();
static const bool only_first = getenv("TMX_REPLAY_FIRST"); static void noticed(const char* name, const char* how) { if (only_first) { printf("%s: 1 DIFFERENT, %s\n", name, how); fflush(stdout); exit(1); } }      // for planted mistakes: the first difference is enough
static u64 dice = 0x9E3779B97F4A7C15 ^ [] { const char* e = getenv("TMX_REPLAY_SEED"); return e ? strtoull(e, nullptr, 10) * 0xD1B54A32D192ED03 : 0ull; }(); static u32 rnd(u32 n) { dice ^= dice << 13; dice ^= dice >> 7; dice ^= dice << 17; return (u32)((dice >> 20) % n); }
static u32 bits(float x) { u32 u; memcpy(&u, &x, 4); return u; } static float share() { return (float)rnd(1 << 24) / (1 << 23) - 1; }     // -1 to 1
static u32 sample_of(u32 kind) { switch (kind) {
    case 0: return 0; case 1: return bits(share()); case 2: return bits(share() * 32767); case 3: return bits(rnd(2) ? 1.0f : -1.0f); case 4: return bits(rnd(2) ? 32767.0f : -32768.0f); case 5: return rnd(2) << 31 | rnd(3) << 23 | rnd(1 << 23);      // zero, denormal, the smallest
    case 6: return rnd(2) << 31 | rnd(186) << 23 | rnd(1 << 23); case 7: return rnd(40) ? 0 : bits(share()); case 8: return rnd(2) << 31; case 9: return rnd(500) ? bits(share()) : rnd(2) << 31 | (187 + rnd(69)) << 23 | rnd(1 << 23); default: return rnd(2) ? sample_of(rnd(9)) : bits(share() * 1e-6f); } }     // 9: one in 500 too big, that must be refused or right
static void wave(u8* ls, u32 a, u32 n) { u32 kind = rnd(12); if (kind == 11) return; for (u32 i = 0; i < n; i++) st32(ls + (a + 4 * i & 0x3FFFC), sample_of(kind)); }          // 11: as recorded
static u32 reg(const Spu& c, int r) { return spu::w0(c.r[r]); } static void set(Spu& c, int r, u32 x) { c.r[r] = _mm_set1_epi32((int)x); }
static u32 volume() { switch (rnd(8)) { case 0: return 0; case 1: return bits(1.0f); case 2: return bits(share()); case 3: return bits(share() * 1e-3f); case 4: return rnd(2) << 31; case 5: return rnd(2) << 31 | rnd(3) << 23 | rnd(1 << 23); case 6: return bits(share() * 100); default: return bits((float)rnd(256) / 256); } }
static void make_up(int k, Spu& c, u8* ls) {                            // from the registers and local store of a real call
    auto word = [&](u32 a) { return (u32)ld32(ls + (a & 0x3FFFC)); };
    switch (k) {
    case 0: { wave(ls, reg(c, 5), 576); wave(ls, reg(c, 6), 576); const u32 v = (reg(c, 3) & ~15u) + 8, s = (word(v) & ~15u) + 4 * rnd(4); st32(ls + v, s); for (u32 i = 0; i < 4; i++) st32(ls + ((s + 512 & 0x3FFF0) + 4 * i), rnd(16)); break; }
    case 1: { u32 from = word(reg(c, 3)), have = rnd(6) ? rnd(129) : 128 * rnd(2), left = rnd(8) ? rnd(4000) : rnd(40) - 8; for (u32 i = 0; i < 16; i++) ls[reg(c, 4) + i] = (u8)(rnd(5) ? rnd(256) : rnd(2) * 255); u32 how = rnd(4), n = 1 + (rnd(3) ? rnd(40) : rnd(288)), out = word(reg(c, 9)); if (out + 8 * n > 0x40000) n = 1; set(c, 5, n);
        for (u32 i = 0; i < 560 && from + i < LS; i++) { u32 a = from + i; bool ours = a + 16 > out && a < out + 8 * n + 16; for (int r : { 3, 4, 6, 8, 9 }) ours |= (a ^ reg(c, r)) < 16; ours |= a - reg(c, 7) < 2048; if (!ours) ls[a] = (u8)(how == 0 ? 0 : how == 1 ? 255 : rnd(256)); } st32(ls + reg(c, 6), have); st32(ls + reg(c, 8), left);
        if (!rnd(40)) for (u32 i = rnd(512), one = rnd(2); i < 512; i++) st16(ls + reg(c, 7) + 2 * i, one ? 0xFFFF : 0x10000 - 1 - rnd(300)); break; }      // a broken tree: codes without an end
    case 2: { u32 n = reg(c, 8), in = reg(c, 3), e = reg(c, 4), how = rnd(6); n = 4 * (1 + rnd(std::max(n / 4, 1u))); set(c, 8, n); for (u32 i = 0; i < n; i++) { s32 x = how == 0 ? 0 : how == 1 ? (s32)rnd(31) - 15 : how == 2 ? (s32)rnd(16413) - 8206 : how == 3 ? (s32)rnd(2047) - 1023 : how == 4 ? (rnd(2) ? 1023 : -1024) : rnd(100) ? (s32)rnd(5) - 2 : (s32)rnd(1 << 30); st32(ls + in + 4 * i, (u32)x); st32(ls + e + 4 * i, rnd(20) ? rnd(128) : rnd(300)); } break; }
    case 3: case 4: { u32 n = reg(c, 5); n = 16 * (1 + rnd(std::max(n / 16, 1u))); set(c, 5, n); if (k == 4 && rnd(2)) set(c, 3, reg(c, 3) + 4 * rnd(4)); if (reg(c, 3)) wave(ls, reg(c, 3), n); if (k == 3 && reg(c, 4)) wave(ls, reg(c, 4), n); set(c, 6, volume()); set(c, 7, rnd(3) ? volume() : 0); if (k == 3 && !rnd(20)) set(c, 3 + rnd(2), 0); if (!rnd(20) && !(reg(c, 3) & 15)) set(c, 4, reg(c, 3)); break; }
    case 5: { auto number = [&](int r) { u32 x = reg(c, r); float f; memcpy(&f, &x, 4); return f; }; const u32 most = (u32)(number(3) * (float)reg(c, 7) + number(4)) + 8; u32 n = 8 * (1 + rnd(std::max(reg(c, 7) / 8, 1u))), in = reg(c, 5); set(c, 7, n); float s = rnd(6) == 0 ? 1.0f : rnd(6) == 0 ? 0.0f : rnd(3) ? fabsf(share()) * 2 : fabsf(share()) * 8, f = rnd(4) ? fabsf(share()) : (float)rnd(3); while (s > 0 && (u32)(s * (float)n + f) + 8 > most) s = s < 1e-3f ? 0 : s / 2; wave(ls, in - 12, (u32)(s * (float)n + f) + 8); set(c, 3, bits(s)); set(c, 4, bits(f)); break; }
    case 6: case 7: { u32 n = 1 + rnd(std::max(reg(c, 8), 1u)); set(c, 8, n); u32 bytes = 4 * n & ~15u, wide = 16u << (reg(c, 9) & 7); auto any = [&](u32 a, u32 m) { for (u32 i = 0; i < m; i += 4) st32(ls + (a + i & 0x3FFFC), rnd(3) ? rnd(~0u) : sample_of(rnd(11))); }; if (k == 6) { for (int r = 3; r < 7; r++) { if (!rnd(6)) set(c, r, 0); if (reg(c, r)) any(reg(c, r), bytes); } } else { any(reg(c, 3), (n & ~3u) * wide); for (int r = 4; r < 8; r++) if (!rnd(6)) set(c, r, 0); } break; }
    case 8: { u32 tables = word(0x21460); wave(ls, reg(c, 3), 576); u32 how = rnd(4); for (u32 i = 0; i < 576 && how; i++) { u32 x = how == 1 ? 0 : how == 2 ? rnd(65536) : rnd(2) ? 0x7FFF : 0x8000; ls[reg(c, 4) + 2 * i] = (u8)(x >> 8); ls[reg(c, 4) + 2 * i + 1] = (u8)x; } set(c, 8, tables + 0x1990 + 144 * rnd(7)); u32 full; do full = rnd(33); while ((full + 3 & ~3u) & 7); set(c, 9, full); break; }
    case 9: { u32 n = 1 + rnd(31); if (reg(c, 3) + 72 * n + 80 > LS) n = reg(c, 4); set(c, 4, n); wave(ls, reg(c, 3), 18 * n + 20); break; } } }
static u32 spu_run_once(Spu& c, u8* ls, u32 pc) { static const SpuProgram* const p = [] { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuList[i]->name, "38_elf_E97200")) return kSpuList[i]; return (const SpuProgram*)nullptr; }(); if (SpuFn* f = p ? spu_find(*p, 0, pc) : nullptr) return f(c, ls, pc); return spu_step(c, ls, pc); }
template <int K> static void made_up(Native& n, Spu& c, u8* ls, const Spu& c0, const u8* was) {
    alignas(64) static u8 base[LS], mine[LS]; static Spu cb, cm; constexpr u32 nowhere = 0x3FFE0;
    for (u32 round = 0; round < 8 && n.made_up < want_random; round++) {
        memcpy(base, was, LS); memcpy(&cb, &c0, sizeof c); cb.ls = ls; make_up(K, cb, base); cb.r[0] = _mm_set_epi32((int)nowhere, 0, 0, 0);
        memcpy(ls, base, LS); memcpy(&c, &cb, sizeof c); u32 to = n.real(c, ls); 
        auto translated = [&] { memcpy(&c, &cb, sizeof c); c.int_enabled = false; unplugged = blocked = true; u32 pc = n.translated(c, ls, n.pc); for (u32 steps = 0; pc != nowhere && steps < 4096; steps++) pc = spu_run_once(c, ls, pc); unplugged = blocked = false; return pc; };
        if (!to) { n.made_refused++; if (memcmp(ls, base, LS) || memcmp(c.r, cb.r, sizeof c.r)) { n.made_begun++; if (n.made_bad++ < 3) printf("  %s refused a made-up case and left something behind\n", n.name); noticed(n.name, "made up"); } continue; }
        memcpy(mine, ls, LS); memcpy(&cm, &c, sizeof c); memcpy(ls, base, LS); u32 there = translated();
        const u32 sp = reg(cb, 1) & 0x3FFFF; bool ok = to == there; if (!ok && n.made_bad < 3) printf("  %s: goes on at %X, translated at %X\n", n.name, to, there);
        for (u32 a = 0, shown = 0; a < LS; a += 16) if ((a < sp - 0x2000 || a >= sp) && memcmp(ls + a, mine + a, 16)) { bool all = true; for (u32 k = 0; k < 16; k += 4) if (memcmp(ls + a + k, mine + a + k, 4) && !unused(K, cb.r, a + k)) all = false; if (all) continue; ok = false; if (n.made_bad < 3 && shown++ < 4) printf("  %s, made-up case %llu, local store %05X: native %08X %08X %08X %08X, translated %08X %08X %08X %08X\n", n.name, n.made_up, a, (u32)ld32(mine + a), (u32)ld32(mine + a + 4), (u32)ld32(mine + a + 8), (u32)ld32(mine + a + 12), (u32)ld32(ls + a), (u32)ld32(ls + a + 4), (u32)ld32(ls + a + 8), (u32)ld32(ls + a + 12)); }
        for (u32 k = 0; k < 128; k++) if ((k == 1 || (k == 3 && !nothing(K)) || k >= 80) && memcmp(&c.r[k], &cm.r[k], 16)) { ok = false; if (n.made_bad < 3) printf("  %s: r%u %08X, translated %08X\n", n.name, k, spu::w0(cm.r[k]), spu::w0(c.r[k])); }
        n.made_up++; n.made_bad += !ok; if (!ok) noticed(n.name, "made up"); }
    memcpy(ls, was, LS); memcpy(&c, &c0, sizeof c); }
template <int K> static u32 either(Spu& c, u8* ls) {
    Native& n = natives[K]; if (blocked) return 0;
    if (!proving) { u32 m = next_made < made.size() ? made[next_made++] : 0; if (m == kBroken) { blocked = true; return 0; } u32 r = n.real(c, ls); while (r && m) { if (!quiet) { if (*at != QUIET) break; at++; quiet = get<u32>(); } u32 k = m < quiet ? m : quiet; m -= k; quiet -= k; } return r; }
    static u8 was[LS], mine[LS]; static V r0[128], r1[128]; memcpy(was, ls, LS); memcpy(r0, c.r, sizeof r0); static Spu c0; memcpy(&c0, &c, sizeof c); if (n.made_up < want_random) made_up<K>(n, c, ls, c0, was); const u8* at0 = at; u32 quiet0 = quiet; u64 p0 = polls, off0 = polls_off; u32 to = n.real(c, ls); n.calls++;
    if (!to) { if (memcmp(was, ls, LS)) { printf("  %s refused, but changed local store\n", n.name); n.bad++; } n.refused++; made.push_back(0); return 0; }
    memcpy(mine, ls, LS); memcpy(r1, c.r, sizeof r1); memcpy(ls, was, LS); memcpy(c.r, r0, sizeof r0); u32 home = spu::w0(r0[0]) & 0x3FFFC, sp = spu::w0(r0[1]) & 0x3FFFF, there; bool ok = true;
    // some functions end with a computed jump, through which the translated code runs on into the caller: there the interpreter is what is compared with. It knows no interrupts here, and afterwards all is done once more for real
    if (n.tail) { c.int_enabled = false; there = n.pc; while (there != home) there = spu_step(c, ls, there); }
    else {
    blocked = true; there = n.translated(c, ls, n.pc); if (!there) { memcpy(&c, &c0, sizeof c); memcpy(ls, was, LS); at = at0; quiet = quiet0; polls = p0; polls_off = off0; blocked = true; n.broken++; made.push_back(kBroken); return 0; }   // back to the start, and once more for real
    blocked = false; made.push_back((u32)(polls - p0)); }
    ok = to == there; if (!ok) printf("  %s: goes on at %X, translated at %X\n", n.name, to, there);
    for (u32 a = 0, shown = 0; a < LS; a += 16) if ((a < sp - 0x2000 || a >= sp) && memcmp(ls + a, mine + a, 16)) { bool all = true; for (u32 k = 0; k < 16; k += 4) if (memcmp(ls + a + k, mine + a + k, 4) && !unused(K, r0, a + k)) all = false; if (all) continue; ok = false; if (n.bad < 3 && shown++ < 6) { printf("  %s, call %llu: local store %05X: native", n.name, n.calls, a); for (u32 k = 0; k < 16; k += 4) printf(" %08X", (u32)ld32(mine + a + k)); printf(", translated"); for (u32 k = 0; k < 16; k += 4) printf(" %08X", (u32)ld32(ls + a + k)); printf("\n"); } }
    for (u32 k = 0; k < 128; k++) if ((k == 1 || (k == 3 && !nothing(K)) || k >= 80) && memcmp(&c.r[k], &r1[k], 16)) { ok = false; if (n.bad < 3) printf("  %s: r%u %08X, translated %08X\n", n.name, k, spu::w0(r1[k]), spu::w0(c.r[k])); }
    n.same += ok; n.bad += !ok; if (!ok) noticed(n.name, "recorded"); if (!n.tail) return there; memcpy(&c, &c0, sizeof c); memcpy(ls, was, LS); made.push_back(0); return 0; }
#ifdef TMX_SPU_COUNT                                                      // how often each block of the programs ran: TMX_REPLAY_HITS=file
namespace tmx { void spu_count(const SpuProgram&, u32) {} }
static void hits(const char* file) { if (FILE* f = fopen(file, "w")) { for (SpuHit* h = spu_hits; h; h = h->next) fprintf(f, "%s %X %u %u %llu\n", h->program, h->pc, h->count, h->plain, h->n); fclose(f); } }
#else
static void hits(const char*) {}
#endif
int main(int n, char** a) {
    FILE* f = fopen(a[1], "rb"); if (!f) return printf("no file\n"), 2; fseek(f, 0, SEEK_END); all.resize(ftell(f)); rewind(f); if (fread(all.data(), 1, all.size(), f) != all.size()) return 2; fclose(f); static u8* ls = (u8*)aligned_alloc(4096, LS); alignas(64) static Spu c; double best = 1e9; spu::enter_spu_float_mode(); spu_natives = [](const SpuProgram&) -> SpuNative* { return native; }; [&]<int... K>(std::integer_sequence<int, K...>) { ((natives[K].real = *natives[K].hook, natives[K].real ? *natives[K].hook = either<K> : nullptr), ...); }(std::make_integer_sequence<int, sizeof natives / sizeof *natives>()); const char* prof = getenv("TMX_REPLAY_PROFILE"); if (prof) profile_start();
    real_clear = spu_clear; if (real_clear) spu_clear = clear;
    for (int round = 0; round < (n > 2 ? atoi(a[2]) : 1); round++) {
        proving = !round && !getenv("TMX_REPLAY_UNPROVEN"); blocked = false; next_made = 0; if (proving) made.clear(); at = all.data(); quiet = 0; dues = polls = polls_off = commands = reads = writes = moved = 0; Head h = get<Head>(); if (h.magic != kMagic) return printf("no recording\n"), 2; memset(&c, 0, sizeof c); memcpy(c.r, at, sizeof c.r); at += sizeof c.r; memcpy(ls, at, LS); at += LS; c.ls = ls; c.bias = h.bias; c.fpscr = h.fpscr; c.srr0 = h.srr0; c.int_enabled = h.int_enabled; c.opened = h.opened;
        c.loaded_count = plain ? 0 : h.loaded_count; for (u32 i = 0; i < c.loaded_count; i++) { c.loaded[i].program = kSpuList[h.loaded[i].program]; c.loaded[i].bias = h.loaded[i].bias; c.loaded[i].lo = h.loaded[i].lo; c.loaded[i].hi = h.loaded[i].hi; }
        double t = now(); int why = setjmp(out); if (!why) {
#ifdef _WIN32
            ((_JUMP_BUFFER*)&out)->Frame = 0;                          // longjmp does not unwind: there is nothing to clean up between
#endif
            spu_run(c, ls, h.pc, kSpuExit); printf("  it ended by itself\n"); } t = now() - t; if ((!proving || (n > 2 ? atoi(a[2]) : 1) == 1) && t < best) best = t; if (wrong) break;
    }
#ifdef TMX_SPU_DOUBT
printf("registers that a call leaves alone: %llu looked at, %llu were others\n", (unsigned long long)spu::spu_doubted, (unsigned long long)spu::spu_doubts); wrong += spu::spu_doubts != 0;
#endif
if (clears) printf("clear: %llu calls, %llu rounds\n", clears, cleared); for (Native& x : natives) if (x.calls) printf("%s: %llu calls, %llu the same, %llu DIFFERENT, %llu with an interrupt in the middle, %llu refused\n", x.name, x.calls, x.same, x.bad, x.broken, x.refused); if (want_random) for (Native& x : natives) { printf("made up: %s: %llu cases, %llu DIFFERENT, %llu more refused (%llu of them after they had begun)\n", x.name, x.made_up, x.made_bad, x.made_refused, x.made_begun); wrong += (u32)std::min<u64>(x.made_bad, 1); }
    if (want_random && real_clear) {                                       // the loop that clears: whatever part of its rounds it does, the rest by the plain rule must give what the plain rule alone gives
        static u8 one[LS], two[LS]; u64 other = 0, none = 0; auto rest = [](u8* l, u32 a, u32 b, u32 base, const u8* x) { do { memcpy(l + (a + base & 0x3FFF0), x, 16); a += 16; } while (b > a); return a; };
        for (u64 i = 0; i < want_random; i++) { if (!(i & 1023)) { for (u32 k = 0; k < LS; k += 4) st32(one + k, rnd(~0u)); memcpy(two, one, LS); } u32 base = 16 * rnd(0x2000), a = 16 * rnd(64), b = rnd(12) ? a + rnd(3000) : rnd(64); alignas(16) u8 x[16]; for (u8& v : x) v = rnd(2) ? 0 : (u8)rnd(256); if (rnd(3)) memset(x, 0, 16); alignas(16) u8 turned[16]; for (u32 k = 0; k < 16; k++) turned[k] = x[15 - k];
            V from = _mm_set1_epi32((int)a); real_clear(one, 0, from, _mm_set1_epi32((int)b), _mm_load_si128((const V*)turned), _mm_set1_epi32((int)base)); u32 now_ = spu::w0(from); none += now_ == a; u32 e1 = rest(one, now_, b, base, x), e2 = rest(two, a, b, base, x); if (e1 != e2 || memcmp(one + (base & 0x3FFF0), two + (base & 0x3FFF0), 8192) || (!(i & 255) && memcmp(one, two, LS))) { if (other++ < 3) printf("  clear: from %X to %X at %X: DIFFERENT\n", a, b, base); noticed("clear", "made up"); memcpy(one, two, LS); } }
        printf("made up: clear: %llu cases, %llu DIFFERENT, %llu left to the translated code\n", want_random, other, none); wrong += other != 0; }
    if (breaks) printf("%llu interrupts that do nothing\n", broken_off);
    if (prof) profile_end(prof); if (const char* e = getenv("TMX_REPLAY_HITS")) hits(e);
    printf("%s: %zu of %zu MB, %.1f ms; %llu commands, %llu reads, %llu writes, %llu MB moved, %llu looks for interrupts (%llu at other places), %llu there, %llu instructions interpreted\n", wrong ? "DIFFERENT" : "the same", place() >> 20, all.size() >> 20, best * 1000, commands, reads, writes, moved >> 20, polls, polls_off, dues, c.interpreted); return wrong != 0;
}
