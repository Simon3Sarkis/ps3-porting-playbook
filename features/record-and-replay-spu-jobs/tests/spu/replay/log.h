// What an SPU program receives and gives in a recording (record.cpp) and how it is played again (replay.cpp).
// File: Head, the 128 registers, 256 KB of local store, then events: u8 kind and what stands behind it in the enum
#pragma once
#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
using namespace tmx;
constexpr u32 kMagic = 0x31535054, LS = 0x40000;
struct Loaded { u32 program, bias, lo, hi; }; struct Head { u32 magic, pc, bias, fpscr, srr0, int_enabled, opened, loaded_count; Loaded loaded[16]; };
enum Kind : u8 {
    READ = 1,     // u8 channel, u32 value
    COUNT,        // u8 channel, u32 value
    WRITE,        // u8 channel, u32 value: the program must give the same
    COMMAND,      // u8 op, u64 hash of what it sends (0: nothing); then what the command did, up to DONE
    QUIET,        // u32 n: so often in a row nothing was due
    DUE,          // an interrupt
    STOP,         // u32 signal, u32 next
    LOAD, GONE,   // u32 program, u32 at; u32 k, u32 from, u32 to
    TABLE,        // u32 n, n times Loaded: what is loaded now
    DATA,         // u32 at, u32 n, bytes: what stands in local store now
    DONE, END,
    NATIVE };     // u8 did it; if so the 128 registers and what changed in local store, up to DONE: a job done by effects_*.cpp or left out by post_game.cpp
inline u64 hash_of(const u8* p, u32 n) { u64 h = 0x9E3779B97F4A7C15ull ^ n; for (; n >= 8; n -= 8, p += 8) { u64 x; memcpy(&x, p, 8); h = (h ^ x) * 0xFF51AFD7ED558CCDull; h ^= h >> 32; } for (; n; n--, p++) h = (h ^ *p) * 0x100000001B3ull; return h | 1; }
inline u32 number_of(const SpuProgram* p) { for (u32 i = 0; i < kSpuProgramCount; i++) if (kSpuList[i] == p) return i; return ~0u; }
struct Dma { u32 lsa, eah, eal, size, tag; void write(u32 k, u32 x) { if (k == 16) lsa = x; else if (k == 17) eah = x; else if (k == 18) eal = x; else if (k == 19) size = x & 0x7FFF; else if (k == 20) tag = x; } };
// every piece of local store a command touches: f(at, bytes, does it send)
template <class F> void pieces_of(const u8* ls, const Dma& d, u32 op, F f) {
    op &= 0xFF; if (op == 0xD0) return f(d.lsa & (LS - 128), 128u, false); if (op == 0xB4 || op == 0xB0 || op == 0xB8) return f(d.lsa & (LS - 128), 128u, true); if (op >= 0x80) { if (op >= 0xA0 && op <= 0xA2) f(d.lsa & (LS - 1), 4u, true); return; }
    bool get = op & 0x40; if (!(op & 4)) { if (d.size) f(d.lsa & (LS - 1), d.size, !get); return; }
    u32 l = d.lsa; for (u32 at = d.eal, left = d.size; left >= 8; at += 8, left -= 8) { const u8* e = ls + (at & (LS - 8)); u32 n = (u32)ld32(e) & 0x7FFF, ea = (u32)ld32(e + 4); if (n) f(((l & ~15u) | (ea & 15)) & (LS - 1), n, !get); l = (l & ~15u) + (n + 15 & ~15u); }
}
