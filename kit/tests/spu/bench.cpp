// Runs recorded jobs of the game again: bench FILE [REPEATS] [PROGRAM] [check]. Times are the best of the repeats, added up per program
#include <tmx/spu.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
using namespace tmx;
struct JobHead { u32 magic, version; char program[40]; u32 bytes, bias, pc, back, fpscr, interrupts; double at, ms; u32 flip, loaded, spu, tape; struct { char name[40]; u32 bias, lo, hi, pad; } l[16]; };
static const u8* t, *te; static bool check; static u32 bad; static const char* first; static char note[200];
struct Gone {}; [[noreturn]] static void off(const char* w, u32 x = 0, u32 y = 0) { if (!first) { snprintf(note, 200, "%s (%X, tape %X)", w, x, y); first = note; } throw Gone(); }
static u32 word() { if (t >= te) off("tape ends"); u32 x; memcpy(&x, t, 4); t += 4; return x; }
static u32 peek() { if (t >= te) return 0; u32 x; memcpy(&x, t, 4); return x & 255; }
namespace tmx {
u32 spu_read_channel(Spu&, u8*, u32 n) { u32 x = word(); if (x != (1 | n << 8)) off("reads another channel", n, x); return word(); }
u32 spu_channel_count(Spu&, u8*, u32 n) { u32 x = word(); if (x != (2 | n << 8)) off("counts another channel", n, x); return word(); }
static void moves(u8* ls) {
    for (;;) { u32 k = peek(); if (k == 9) { t += 4; continue; } if (k < 5 || k > 8) return; t += 4; u32 put = word(), lsa = word(); word(); u32 n = word(); lsa &= 0x3FFFF; const u8* d = t; t += n + 3 & ~3u;
        if (k == 6 || (k == 5 && !put)) memcpy(ls + lsa, d, n); else if (check && memcmp(ls + lsa, d, n)) { bad++; if (!first) { snprintf(note, 200, "writes other data from %X, %X bytes", lsa, n); first = note; } } }
}
void spu_write_channel(Spu&, u8* ls, u32 n, u32 v) { u32 x = word(); if (x != (3 | n << 8)) off("writes another channel", n, x); u32 w = word(); if (check && w != v) off("writes another value", v, w); moves(ls); }
bool spu_event_due(Spu&, bool) { return false; }
u32 spu_stop(Spu&, u8* ls, u32, u32 next) { word(); word(); moves(ls); return next; }
static Spu c;
#ifdef TMX_SPU_COUNT
struct Odd { const char* p; u32 pc, bias; u64 n; }; static std::vector<Odd> odds; extern u32 spu_count_why;
void spu_count(const SpuProgram& p, u32 pc) { u32 x = pc - (p.relocatable ? c.bias : 0); for (Odd& o : odds) if (o.p == p.name && o.pc == x && o.bias == spu_count_why) { spu_count_why = 0; o.n++; return; } odds.push_back({ p.name, x, spu_count_why, 1 }); spu_count_why = 0; }
#endif
void spu_bad(Spu&, u32 pc, const char* what) { (void)what; off("bad", pc); }
}
#include "walk.h"
double tsc_rate(); void sampler_start(const char*); void sampler_stop(); int main(int argc, char** argv) {
    if (argc < 2) return 2; u32 rep = argc > 2 ? atoi(argv[2]) : 5; int only = argc > 3 ? atoi(argv[3]) : -1; check = argc > 4; spu::enter_spu_float_mode();
    FILE* f = fopen(argv[1], "rb"); if (!f) return 2; _fseeki64(f, 0, SEEK_END); size_t size = _ftelli64(f); _fseeki64(f, 0, SEEK_SET); std::vector<u8> d(size); if (fread(d.data(), 1, size, f) != size) return 2; fclose(f);
    struct Sum { u32 n = 0, wrong = 0; double ms = 0, was = 0; u64 odd = 0; std::string why; }; std::map<std::string, Sum> sums; u8* ls = (u8*)_aligned_malloc(0x40000, 4096);
    u64 q0 = __rdtsc(); double rate = tsc_rate(); (void)q0; double total = 0;
    if (getenv("PROF")) sampler_start(getenv("PROF"));
    for (size_t at = 0; at + sizeof(JobHead) <= size;) {
        JobHead h; memcpy(&h, &d[at], sizeof h); const u8* regs = &d[at] + sizeof h, *l0 = regs + 2048, *regs2 = l0 + 0x40000, *l1 = regs2 + 2048, *tape = l1 + 0x40000; at += h.bytes; if (h.magic != 0x4A584D54) return 3;
        u32 k = 0; while (k < kSpuProgramCount && strcmp(kSpuList[k]->name, h.program)) k++; if (only >= 0 && (int)k != only) continue; char key[60]; snprintf(key, 60, "p%02u %s", k, h.program); Sum& s = sums[key]; double best = 1e9; bool wrong = false;
        for (u32 r = 0; r < rep; r++) {
            memset(&c, 0, sizeof c); memcpy(c.r, regs, 2048); memcpy(ls, l0, 0x40000); c.ls = ls; c.fpscr = h.fpscr; c.int_enabled = h.interrupts; c.bias = h.bias;
            for (u32 i = 0; i < h.loaded; i++) for (u32 p = 0; p < kSpuProgramCount; p++) if (!strcmp(kSpuList[p]->name, h.l[i].name)) c.loaded[c.loaded_count++] = { kSpuList[p], h.l[i].bias, h.l[i].lo, h.l[i].hi, 0 };
            t = tape; te = tape + h.tape; first = nullptr; bad = 0; u32 e = 0; u64 a = __rdtsc(); try { e = getenv("KEPT") ? walk(c, ls, h.pc, h.back) : spu_run(c, ls, h.pc, h.back); } catch (Gone&) {} double ms = (__rdtsc() - a) / rate; if (ms < best) best = ms; spu::enter_spu_float_mode();
            if (!first && e != h.back) { first = "ends elsewhere"; } u32 x = 0; const SpuProgram& P = *kSpuList[k]; SpuFn* fn = spu_find(P, h.bias, h.pc); u64 m[2] = { ~0ull, ~0ull }; for (u32 n = 0; n < P.kept_count; n++) if (P.table[(P.kept[n].pc - P.lo) >> 2] == fn) { m[0] = P.kept[n].r[0]; m[1] = P.kept[n].r[1]; }
            while (x < 128 && (!(m[x / 64] >> (x % 64) & 1) || !memcmp(&c.r[x], regs2 + 16 * x, 16))) x++; if (check && !first && x < 128) { snprintf(note, 200, "register %u", x); first = note; } if (check && !first && memcmp(ls, l1, 0x40000)) { u32 x = 0; while (ls[x] == l1[x]) x++; snprintf(note, 200, "local store at %X", x); first = note; }
            if (first && !wrong) { wrong = true; if (s.why.empty()) s.why = first; }
        }
        s.n++; s.wrong += wrong; s.ms += best; s.was += h.ms; s.odd += c.interpreted; total += best;
    }
    if (getenv("KEPT")) { printf("%llu instructions, %llu returns, %zu places read rubbish\n", walked, returns, rubbish.size()); for (auto& x : rubbish) printf("rubbish %s %05X r%u, left by the function at %05X, %llu times\n", x.p, x.pc, x.r, x.from, x.n); }
    sampler_stop();
    std::vector<std::pair<std::string, Sum>> v(sums.begin(), sums.end()); std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.ms > b.second.ms; });
    printf("%-26s %5s %9s %9s %11s %s\n", "program", "jobs", "ms", "in game", "interpreted", "wrong"); for (auto& [n, s] : v) printf("%-26s %5u %9.3f %9.3f %11llu %u %s\n", n.c_str(), s.n, s.ms, s.was, s.odd, s.wrong, s.why.c_str()); printf("total %.3f ms\n", total);
