// Runs the game's own SPU functions twice, interpreted and translated, from the same random state and compares everything:
// registers, local store, channel traffic, next address. real IMAGES_DIR PART PARTS SEED
#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
using namespace tmx;
constexpr u32 kSize = 0x40000, kBack = 0x3FF00; static u64 traffic; static u32 reads; static const char* why; static u32 steps, limit;
static Spu* hung; struct Stopped {}; static volatile const char* now; static volatile u32 now_pc, now_steps, count; static volatile bool in_translated;
namespace tmx {
static u32 mix(u32 a, u32 b) { u64 x = (a ^ 0x9E3779B9ull) * 0x9E3779B97F4A7C15ull + b * 0xC2B2AE3D27D4EB4Full; return (u32)(x >> 32) ^ (u32)x; }
static void note(u32 kind, u32 a, u32 b) { traffic = (traffic ^ ((u64)kind << 48 | (u64)a << 32 | b)) * 0x100000001B3ull; traffic ^= traffic >> 31; }
u32 spu_read_channel(Spu&, u8*, u32 n) { note(1, n, 0); return n == 24 ? 0xFFFFFFFF : n == 27 ? 0 : mix(n, reads++) & 0xFFFF; }
u32 spu_channel_count(Spu&, u8*, u32 n) { note(2, n, 0); return 1; }
void spu_write_channel(Spu&, u8*, u32 n, u32 x) { note(3, n, x); }
static bool eventful; static u64 taken; bool spu_event_due(Spu&, bool) { static u32 n; if (!eventful || n++ % 5) return false; taken++; return true; }   // only in translated runs: the interpreter below does not ask
u32 spu_stop(Spu&, u8*, u32 s, u32 next) { note(4, s, next); return kSpuExit; }
void spu_bad(Spu& c, u32 pc, const char* what) { why = what; (void)c; (void)pc; throw Stopped(); }
}
static u64 seed; static u64 rnd() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
// The first register that is not the same, 128: none. In a job program the ones that the function is known to leave as rubbish do not count (SpuProgram::kept)
static u32 wrong(const SpuProgram& p, SpuFn* fn, const V* x, const V* y, bool stopped) {
    u64 m[2] = { ~0ull, ~0ull }; for (u32 n = 0; n < p.kept_count; n++) if (p.table[(p.kept[n].pc - p.lo) >> 2] == fn) { m[0] = p.kept[n].r[0]; m[1] = p.kept[n].r[1]; }
    if (p.kept_count && stopped) m[0] &= 15, m[1] &= ~0ull << 16;         // the kernel looks at no others; many runs end so because they return to nowhere
    for (u32 r = 0; r < 128; r++) if (m[r / 64] >> (r % 64) & 1 && memcmp(&x[r], &y[r], 16)) return r; return 128;
}
#include "walk.h"
int main(int argc, char** argv) {
    if (argc < 5) return 2; u32 part = atoi(argv[2]), parts = atoi(argv[3]); seed = 0x9E3779B97F4A7C15ull * (atoi(argv[4]) * 1000 + part + 1); spu::enter_spu_float_mode();
    std::thread([] { for (u32 old = 0, still = 0;;) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); u32 k = count; still = k == old && k && in_translated ? still + 1 : 0; old = k; if (still == 6) { printf("HANGS %s:%X, interpreted %u steps; now at %05X, link %05X, interrupts %s, %llu taken, back to %05X\n", (const char*)now, now_pc, now_steps, hung->interpreted_at, spu::w0(hung->r[0]), hung->int_enabled ? "on" : "off", taken, hung->srr0); fflush(stdout); _Exit(5); } } }).detach();
    u8* image = (u8*)_aligned_malloc(kSize, 4096), *la = (u8*)_aligned_malloc(kSize, 4096), *lb = (u8*)_aligned_malloc(kSize, 4096); static Spu a, b, a0; static u8 l0[kSize]; static V start[128]; static u32 mark[0x10000]; u32 stamp = 0; std::vector<u32> ran;
    u64 runs = 0, finished = 0, executed = 0, bad = 0, entered = 0, longest = 0, overwrote = 0, counted = 0; bool counter = false; u32 seen = 0;
    for (u32 n = 0; n < kSpuProgramCount; n++) {
        const SpuProgram& p = *kSpuList[n]; std::string f = std::string(argv[1]) + "/" + p.name + (p.kind ? ".bin" : ".elf"); FILE* h = fopen(f.c_str(), "rb"); if (!h) h = fopen((std::string("exe/system/spu/") + p.name + (p.kind ? ".bin" : ".elf")).c_str(), "rb"); if (!h) { printf("%s: no image\n", f.c_str()); return 2; } std::vector<u8> d(p.bytes); if (fread(d.data(), 1, d.size(), h) != d.size()) return 2; fclose(h);
        for (u32 k = 0; k < p.kept_count; k++) if (p.kept[k].pc == p.entry && ((p.kept[k].r[0] & 15) != 15 || ~p.kept[k].r[1] >> 16)) { printf("%s: its entry leaves rubbish in registers that the job module may read\n", p.name); return 1; }
        const bool made = strstr(p.name, "_made"); u32 at = p.relocatable ? 0x4000 + 0x80 * n : 0; memset(image, 0, kSize);
        if (p.kind) memcpy(image + (p.relocatable ? at : p.lo), d.data(), d.size()); else for (u32 x = 0; x < 2; x++) for (u32 k = 0; k < ld16(&d[44]); k++) { const u8* q = &d[ld32(&d[28]) + 32 * k]; if (ld32(q) == 1 && (ld32(q + 24) & 1) == x) memcpy(image + ld32(q + 8), &d[ld32(q + 4)], ld32(q + 16)); }      // code last: data may be linked for the place of an overlay
        u32 R = 0x20000; for (bool free = false; !free;) { free = true; for (u32 x = R; x < R + 0x8000 && free; x += 16) if (ld64(image + x) || ld64(image + x + 8)) free = false; if (!free) R += 0x1000; if (R > 0x35000) return 2; }  // random data goes where the program has nothing
        // Two programs of the sound engine (CLOSELY in tools/spu/translate.py) hand over only what somebody reads, and count on the rules of the SPU's C: with made-up registers and pointers in the middle of a function they are in a
        // state that no way leads to, and differ there without being wrong. They have their own test, made-up calls on real local stores that knows these rules: tests/spu/replay/calls.cpp
        if (!p.kind && p.kept_count) continue;
        for (u32 pc = p.lo; pc < p.hi; pc += 4) if (SpuFn* fn = p.table[(pc - p.lo) >> 2]) if (seen++ % parts == part) { bool once = false; for (int go = 0; go < 6; go++) {
            for (V& r : start) { u32 k = rnd() % 8; if (k < 4) { u32 x = R + (rnd() & 0x7FF0); r = _mm_set_epi32((int)x, (int)x + 16, (int)(rnd() & 63), 1); } else if (k < 6) r = _mm_set1_epi32((int)(rnd() & 31)); else r = _mm_set_epi32((int)(0x3F000000 + (rnd() & 0x1FFFFFF)), (int)(0xBF000000 + (rnd() & 0xFFFFFF)), 0x3F800000, (int)rnd()); }
            // r60 to r63, r75: where fuzz.py's functions keep their return address. So most runs that begin in the middle come back too; a job's function
            // must have a true one, else it goes on in the middle of a function that never called it, and finds the rubbish that the rules allow it to leave
            memset(&a, 0, sizeof a); memcpy(a.r, start, sizeof start); a.r[0] = _mm_set_epi32(kBack, 0, 0, 0); a.r[1] = _mm_set1_epi32(0x3E000); if (made && (go || p.kept_count)) for (u32 k : { 60, 61, 62, 63, 75 }) a.r[k] = a.r[0]; a.ls = la; spu_load(a, &p, at); a.bias = at; b = a; b.ls = lb; eventful = made && ld32(image); b.int_enabled = eventful;   // a program of fuzz.py that has something at address 0 to take interrupts: that only counts them, in r79
            memcpy(la, image, kSize); for (u32 x = R; x < R + 0x8000; x += 4) { u32 y = (u32)rnd(); st32(la + x, y & 1 ? R + (y >> 8 & 0x7FF0) : y & 2 ? y >> 27 : 0x3F000000 + (y >> 7)); } memcpy(lb, la, kSize);
            if (getenv("WATCH")) { a0 = a; memcpy(l0, la, kSize); } runs++; counter = false; bool changed = false; traffic = 0; reads = 0; u32 at0 = pc + at, x = at0; limit = 10000; why = nullptr; stamp++; ran.clear();
            try { for (steps = 0; x != kBack && x != kSpuExit && steps < limit; steps++) { x &= 0x3FFFC; if (x - R >= 0x8000 && ld32(la + x) != ld32(image + x)) changed = true; if (x - R >= 0x8000 && mark[x >> 2] != stamp) { mark[x >> 2] = stamp; ran.push_back(x); } if (x - R < 0x8000) { u32 w = ld32(la + x); for (u32 k : { 0, 7, 14, 21 }) counter |= eventful && (w >> k & 127) == 79; counter |= made && p.kept_count; } x = spu_step(a, la, x); } } catch (Stopped&) { continue; }
            if (x != kBack && x != kSpuExit) continue;
            if (counter) { counted++; continue; }        // random data that ran as code: it names r79, where only the translated run counts its interrupts, or it follows a job's function, which leaves rubbish in registers by the rules
            // code that the run overwrote cannot be compared: translated code would not see the change
            // (also when the old instruction is there again at the end)
            for (u32 y : ran) if (memcmp(la + y, image + y, 4)) changed = true; if (changed) { overwrote++; continue; }
            u64 ta = traffic; now = p.name; now_pc = pc; now_steps = steps; finished++; count = count + 1; once = true; executed += steps; if (steps > longest) longest = steps; traffic = 0; reads = 0; u32 y; spu::enter_spu_float_mode();
            hung = &b; in_translated = true; try { y = spu_run(b, lb, at0, kBack); } catch (Stopped&) { y = 1; }
            in_translated = false; if (eventful) { b.r[79] = a.r[79]; b.int_enabled = a.int_enabled; } u32 r = wrong(p, fn, a.r, b.r, x == kSpuExit); bool regs = r == 128, ls = !memcmp(la, lb, kSize); if (y != x || !regs || !ls || ta != traffic || a.fpscr != b.fpscr || a.int_enabled != b.int_enabled) { if (bad++ < 6) { printf("DIFFERENT %s:%X after %u steps: ends %X/%X, first register %u, local store %s, traffic %s\n", p.name, pc, steps, x, y, r, ls ? "same" : "differs", ta == traffic ? "same" : "differs"); fflush(stdout);
                if (getenv("WATCH")) for (u32 k = 0; k < 128; k++) if (memcmp(&a.r[k], &b.r[k], 16)) printf("  r%u %08X %08X %08X %08X / %08X %08X %08X %08X, at first %08X\n", k, ((u32*)&a.r[k])[3 - 0], ((u32*)&a.r[k])[3 - 1], ((u32*)&a.r[k])[3 - 2], ((u32*)&a.r[k])[3 - 3], ((u32*)&b.r[k])[3 - 0], ((u32*)&b.r[k])[3 - 1], ((u32*)&b.r[k])[3 - 2], ((u32*)&b.r[k])[3 - 3], ((u32*)&start[k])[3 - 0]);
                if (getenv("WATCH")) { static u8 l3[kSize]; reads = 0; Spu q = a0; memcpy(l3, l0, kSize); q.ls = l3; u32 z = at0; printf("  the way:"); for (u32 k = 0; k < steps; k++) { u32 t = z & 0x3FFFC; z = spu_step(q, l3, t); if (t - R < 0x8000) printf(" [%08X, r79 is %08X/%08X]", ld32(l0 + t), ((u32*)&a.r[79])[3], spu::w0(b.r[79])); if (z != t + 4) printf(" %X>%X", t, z); } puts(""); }
                if (getenv("WATCH")) { static Spu q; q = a0; static u8 l2[kSize]; memcpy(l2, l0, kSize); q.ls = l2; reads = 0; rubbish.clear(); try { walk(q, l2, at0, kBack); } catch (Stopped&) {} for (auto& x : rubbish) printf("  rubbish read at %05X (linked %05X) r%u, left by %05X (%05X), %llu times\n", x.pc, x.pc - q.bias, x.r, x.from, x.from - q.bias, x.n); }
                if (getenv("WATCH") && !ls) { // who wrote what is different: the interpreter once more
                    u32 w = 0; while (!memcmp(la + w, lb + w, 4)) w += 4; w &= ~15u; printf("local store %05X:", w); for (u32 k = 0; k < 16; k += 4) printf(" %08X/%08X", ld32(la + w + k), ld32(lb + w + k)); puts("");
                    static Spu q; q = a0; static u8 l2[kSize]; memcpy(l2, l0, kSize); q.ls = l2; u8 was[16]; memcpy(was, l2 + w, 16); reads = 0; u32 z = at0; for (u32 k = 0; k < steps; k++) { u32 at = z & 0x3FFFC; z = spu_step(q, l2, at); if (memcmp(was, l2 + w, 16)) { memcpy(was, l2 + w, 16); printf("  written by %05X (linked %05X), step %u\n", at, at - q.bias, k); } }
                } } }
        } entered += once; }
    }
    printf("entries %u compared %llu runs %llu finished %llu instructions %llu longest %llu different %llu overwrote %llu interrupts %llu ran data %llu\n", (seen + parts - 1 - part) / parts, entered, runs, finished, executed, longest, bad, overwrote, taken, counted); return bad != 0;
}
