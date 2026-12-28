// Control flow that the random runs do not reach for certain, on hand-made programs: deep recursion, long loops, calls between two loaded
// programs, relocation, unloading. Uses two of the game's own programs only as places in local store.
#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tmx; namespace tmx { u32 spu_row(Spu& c, u8* ls, u32 pc); }
namespace tmx { u32 spu_read_channel(Spu&, u8*, u32) { return 0; } u32 spu_channel_count(Spu&, u8*, u32) { return 1; } void spu_write_channel(Spu&, u8*, u32, u32) {} void spu_command(Spu&, u8*, u32) {} static int due; bool spu_event_due(Spu&, bool window) { return window && due && !--due; } u32 spu_stop(Spu&, u8*, u32, u32);  void spu_bad(Spu&, u32 pc, const char* w) { printf("bad %X %s\n", pc, w); exit(3); } }
static u32 most, now; static SPU_FN(down); static SPU_FN(spin); static SPU_FN(other); static SPU_FN(old); static SPU_FN(fresh); static bool resumed, replaces;
static SpuFn* const ta[] = { down, nullptr, down, nullptr, spin, nullptr, nullptr, nullptr }; static SpuFn* const tb[] = { other, nullptr, other, nullptr };
extern const SpuProgram pa = { "a", 0, 0x4000, 0x4020, 0x4000, false, 0, 0, ta }, pb = { "b", 1, 0, 0x10, 0, true, 0, 0, tb };
static SPU_FN(down) { // f(n): $3 = n ? 1 + f(n - 1) : 0, the return address kept in $80 downwards on a guest stack at $1
    if (pc == 0x4008) goto L8;
    now++; if (c.depth > most) most = c.depth;
    if (!spu::w0(c, 3)) { c.r[3] = _mm_setzero_si128(); return spu::go(c.r[0]); }
    spu::stqd(ls, c.r[0], c.r[1], 0); c.r[1] = spu::ai(c.r[1], -16); c.r[3] = spu::ai(c.r[3], -1);
    c.r[0] = spu::word0(0x4008); if (u32 n = spu_call(c, ls, down, 0x4000); n != 0x4008) return n;
L8: c.r[3] = spu::ai(c.r[3], 1); c.r[1] = spu::ai(c.r[1], 16); c.r[0] = spu::lqd(ls, c.r[1], 0); return spu::go(c.r[0]);
}
static SPU_FN(spin) { c.r[3] = spu::ai(c.r[3], -1); if (spu::w0(c, 3)) { [[clang::musttail]] return spin(c, ls, 0x4010); } return spu::go(c.r[0]); }
static SPU_FN(other) { // relocatable: calls the first program by address, then checks that its own base is back
    const u32 B = c.bias; if (pc == B + 8) goto L8; c.r[90] = c.r[0]; c.r[0] = spu::word0(B + 8); if (u32 n = spu_call_at(c, ls, pb, B, 0x4000, B + 8); n != B + 8) return n;
L8: if (c.bias != B) { printf("base lost\n"); exit(1); } return spu::go(c.r[90]);
}
// A program calls outside, what it calls is replaced together with it, and the new code passes through the old return address (as a word that is
// interpreted): the old program must not go on there. The game's sound did this once in a hundred times.
static SpuFn* const tc[] = { old, nullptr, old, nullptr }, *const td[] = { fresh, nullptr, nullptr, nullptr };
extern const SpuProgram pc_ = { "c", 0, 0x6000, 0x6010, 0x6000, false, 0, 0, tc }, pd = { "d", 0, 0x6000, 0x6010, 0x6000, false, 0, 0, td };
static SPU_FN(old) { if (pc == 0x6008) { resumed = true; return spu::go(c.r[90]); } c.r[90] = c.r[0]; if (u32 n = spu_call_outside(c, ls, 0x7000, 0x6008); n != 0x6008) return n; resumed = true; return spu::go(c.r[90]); }
static SPU_FN(fresh) { return 0x6004; }
u32 tmx::spu_stop(Spu& c, u8*, u32, u32) { if (!replaces) return kSpuExit; replaces = false; spu_load(c, &pd, 0); return 0x6000; }   // at 7000: the word 0 is `stop`
// Two programs that hand over to each other by calls and never return
static u32 deepest; static SPU_FN(give); static SPU_FN(take); static SpuFn* const te[] = { give, nullptr, give, nullptr }, *const tf[] = { take, nullptr, take, nullptr };
extern const SpuProgram pe = { "e", 0, 0x5000, 0x5010, 0x5000, false, 0, 0, te }, pf = { "f", 0, 0x5800, 0x5810, 0x5800, false, 0, 0, tf };
static SPU_FN(give) { if (c.nested > deepest) deepest = c.nested; if (pc == 0x5008) { printf("came back\n"); exit(1); } if (!spu::w0(c, 3)) { c.r[3] = spu::word0(7); return 0x3FF00; } c.r[3] = spu::ai(c.r[3], -1); if (u32 n = spu_call_at(c, ls, pe, 0, 0x5800, 0x5008); n != 0x5008) return n; return 0; }
static SPU_FN(take) { if (u32 n = spu_call_at(c, ls, pf, 0, 0x5000, 0x5808); n != 0x5808) return n; return 0; }
int main() {
    u8* ls = (u8*)_aligned_malloc(0x40000, 4096); memset(ls, 0, 0x40000); static Spu c; c.ls = ls; spu::enter_spu_float_mode(); int bad = 0;
    auto run = [&](const char* name, u32 at, u32 n, u32 want) { c.r[0] = spu::word0(0x3FF00); c.r[1] = _mm_set1_epi32(0x3FE00); c.r[3] = _mm_set1_epi32((int)n); most = 0; u32 e = spu_run(c, ls, at, 0x3FF00); bool ok = e == 0x3FF00 && spu::w0(c, 3) == want && spu::w0(c, 1) == 0x3FE00 && !c.depth && !c.until; bad += !ok; printf("%-34s %s (deepest %u)\n", name, ok ? "right" : "WRONG", most); };
    spu_load(c, &pa, 0); spu_load(c, &pb, 0x8000); run("recursion 10", 0x4000, 10, 10); run("recursion 9000, unwinds the host", 0x4000, 9000, 9000); run("50 million tail calls", 0x4010, 50000000, 0); run("a call into the other program", 0x8000, 700, 700);
    spu_load(c, &pb, 0x9000); run("the same program at a second place", 0x9000, 30, 30); u32 k = c.loaded_count; spu_load(c, &pb, 0x9000); bool ok = c.loaded_count == k; bad += !ok; printf("%-34s %s\n", "overwriting replaces a program", ok ? "right" : "WRONG");
    auto check = [&](const char* name, bool ok) { bad += !ok; printf("%-34s %s\n", name, ok ? "right" : "WRONG"); };
    auto left = [&](const SpuProgram& p, u32 lo, u32 hi) { for (u32 i = 0; i < c.loaded_count; i++) if (c.loaded[i].program == &p) return c.loaded[i].lo == lo && c.loaded[i].hi == hi; return lo == hi; };
    for (u32 a = 0x6000; a < 0x6010; a += 4) *(u32*)(ls + a) = _byteswap_ulong(0x40200000); *(u32*)(ls + 0x600C) = _byteswap_ulong(0x35000000 | 90 << 7);   // nop, nop, nop, bi $90
    spu_load(c, &pc_, 0); replaces = true; run("a return address that is gone", 0x6000, 5, 5); check("  the old program did not go on", !resumed && !replaces);
    spu_load(c, &pe, 0); spu_load(c, &pf, 0); run("a million calls that never return", 0x5000, 1000000, 7); check("  few of them at a time", deepest == 64);
    spu_load(c, &pa, 0); auto at = [&](const SpuProgram& p) { u32 i = 0; while (i < c.loaded_count && c.loaded[i].program != &p) i++; return i; };
    spu_overwritten(c, at(pa), 0x4018, 0x5000); check("the end overwritten", left(pa, 0x4000, 0x4018)); spu_overwritten(c, at(pa), 0x3000, 0x4008); check("the beginning overwritten", left(pa, 0x4008, 0x4018));
    spu_overwritten(c, at(pa), 0x4018, 0x4100); check("next to it", left(pa, 0x4008, 0x4018)); spu_overwritten(c, at(pa), 0x4000, 0x5000); check("all of it overwritten", left(pa, 0, 0));
    constexpr u32 ROOM = sizeof c.loaded / sizeof c.loaded[0]; static SpuProgram many[ROOM + 1]; c.loaded_count = 0; for (u32 i = 0; i <= ROOM; i++) { many[i] = pa; many[i].lo = 0x10000 + i * 0x800; many[i].hi = many[i].lo + 0x20; if (i == ROOM) c.loaded[at(many[0])].used = ++c.clock; spu_load(c, &many[i], 0); } check("one too many takes the oldest one's place", c.loaded_count == ROOM && at(many[1]) == ROOM && at(many[0]) < ROOM && at(many[ROOM]) < ROOM); check("  there is room for a manager and 40 pieces", ROOM > 40);
    // Rows of whole registers stored and loaded, done in one go: the same as single steps, also when a row writes over itself, reaches the end of the memory, or has a program or an awaited address in its middle
    {
        u8* l2 = (u8*)_aligned_malloc(0x40000, 4096); static Spu d; u32 x = 7, wrong = 0, rows = 0, longest = 0, cut = 0; auto rnd = [&] { return x = x * 1664525 + 1013904223, x >> 8; }; const u32 loaded_was = c.loaded_count;
        for (u32 n = 0; n < 200000; n++) {
            const u32 from = n % 3 ? 0x3FEC0 + rnd() % 64 * 4 : 0x20000 + rnd() % 4000 * 4, len = rnd() % 90; for (u32 i = 0; i < 24; i++) ((u32*)ls)[(from / 4 - 8 + rnd() % 110) & 0xFFFF] = rnd() * 2654435761u; for (u32 i = 0; i < 128; i++) c.r[i] = _mm_set_epi32((int)rnd(), (int)(0x20800000 | rnd() & 0x7FFFFF), (int)rnd(), (int)(rnd() * 40503));
            for (u32 i = 0; i < len && from + i * 4 < 0x40000; i++) { const u32 near_ = rnd() % 40 ? rnd() & 0xFFFF : (from >> 2) + rnd() % 80; *(u32*)(ls + from + i * 4) = _byteswap_ulong((rnd() & 1 ? 0x41u : 0x61u) << 23 | (near_ & 0xFFFF) << 7 | rnd() % 128); }
            SpuUntil until{ rnd() % 4 ? 0x100u : from + rnd() % 40 * 4, nullptr }; c.until = &until; c.loaded_count = 0; if (rnd() % 4 == 0) { c.loaded[0].program = &pa; c.loaded[0].lo = from + 4 + rnd() % 60 * 4; c.loaded[0].hi = c.loaded[0].lo + 32; c.loaded_count = 1; }
            memcpy(l2, ls, 0x40000 - 0x20000 * (n % 3 != 0) * 0); memcpy(d.r, c.r, sizeof c.r); const u32 to = spu_row(c, ls, from); u32 pc = from, steps = 0; const u32 stop = c.loaded_count ? c.loaded[0].lo : 0x40000;
            while (pc < 0x40000) { const u32 w = _byteswap_ulong(*(u32*)(l2 + pc)); if (w >> 23 != 0x41 && w >> 23 != 0x61 || steps && pc == until.pc || pc == stop) break; const u32 next = spu_step(d, l2, pc); steps++; pc = next ? next : 0x40000; }
            wrong += to != (pc & 0x3FFFC) || memcmp(l2, ls, 0x40000) || memcmp(d.r, c.r, sizeof c.r); rows += steps > 0; longest = std::max(longest, steps); cut += pc == until.pc || pc == stop; if (n > 3000 && n % 3 == 0) n += 60;
        }
        c.until = nullptr; c.loaded_count = loaded_was; _aligned_free(l2); check("rows of stores and loads", !wrong && rows > 1500 && longest > 60 && cut > 100); printf("    %u rows, the longest %u, %u cut short, %u wrong\n", rows, longest, cut, wrong);
    }
    // Repairs of the game's mistakes in the image in memory: at its place in the game's memory, one word each, and never over something else
    static const SpuRepair fix[] = { { 0x1430, 0x40800085, 0x40800005 }, { 0x10, 0x12345678, 0x9ABCDEF0 } }; SpuProgram r = pa; r.guest = 0x2000; r.bytes = 0x2000; r.repair_count = 2; r.repairs = fix; std::vector<u8> memory(0x5000, 0xEE), was = memory; u32 there = 0;
    auto word = [&](u32 a, u32 x) { *(u32*)&memory[a] = _byteswap_ulong(x); }; word(0x3430, 0x40800085); word(0x2010, 0x11111111); was = memory; check("a repair", spu_repair(r, 0, memory.data(), there) == 1 && *(u32*)&memory[0x3430] == _byteswap_ulong(0x40800005));
    *(u32*)&was[0x3430] = _byteswap_ulong(0x40800005); check("  only its word", memory == was); check("  done once", spu_repair(r, 0, memory.data(), there) == 0 && memory == was); check("  something else there", spu_repair(r, 1, memory.data(), there) == -1 && there == 0x11111111 && memory == was);
    // Last, for it needs a program of the first game. Interrupts: the wait loop of the game's sound program, translated and then interpreted (2BE0 to 2CB0). At address 0 stands bi $90, the end of the run
    std::vector<u8> image(0x3180); FILE* f = fopen("exe/game/spu/41_policy_ED6280.bin", "rb"); if (!f || fread(image.data(), 1, 0x2E00, f) < 0x2C00) { printf("the interrupts were not tried: they need the first game's sound program (41_policy_ED6280)\n"); return bad; } fclose(f);
    const SpuProgram* policy = nullptr; for (u32 k = 0; k < kSpuProgramCount; k++) if (!strcmp(kSpuList[k]->name, "41_policy_ED6280")) policy = kSpuList[k]; if (!policy) return bad + 100;
    for (int how = 0; how < 2; how++) for (int n = 1; n < 40; n += 19) {
        memset(ls, 0, 0x4000); memcpy(ls + 0xA00, image.data(), 0x2E00); *(u32*)ls = _byteswap_ulong(0x35000000 | 90 << 7); *(u32*)(ls + 0x12A0) = _byteswap_ulong(1); memset(ls + 0x12F0, 255, 16);
        c.loaded_count = 0; if (!how) spu_load(c, policy, 0); c.r[90] = spu::word0(0x3FF00); c.srr0 = 0; c.int_enabled = false; due = n; run(how ? "an interrupt, interpreted" : "an interrupt, translated", 0x2BE0, 6, 6);
        check("  comes in the loop", !due && !c.int_enabled && c.srr0 >= 0x2BE0 && c.srr0 <= 0x2CB4 && (how || c.srr0 == 0x2CB0));
    }
    return bad;
}