#ifdef TMX_SPU_COUNT
    for (SpuSite* q = spu_sites; q; q = q->next) if (q->huge) printf("site;%s;%s;%u;%llu;%llu\n", q->program, q->who, q->r, q->huge, q->n);
    for (SpuSize* q = spu_sizes; q; q = q->next) { printf("size;%s;%X;%u;", q->program, q->pc, q->r); for (u32 i = 0; i < 64; i++) if (q->n[i]) printf("%d:%u ", (int)i * 4 - 123, q->n[i]); puts(""); }
    for (SpuHit* q = spu_hits; q; q = q->next) printf("hit;%s;%X;%u;%u;%llu\n", q->program, q->pc, q->count, q->plain, q->n);
#endif

#ifdef TMX_SPU_COUNT
       std::sort(odds.begin(), odds.end(), [](auto& a, auto& b) { return a.n > b.n; }); for (u32 i = 0; i < odds.size() && i < 60; i++) printf("gives up %-24s %05X r%u,%u %llu\n", odds[i].p, odds[i].pc, odds[i].bias >> 4, odds[i].bias & 15, odds[i].n);
#endif
   
}
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
double tsc_rate() { LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); SetThreadAffinityMask(GetCurrentThread(), 1 << 4); SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS); QueryPerformanceCounter(&a); u64 x = __rdtsc(); do QueryPerformanceCounter(&b); while (b.QuadPart - a.QuadPart < f.QuadPart / 10); return (__rdtsc() - x) / ((b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart); }

// samples of where the first thread stands: `address count` lines, addresses relative to the image. The map allocates: never while the other thread, which may hold the heap's lock, stands still
#include <thread>
#include <unordered_map>
static std::thread sampler; static volatile bool sampling; static HANDLE target;
void sampler_start(const char* name) {
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &target, 0, FALSE, DUPLICATE_SAME_ACCESS); sampling = true; std::string file = name;
    sampler = std::thread([file] { SetThreadAffinityMask(GetCurrentThread(), 1 << 6); std::unordered_map<u64, u32> h; u64 base = (u64)GetModuleHandleA(nullptr), next = __rdtsc();
        while (sampling) { alignas(16) CONTEXT x{}; x.ContextFlags = CONTEXT_CONTROL; if (SuspendThread(target) != (DWORD)-1) { bool ok = GetThreadContext(target, &x); ResumeThread(target); if (ok) h[x.Rip - base]++; } next += 200000 + (next >> 7) % 9973; while (__rdtsc() < next) _mm_pause(); }
        FILE* f = fopen(file.c_str(), "w"); for (auto& [a, n] : h) fprintf(f, "%llx %u\n", a, n); fclose(f); });
}
void sampler_stop() { if (sampling) { sampling = false; sampler.join(); } }
