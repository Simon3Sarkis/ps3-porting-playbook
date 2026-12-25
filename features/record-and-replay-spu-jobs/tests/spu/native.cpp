// Compares the native versions of SPU programs (runtime/src/effects_*.cpp) with the recordings of the game and with the translated programs. See native.py.
//   native FILE... [--only 33,34] [--some N] [--random N] [--seed S] [--time N] [--each] [--loop N] [--case JOB STATE]   (a random case again, as printed)
// Recorded: the console's memory is built from what the job read, the native version runs, then all of that memory has to be what the recorded job left, and
// local store and registers untouched. Random: parameters and pictures are changed, and the translated program, with transfers from that memory, tells what is right.
#include "effects_simd.h"
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>
using namespace tmx;
namespace tmx::rt { u8* g; }
constexpr u32 LS = 0x40000;
struct Head { u32 magic, version; char program[40]; u32 bytes, bias, pc, back, fpscr, interrupts; double at, ms; u32 flip, loaded, spu, tape; struct { char name[40]; u32 bias, lo, hi, pad; } l[16]; };
struct Job { const Head* h; const u8 *regs, *ls, *regs2, *ls2; const u32 *tape, *end; u32 program, number; };
struct Wrong { char text[300]; };
[[noreturn]] static void wrong(const char* f, ...) { Wrong w; va_list a; va_start(a, f); vsnprintf(w.text, sizeof w.text, f, a); va_end(a); throw w; }
// ---- two copies of the console's memory: A what has to come out, B where the native version works
static u8 *A, *B; static std::set<u32> pages, touched;
static void touch(u32 ea, u32 n) { for (u32 p = ea >> 12; p <= (ea + n - 1) >> 12; p++) { touched.insert(p); if (pages.insert(p).second) for (u8* w : { A, B }) { if (!VirtualAlloc(w + ((u64)p << 12), 4096, MEM_COMMIT, PAGE_READWRITE)) wrong("no memory"); memset(w + ((u64)p << 12), 0xCB, 4096); } } }
static void same_memory(const std::set<u32>& in, const char* who) {
    for (u32 p : in) if (u64 at = (u64)p << 12; memcmp(A + at, B + at, 4096)) { u32 k = 0, n = 0; while (A[at + k] == B[at + k]) k++; for (u32 i = 0; i < 4096; i++) n += A[at + i] != B[at + i]; k &= ~3u; u32 x = (u32)ld32(A + at + k), y = (u32)ld32(B + at + k); memcpy(B + at, A + at, 4096); wrong("%s: memory at %08X: %08X, should be %08X (%u bytes of this page)", who, (u32)at + k, y, x, n); }
}
// ---- the translated program with transfers from A
static u8* world; static struct { u32 lsa, eal, size, tag; } ch; static std::vector<std::pair<u32, u32>> written;
static void piece(Spu& c, bool put, u32 lsa, u32 ea, u32 n) { lsa &= LS - 1; if (!n) return; if (lsa + n > LS || ea < 0x10000 || ea >= 0xD0000000) wrong("the translated program transfers %X bytes between %X and %08X", n, lsa, ea); touch(ea, n); if (put) { memcpy(world + ea, c.ls + lsa, n); written.push_back({ ea, n }); } else memcpy(c.ls + lsa, world + ea, n); }
namespace tmx {
u32 spu_read_channel(Spu&, u8*, u32 k) { if (k == 24) return ~0u; wrong("read of channel %u", k); }
u32 spu_channel_count(Spu&, u8*, u32) { return 1; }
void spu_write_channel(Spu& c, u8* ls, u32 k, u32 x) {
    switch (k) { case 16: ch.lsa = x; return; case 17: return; case 18: ch.eal = x; return; case 19: ch.size = x & 0x7FFF; return; case 20: ch.tag = x; return; case 22: case 23: return; case 21: break; default: wrong("write to channel %u", k); }
    bool put = !(x & 0x40); if ((x & 0xFF) == 0xC0 || (x & 0xFF) == 0xC8 || (x & 0xFF) == 0xCC) return; if (!(x & 4)) { piece(c, put, ch.lsa, ch.eal, ch.size); return; }
    for (u32 to = ch.lsa, l = ch.eal, left = ch.size; left >= 8; left -= 8, l += 8) { const u8* e = ls + (l & (LS - 8)); u32 n = (u32)ld32(e) & 0x7FFF, ea = (u32)ld32(e + 4); piece(c, put, (to & ~15u) | (ea & 15), ea, n); to = (to & ~15u) + (n + 15 & ~15u); }
}
bool spu_event_due(Spu&, bool) { return false; }
u32 spu_stop(Spu&, u8*, u32 s, u32) { wrong("the translated program stops with %X", s); }
void spu_bad(Spu&, u32 pc, const char* what) { wrong("%X: %s", pc, what); }
}
static int find_program(const char* name) { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuList[i]->name, name)) return (int)i; return -1; }
static double now() { LARGE_INTEGER f, a; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); return a.QuadPart * 1e6 / f.QuadPart; }
static u8 *ls, *ls_before; static Spu c, before;
static void fresh(const Job& j) {
    memset(&c, 0, sizeof c); memcpy(c.r, j.regs, 2048); memcpy(ls, j.ls, LS); c.ls = ls; c.fpscr = j.h->fpscr; c.at = j.h->pc;
    for (u32 i = 0; i < j.h->loaded; i++) { int k = find_program(j.h->l[i].name); c.loaded[i] = { kSpuList[k], j.h->l[i].bias, j.h->l[i].lo, j.h->l[i].hi, ++c.clock }; } c.loaded_count = j.h->loaded;
}
template <class Fn> static void each_piece(const Job& j, Fn f) { for (const u32* p = j.tape; p < j.end;) { u32 kind = *p & 0xFF; if (kind >= 1 && kind <= 4) { p += 2; continue; } if (kind != 5) wrong("a job with reservations cannot be tested here"); f(p[1] != 0, p[2], p[3], p[4], (const u8*)(p + 5)); p += 5 + (p[4] + 3) / 4; } }
static void inputs(const Job& j) { std::set<u32> put; each_piece(j, [&](bool out, u32, u32 ea, u32 n, const u8* d) { touch(ea, n); for (u32 k = 0; k < n; k += 16) if (out) put.insert(ea + k); else if (!put.count(ea + k)) { u32 m = std::min(16u, n - k); memcpy(A + ea + k, d + k, m); memcpy(B + ea + k, d + k, m); } }); }
static void expected(const Job& j) { each_piece(j, [&](bool out, u32, u32 ea, u32 n, const u8* d) { if (out) memcpy(A + ea, d, n); }); }
static s32 new_edges; static u32 seed = 1; static u32 rnd() { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
static u32 odd_number(int wild) { // a float with something about it
    switch (rnd() % (wild ? 12 : 9)) { case 0: return 0; case 1: return 0x3F800000 + (rnd() % 5 - 2); case 2: return (rnd() % 64 + 96) << 23 | (rnd() & 0x7FFFFF); case 3: return 0x80000000 | (rnd() % 64 + 90) << 23 | (rnd() & 0x7FFFFF); case 4: return rnd() & 0x7FFFFF; case 5: return (rnd() & 0x80000000) | 0x3E000000 + (rnd() & 0x1FFFFFF);
        case 6: return 0x3F7D70A2 + rnd() % 5; case 7: return 0xBF800000; case 8: return rnd() % 4 ? 0x3F800000 : rnd() % 2 ? 0x7F7FFFFF - rnd() % 16 : 0x7E000000 + (rnd() & 0x17FFFFF); case 9: return rnd() | 0x7F800000; case 10: return 0x7F000000 | rnd() >> 8; default: return rnd(); }    // 0.99 is a limit of program 32
}
struct Shape { u32 program; std::vector<std::pair<u32, u32>> floats; };         // cache block, offset of the float parameters that may be anything
static const Shape shapes[] = { { 20, { { 0, 0 }, { 0, 20 }, { 0, 40 }, { 0, 12 }, { 0, 28 }, { 0, 44 }, { 0, 60 }, { 0, 76 }, { 0, 92 }, { 0, 108 }, { 0, 124 } } }, { 22, { { 0, 12 }, { 0, 16 } } }, { 32, { { 0, 12 }, { 0, 16 } } }, { 33, { { 0, 8 }, { 0, 12 }, { 0, 24 } } }, { 34, { { 1, 12 }, { 1, 16 }, { 1, 20 }, { 1, 24 }, { 1, 28 }, { 1, 32 }, { 1, 36 }, { 1, 40 }, { 1, 44 }, { 1, 48 }, { 1, 52 }, { 1, 56 }, { 2, 0 }, { 2, 4 }, { 2, 8 } } },
    { 23, { { 1, 16 }, { 1, 20 }, { 1, 24 }, { 1, 32 }, { 1, 36 }, { 1, 40 }, { 1, 48 }, { 1, 52 }, { 1, 56 }, { 1, 64 }, { 1, 68 }, { 1, 72 }, { 1, 80 }, { 1, 84 }, { 1, 88 }, { 1, 92 }, { 1, 96 }, { 1, 100 }, { 1, 104 }, { 1, 108 }, { 1, 112 } } } };
static void change(const Job& j, u8* image) { // other parameters and pictures, the same in A and B. image: the job's local store
    int wild = rnd() % 3 == 0; const u8* ctx = image + ((u32)ld32(j.regs + 60) * 0 + (((const u32*)(j.regs + 48))[3] & 0x3FFF0)); for (auto& s : shapes) if (s.program == j.program) for (auto [b, o] : s.floats) if (rnd() % 4 == 0) { u8* p = image + ((u32)ld32(ctx + 4 + 4 * b) & 0x3FFF0) + o; u32 x = (u32)ld32(p); st32(p, rnd() % 2 ? odd_number(wild) : (x ^ (rnd() & 0x80000000) * (rnd() % 4 == 0)) + (rnd() & 0xFFFFFF)); }
    u32 part = rnd() % 4, how = rnd() % 4; each_piece(j, [&](bool out, u32, u32 ea, u32 n, const u8*) { if (out || part == 0) return; for (u32 k = 0; k + 4 <= n; k += 4) if (part == 3 || rnd() % 64 == 0) { u32 x = how == 0 ? rnd() : how == 1 ? odd_number(wild) : how == 2 ? odd_number(0) : (u32)ld32(A + ea + k) ^ rnd() >> (rnd() & 31); st32(A + ea + k, x); st32(B + ea + k, x); } });
    if (j.program == 23) for (u32 n = rnd() % 4; n--;) { u32 at = rnd() % 16; for (u32 m = 0; m < 128; m++) st32(image + ((u32)ld32(ctx + 12) & 0x3FFF0) + 64 * m + 4 * at, rnd() % 3 ? (rnd() & 0x80000000) | 0x3F000000 + (rnd() & 0xFFFFFF) : odd_number(wild)); }    // the same number of every matrix
    if (j.program == 34 && rnd() % 2) { const u8* d = image + (((const u32*)(j.regs + 64))[3] & 0x3FFF0); for (u32 k = 0; k < 4; k++) st32((u8*)d + 48 + (((u32)d[10] << 8 | d[11]) + (u32)ld32(d + 36) & ~7u) + 12 + 4 * k, (k < 2) << 31 | 0x3F000000 + (rnd() & 0xFFFFFF)); }    // how dark the corners get
    new_edges = -1; static const std::pair<u32, u32> edges[] = { { 11, 20 }, { 32, 4 }, { 33, 8 }, { 34, 4 }, { 35, 20 } }; for (auto [q, o] : edges) if (q == j.program && rnd() % 2) { // other edges of the picture: then other memory is read
        const u8* d = image + (((const u32*)(j.regs + 64))[3] & 0x3FFF0); st32((u8*)d + 48 + (((u32)d[10] << 8 | d[11]) + (u32)ld32(d + 36) & ~7u) + o, (u32)(new_edges = (s32)(rnd() & 15))); std::vector<std::pair<u32, u32>> near_; each_piece(j, [&](bool, u32, u32 ea, u32 n, const u8*) { near_.push_back({ ea, n }); }); for (auto [ea, n] : near_) touch(ea - 0x400, n + 0x800); for (u32 k : { 0x0u, 0x50000u }) touch(near_[0].first - 0x50000 + k, 0x50000); touch(near_.back().first, 0x50000); }
    if (j.program == 32) { u8* io = image + ((u32)ld32(ctx) & 0x3FFF0); u32 n = 52 * 0x520; if (part) for (u32 k = 0; k < n; k += 4) if (part == 3 || rnd() % 64 == 0) { u32 x = how == 0 ? rnd() : how == 1 ? odd_number(wild) : how == 2 ? odd_number(0) : (u32)ld32(io + k) ^ rnd() >> (rnd() & 31); st32(io + k, x); } }
}
static u32 asked; static SpuNative* ask(const SpuProgram& p) { asked++; return spu_native(p); }
static void through_the_runner(const Job& j) { // as in the game: spu_run finds the native version at the program's entry and goes on behind the job
    spu_natives = ask; asked = 0; rt::g = B; spu::enter_spu_float_mode(); u32 pc = spu_run(c, ls, j.h->pc, j.h->back); spu_natives = nullptr; if (pc != j.h->back) wrong("spu_run ends at %X", pc); if (asked != 1) wrong("spu_run asked %u times for a native version", asked);
}
static void native_run(const Job& j, const char* who, double& us) {
    SpuNative* f = spu_native(*kSpuList[j.program]); if (!f) wrong("there is no native version"); memcpy(&before, &c, sizeof c); memcpy(ls_before, ls, LS); rt::g = B;
    spu::enter_spu_float_mode(); double t = now(); bool done = f(c, ls); us = now() - t; if ((_mm_getcsr() & ~0x3Fu) != spu::kSpuMxcsr) wrong("%s: the float mode is another one afterwards", who);
    if (memcmp(ls_before, ls, LS)) wrong("%s: local store was written", who); if (memcmp(&before, &c, sizeof c)) wrong("%s: registers were written", who); if (!done) throw false;
}
// ---- the loop inside program 01: random triangles, the interpreter alone against the native loop and then the interpreter for what it leaves
static u32 run_to(std::initializer_list<u32> ends, u32 pc, u32 bias) { for (u32 n = 0; n < 200000; n++) { for (u32 e : ends) if (pc == bias + e) return e; pc = spu_step(c, ls, pc); } wrong("the loop does not end"); }
static bool loop_test(u32 cases) {
    constexpr u32 B = 0x7C00, ring = 0x20000, list = 0x1D000, out = 0x2A100; int k = find_program("01_job_D5AD00"); const SpuProgram& p = *kSpuList[k]; if (!spu_cull) { printf("the loop of program 01 is off\n"); return true; } u32 bad = 0; u64 rounds = 0, skipped = 0; std::vector<u8> a(LS), start(LS); u32 ends[4] = {};
    for (u32 n = 0; n < cases; n++) {
        memset(ls, 0, LS); memcpy(ls + B, A + p.guest, p.bytes); int wild = rnd() % 8 == 0, kind = rnd() % 4; auto coordinate = [&]() -> u32 { float f; switch (kind == 3 ? rnd() % 6 : kind) { case 0: f = (float)(rnd() % 4001) / 1000 - 2; break; case 1: f = (float)(rnd() % 9) / 4 - 1; break; case 2: f = 0.3f + (float)(rnd() % 64) / 8192; break; default: return odd_number(wild); } return std::bit_cast<u32>(f); };
        for (u32 v = 0; v < 2048; v++) { u8* q = ls + ring + 16 * v; st32(q, coordinate()); st32(q + 4, coordinate()); st32(q + 8, rnd()); st32(q + 12, rnd() % 5 ? 0x3F800000 + (rnd() & 0xFFFFFF) : rnd() % 3 ? odd_number(wild) : 0xBF800000); }
        u32 oldest = rnd() % 2 ? 0 : rnd() % 3000, room = rnd() % 6 ? 2048 : rnd() % 2100; for (u32 i = 0; i < 768 + 24; i++) { u32 x = oldest + rnd() % std::max(1u, room) - (rnd() % 97 == 0 ? rnd() % 5 : 0); if (rnd() % 5000 == 0) x += 2048; ls[list + 2 * i] = (u8)(x >> 8); ls[list + 2 * i + 1] = (u8)x; }
        auto number = [&](u32 at, u32 x) { st32(ls + B + at, x); }; for (u32 i = 0; i < 4; i++) { number(0xFB20 + 4 * i, rnd() % 9 ? 0x44200000 + (rnd() & 0x3FFFFF) : odd_number(wild)); number(0xFB30 + 4 * i, rnd() % 9 ? 0x44200000 + (rnd() & 0x3FFFFF) : odd_number(wild)); number(0x10040 + 4 * i, rnd() % 9 ? rnd() % 2 ? 0x3F800000 : 0xBF800000 : odd_number(wild)); number(0x10030 + 4 * i, rnd() % 4 ? 0 : ~0u); }
        memset(&c, 0, sizeof c); c.ls = ls; c.bias = B; auto all4 = [](u32 x) { return _mm_set1_epi32((int)x); }; for (auto& r : c.r) r = _mm_set_epi32((int)rnd(), (int)rnd(), (int)rnd(), (int)rnd()); c.r[1] = all4(0x3E000); c.r[5] = all4(0x02030203); c.r[10] = all4(0x800); c.r[80] = all4(0x10203); c.r[96] = all4(0x07FF07FF);
        c.r[6] = all4(oldest); c.r[9] = all4(rnd() % 3 ? oldest : rnd()); c.r[8] = all4(ring); c.r[7] = all4(list); c.r[103] = all4(rnd() % 3 ? 1 + rnd() % 300 : 1000); c.r[81] = all4(out + 2 * (rnd() % 8)); spu::enter_spu_float_mode(); run_to({ 0xB54C }, B + 0xB4B0, B);
        if (rnd() % 4 == 0) { u32 used = 0x2400 - 6 * (rnd() % 200); c.r[86] = all4(used); } memcpy(start.data(), ls, LS); Spu first = c; std::initializer_list<u32> stops = { 0xC940, 0xC3A0, 0xC0F8, 0xBDD8 };
        try { u32 e = run_to(stops, B + 0xB54C, B); Spu right = c; memcpy(a.data(), ls, LS); memcpy(ls, start.data(), LS); c = first; u32 left = spu::w0(c, 103);
            spu_cull(ls, B, c.r[81], c.r[86], c.r[100], c.r[101], c.r[103], c.r[83], c.r[97], c.r[98], c.r[99]); rounds += (left - spu::w0(c, 103)) / 8; u32 g = run_to(stops, B + 0xB54C, B); if (g != e) wrong("leaves at %X, should be %X", g, e); u32 w = 0; for (u32 x : stops) { ends[w] += e == x; w++; } skipped += (spu::w0(first, 103) - spu::w0(right, 103) + 7) / 8;
            if (memcmp(a.data(), ls, LS)) wrong("local store is different"); for (u32 r = 0; r < 128; r++) if (memcmp(&right.r[r], &c.r[r], 16)) wrong("register %u is different", r); }
        catch (Wrong& w) { if (bad++ < 5) printf("DIFFERENT loop of program 01, case %u: %s\n", n, w.text); }
    }
    printf("loop of program 01: %u cases, %u different, %llu of %llu rounds native; ends: vertices missing %u, output full %u, list done %u, part done %u\n", cases, bad, rounds, skipped, ends[0], ends[1], ends[2], ends[3]); return !bad;
}
int main(int argc, char** argv) {
    spu_natives = nullptr;                                            // spu_run runs the translated programs here
    std::vector<std::string> files; std::vector<u32> only; u32 some = ~0u, random = 0, times = 0, loops = 0, alone = ~0u; bool each = false;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto n = [&] { return i + 1 < argc ? (u32)atoi(argv[++i]) : 0; }; if (a == "--some") some = n(); else if (a == "--random") random = n(); else if (a == "--seed") seed = n() * 2654435761u | 1; else if (a == "--time") times = n(); else if (a == "--case" && i + 2 < argc) { alone = (u32)atoi(argv[i + 1]); seed = (u32)strtoul(argv[i + 2], nullptr, 16); i += 2; random = 1; } else if (a == "--loop") loops = n(); else if (a == "--each") each = true; else if (a == "--only") { std::string s = i + 1 < argc ? argv[++i] : ""; for (; !s.empty(); s = s.find(',') == s.npos ? "" : s.substr(s.find(',') + 1)) only.push_back((u32)atoi(s.c_str())); } else if (a[0] == '-') { printf("unknown: %s\n", a.c_str()); return 2; } else files.push_back(a); }
    A = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); B = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); ls = (u8*)VirtualAlloc(nullptr, LS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); ls_before = (u8*)malloc(LS); world = A; rt::g = B;
    for (u32 i = 0; i < kSpuProgramCount; i++) { const SpuProgram& p = *kSpuList[i]; if (p.kind != 1) continue; FILE* f = fopen((std::string("exe/v106/spu/") + p.name + ".bin").c_str(), "rb"); if (!f) continue; std::vector<u8> d(p.bytes); size_t n = fread(d.data(), 1, p.bytes, f); fclose(f); touch(p.guest, p.bytes); memcpy(A + p.guest, d.data(), n); memcpy(B + p.guest, d.data(), n); }
    bool loop_bad = loops && !loop_test(loops); std::vector<Job> jobs; std::map<u32, u32> count;
    for (auto& f : files) {
        HANDLE h = CreateFileA(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); LARGE_INTEGER size; if (h == INVALID_HANDLE_VALUE || !GetFileSizeEx(h, &size)) { printf("cannot read %s\n", f.c_str()); return 2; } const u8* d = (const u8*)MapViewOfFile(CreateFileMappingA(h, nullptr, PAGE_READONLY, 0, 0, nullptr), FILE_MAP_READ, 0, 0, 0); u32 k = 0; if (!d) return 2;
        for (u64 at = 0; at < (u64)size.QuadPart; k++) { const Head* x = (const Head*)(d + at); if (x->magic != 0x4A584D54 || x->version != 1) { printf("%s is damaged\n", f.c_str()); return 2; } const u8* b = (const u8*)(x + 1); at += x->bytes; int p = find_program(x->program); if (p < 0 || (only.empty() ? !spu_native(*kSpuList[p]) : std::find(only.begin(), only.end(), (u32)p) == only.end()) || count[(u32)p] >= some) continue; count[(u32)p]++; const u32* t = (const u32*)(b + 2 * (2048 + LS)); jobs.push_back({ x, b, b + 2048, b + 2048 + LS, b + 4096 + LS, t, t + x->tape / 4, (u32)p, k }); }
    }
    struct Sum { u32 n = 0, bad = 0, refused = 0, random = 0, random_bad = 0, random_refused = 0, strange = 0; double us = 0, old = 0, most = 0; u64 again = 0, random_again = 0; }; std::map<u32, Sum> sum; u32 shown = 0;
    for (auto& j : jobs) {
        if (alone != ~0u && j.number != alone) continue;
        Sum& s = sum[j.program]; s.n++; double us = 0; u64 a0 = fx::again;
        try { touched.clear(); inputs(j); expected(j); fresh(j); native_run(j, "recorded", us); same_memory(touched, "recorded"); inputs(j); expected(j); fresh(j); through_the_runner(j); same_memory(touched, "through spu_run");
            for (u32 k = 0; k < times; k++) { double t; inputs(j); expected(j); fresh(j); native_run(j, "again", t); us = std::min(us, t); same_memory(touched, "again"); } s.us += us; s.most = std::max(s.most, us); if (each) printf("job %4u %-14s %8.1f us\n", j.number, j.h->program, us); }
        catch (Wrong& w) { s.bad++; if (shown++ < 20) printf("DIFFERENT job %u, %s: %s\n", j.number, j.h->program, w.text); for (u32 p : touched) memcpy(B + ((u64)p << 12), A + ((u64)p << 12), 4096); }
        catch (bool) { s.refused++; if (shown++ < 20) printf("REFUSED job %u, %s\n", j.number, j.h->program); for (u32 p : touched) memcpy(B + ((u64)p << 12), A + ((u64)p << 12), 4096); }
        s.again += fx::again - a0; a0 = fx::again;
        for (u32 k = 0; k < random; k++) { // the parameters of the recording a little or very different
            u32 was = seed; s.random++; bool translated = false;
            try { touched.clear(); inputs(j); std::vector<u8> image(j.ls, j.ls + LS); change(j, image.data()); Job x = j; x.ls = image.data(); fresh(x); memset(&ch, 0, sizeof ch); spu::enter_spu_float_mode(); u32 pc = spu_run(c, ls, j.h->pc, j.h->back); if (pc != j.h->back) wrong("the translated program ends at %X", pc); translated = true;
                fresh(x); native_run(x, "random", us); same_memory(touched, "random"); }
            catch (Wrong& w) { if (translated) { s.random_bad++; if (shown++ < 20) printf("DIFFERENT job %u, %s, random (seed state %08X, edges %d): %s\n", j.number, j.h->program, was, new_edges, w.text); } else { s.strange++; if (shown++ < 20) printf("translated: job %u, %s: %s\n", j.number, j.h->program, w.text); } for (u32 p : touched) memcpy(B + ((u64)p << 12), A + ((u64)p << 12), 4096); }
            catch (bool) { s.random_refused++; for (u32 p : touched) memcpy(B + ((u64)p << 12), A + ((u64)p << 12), 4096); }
        }
        s.random_again += fx::again - a0;
    }
    bool stray = false; try { same_memory(pages, "at the end"); } catch (Wrong& w) { stray = true; printf("DIFFERENT %s\n", w.text); }
    printf("program           jobs different refused | random different refused no answer | us a job  longest | rows done exactly: recorded, random\n"); u32 bad = stray;
    for (auto& [p, s] : sum) { bad += s.bad + s.refused + s.random_bad; printf("%-16s %5u %9u %7u | %6u %9u %7u %9u | %8.1f %8.1f | %llu, %llu\n", kSpuList[p]->name, s.n, s.bad, s.refused, s.random, s.random_bad, s.random_refused, s.strange, s.us / std::max(1u, s.n - s.bad - s.refused), s.most, s.again, s.random_again); }
    if (sum.empty()) printf("no jobs\n"); return bad != 0 || loop_bad || (sum.empty() && !loops);
}
