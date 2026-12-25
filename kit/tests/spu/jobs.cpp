// Runs recorded SPU jobs of the game again, outside the game, and compares every channel instruction, every transfer, the local store and the registers with
// the recording (made by a runtime with runtime/src/watch.cpp, see jobs.py). Everything a job reads from outside comes from the recording.
//   jobs FILE... [--interpret] [--time N] [--only 14,24] [--some N] [--first N] [--abi] [--each] [--threads N] [--list]
// --abi compares only the registers a function has to keep (1, 80 to 127) and leaves out the local store below the stack pointer, for translators that leave out what nobody reads
#include <tmx/spu.h>
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>
using namespace tmx;
constexpr u32 LS = 0x40000;
struct Head { u32 magic, version; char program[40]; u32 bytes, bias, pc, back, fpscr, interrupts; double at, ms; u32 flip, loaded, spu, tape; struct { char name[40]; u32 bias, lo, hi, pad; } l[16]; };
struct Job { const Head* h; const u8 *regs, *ls, *regs2, *ls2; const u32 *tape, *end; u32 program, number; };
struct Wrong { char text[400]; };
// One run. The tape is read by the channel functions; `checks` off: only the time counts, transfers are still copied
struct Run {
    Spu c; u8* ls; const Job* j; const u32* p; bool checks; u32 op; u32 lsa, eah, eal, size, tag; u8 sink[0x4000 + 64]; u64 transfers, bytes;
};
static thread_local Run* run; static volatile u32 progress;
[[noreturn]] static void wrong(const char* f, ...) { Wrong w; va_list a; va_start(a, f); int n = snprintf(w.text, 200, "operation %u at %05X (in the program: %X): ", run->op, run->c.at, run->c.at - run->j->h->bias); vsnprintf(w.text + n, sizeof w.text - n, f, a); va_end(a); throw w; }
static const u32* next(u32 words) { Run& r = *run; if (r.p + words > r.j->end) wrong("the recording is at its end"); const u32* q = r.p; r.p += words; return q; }
static const char* kinds[] = { "?", "read of channel", "count of channel", "write to channel", "stop", "transfer", "line read", "line write if unchanged", "line write", "list stop" };
static u32 channel_op(u32 kind, u32 k, u32 x) {
    const u32* q = next(2); run->op++; if (q[0] != (kind | k << 8) || (kind == 3 && q[1] != x)) wrong("%s %u (%X), recorded is %s %u (%X)", kinds[kind], k, kind == 3 ? x : 0, kinds[q[0] & 15 & (0 - ((q[0] & 15) < 10))], q[0] >> 8, q[1]); return q[1];
}
static const u8* recorded(u32 kind, u32 how, u32 lsa, u32 ea, u32 n) { // the next piece on the tape has to be this one
    const u32* q = next(5); if (q[0] != kind || (how != 2 && q[1] != how) || q[2] != lsa || q[3] != ea || q[4] != n) wrong("%s %s of %X bytes between %05X and %08X, recorded is %s %u: %X bytes between %05X and %08X", kinds[kind], how ? "out" : "in", n, lsa, ea, kinds[q[0] < 10 ? q[0] : 0], q[1], q[4], q[2], q[3]); return (const u8*)next((n + 3) / 4);
}
static void same_bytes(const char* what, const u8* a, const u8* b, u32 n, u32 at) { if (!memcmp(a, b, n)) return; u32 i = 0, d = 0; while (a[i] == b[i]) i++; for (u32 k = 0; k < n; k++) d += a[k] != b[k]; i &= ~3u; wrong("%s: %u of %X bytes differ, first at %05X: %08X, recorded %08X", what, d, n, at + i, (u32)ld32(a + i), (u32)ld32(b + i)); }
static bool touches(const SpuProgram& p, u32 bias, u32 at, u32 size) { for (u32 i = 0; i < p.run_count; i++) if (std::max(at, p.runs[i][0] + bias) < std::min(at + size, p.runs[i][1] + bias)) return true; return false; }
static void code_arrives(Run& r, u32 at, u32 ea, u32 size, const u8* from) { // as in spu_threads.cpp: which program do these bytes belong to
    Spu& c = r.c; const SpuProgram* p = nullptr; u32 bias = 0;
    for (u32 i = 0; i < kSpuProgramCount && !p; i++) { const SpuProgram& q = *kSpuList[i]; u32 begin = q.guest + q.file; if (ea >= begin + (q.hi - q.lo) || ea + size <= begin) continue; u32 shift = at - (ea - begin) - q.lo; if (!shift || (q.relocatable && !(shift & 15))) { p = &q; bias = shift; } }
    for (u32 k = 0; k < c.loaded_count; k++) {
        auto& l = c.loaded[k]; if ((l.program == p && l.bias == bias) || !touches(*l.program, l.bias, at, size)) continue; u32 lo = std::max(at, l.lo), hi = std::min(at + size, l.hi); bool equal = true;
        for (u32 i = 0; i < l.program->run_count && equal; i++) { u32 a = std::max(lo, l.program->runs[i][0] + l.bias), b = std::min(hi, l.program->runs[i][1] + l.bias); if (a < b && memcmp(r.ls + a, from + (a - at), b - a)) equal = false; } if (!equal) { u32 n = c.loaded_count; spu_overwritten(c, k, at, at + size); if (c.loaded_count < n) k--; }
    }
    if (p) for (u32 k = 0; k < c.loaded_count; k++) if (auto& l = c.loaded[k]; l.program == p && l.bias == bias && at <= l.hi && at + size >= l.lo) { l.lo = std::max(p->lo + bias, std::min(l.lo, at)); l.hi = std::min(p->hi + bias, std::max(l.hi, at + size)); return; }
    if (p && touches(*p, bias, at, size)) spu_load(c, p, p->relocatable ? bias : 0);
}
static void piece(Run& r, bool put, u32 lsa, u32 ea, u32 n) {
    if (!n) return; lsa &= LS - 1; const u8* d = recorded(5, put, lsa, ea, n); r.transfers++; r.bytes += n; if (lsa + n > LS) wrong("a transfer leaves the local store");
    if (put) { if (r.checks) same_bytes("written to memory", r.ls + lsa, d, n, lsa); else memcpy(r.sink, r.ls + lsa, std::min(n, 0x4000u)); } else { if (n >= 64 && ea < 0xF0000000) code_arrives(r, lsa, ea, n, d); memcpy(r.ls + lsa, d, n); }
}
static void command(Run& r, u32 op) {
    op &= 0xFF; u32 line = r.eal & ~127u, at = r.lsa & (LS - 128);
    switch (op) {
    case 0xD0: memcpy(r.ls + at, recorded(6, 0, at, line, 128), 128); return;
    case 0xB4: case 0xB0: case 0xB8: { const u8* d = recorded(op == 0xB4 ? 7 : 8, 2, at, line, 128); if (r.checks) same_bytes("line written", r.ls + at, d, 128, at); return; }
    case 0xC0: case 0xC8: case 0xCC: case 0x80: case 0x81: case 0x82: case 0x89: case 0x8D: case 0x8E: case 0x8F: return;
    case 0xA0: case 0xA1: case 0xA2: piece(r, true, r.lsa, r.eal, 4); return;
    }
    bool put = !(op & 0x40); if (!(op & 4)) { piece(r, put, r.lsa, r.eal, r.size); return; }
    for (u32 to = r.lsa, l = r.eal, left = r.size; left >= 8; left -= 8, l += 8) { const u8* e = r.ls + (l & (LS - 8)); u32 head = (u32)ld32(e), n = head & 0x7FFF, ea = (u32)ld32(e + 4); if (head >> 31) wrong("a list with a stop, which the recording cannot hold"); piece(r, put, (to & ~15u) | (ea & 15), ea, n); to = (to & ~15u) + (n + 15 & ~15u); }
}
namespace tmx {
u32 spu_read_channel(Spu&, u8*, u32 k) { return channel_op(1, k, 0); }
u32 spu_channel_count(Spu&, u8*, u32 k) { return channel_op(2, k, 0); }
void spu_write_channel(Spu&, u8*, u32 k, u32 x) { Run& r = *run; channel_op(3, k, x); switch (k) { case 16: r.lsa = x; break; case 17: r.eah = x; break; case 18: r.eal = x; break; case 19: r.size = x & 0x7FFF; break; case 20: r.tag = x; break; case 21: command(r, x); break; } }
bool spu_event_due(Spu&, bool) { return false; }
u32 spu_stop(Spu&, u8*, u32 s, u32 to) { channel_op(4, 0, s); if (s != 0x100) wrong("stop %X", s); return to; }
void spu_bad(Spu&, u32 pc, const char* what) { wrong("%X: %s", pc, what); }
}
static double tick_ns() { static double r = [] { LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); u64 t = __rdtsc(); Sleep(100); QueryPerformanceCounter(&b); return (b.QuadPart - a.QuadPart) * 1e9 / f.QuadPart / (double)(__rdtsc() - t); }(); return r; }
static int find_program(const char* name) { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuList[i]->name, name)) return (int)i; return -1; }
static u64 once(Run& r, const Job& j, bool checks, bool interpret, bool abi, u64& interpreted) { // ticks; throws Wrong
    const Head& h = *j.h; run = &r; r.j = &j; r.p = j.tape; r.checks = checks; r.op = 0; r.tag = r.lsa = r.eah = r.eal = r.size = 0; r.transfers = r.bytes = 0; Spu& c = r.c; memset(&c, 0, sizeof c); memcpy(c.r, j.regs, 2048); memcpy(r.ls, j.ls, LS); c.ls = r.ls; c.fpscr = h.fpscr; c.at = h.pc;
    for (u32 i = 0; i < h.loaded; i++) { int k = find_program(h.l[i].name); if (k < 0) wrong("no program %s", h.l[i].name); c.loaded[i] = { kSpuList[k], h.l[i].bias, h.l[i].lo, h.l[i].hi, ++c.clock }; } c.loaded_count = h.loaded; if (h.interrupts) wrong("recorded with interrupts on");
    u64 t = __rdtsc(); if (interpret) { u32 pc = h.pc; u64 n = 0; while (pc != h.back) { pc = spu_step(c, r.ls, pc & 0x3FFFC); if (++n > 2000000000ull) wrong("no end after two billion instructions"); } interpreted = n; } else { u32 pc = spu_run(c, r.ls, h.pc, h.back); if (pc != h.back) wrong("ends at %X, recorded %X", pc, h.back); interpreted = c.interpreted; } t = __rdtsc() - t;
    if (r.p != j.end) wrong("ends early: %u words of the recording are left", (u32)(j.end - r.p)); if (!checks) return t;
    alignas(16) u8 regs[2048]; memcpy(regs, c.r, 2048); for (u32 i = 0; i < 128; i++) if (!abi || i == 1 || i >= 80) if (memcmp(regs + i * 16, j.regs2 + i * 16, 16)) { u32 x[8]; memcpy(x, regs + i * 16, 16); memcpy(x + 4, j.regs2 + i * 16, 16); wrong("at the end register %u is %08X %08X %08X %08X, recorded %08X %08X %08X %08X", i, x[3], x[2], x[1], x[0], x[7], x[6], x[5], x[4]); }
    if (!abi) same_bytes("local store at the end", r.ls, j.ls2, LS, 0); else { u32 sp = spu::w0(c, 1) & 0x3FFF0, room = std::min(sp, 0x4000u); same_bytes("local store at the end", r.ls, j.ls2, sp - room, 0); same_bytes("local store at the end", r.ls + sp, j.ls2 + sp, LS - sp, sp); } return t;
}
struct Result { double ns = 0, middle = 0; bool ok = false; std::string text; u64 interpreted = 0, transfers = 0, bytes = 0; };
int main(int argc, char** argv) {
    std::vector<std::string> files; bool interpret = false, abi = false, each = false, list = false; u32 times = 0, some = ~0u, first = ~0u, threads = 1; std::vector<u32> only;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto n = [&] { return i + 1 < argc ? (u32)atoi(argv[++i]) : 0; }; if (a == "--interpret") interpret = true; else if (a == "--abi") abi = true; else if (a == "--each") each = true; else if (a == "--list") list = true; else if (a == "--time") times = n(); else if (a == "--some") some = n(); else if (a == "--first") first = n(); else if (a == "--threads") threads = n(); else if (a == "--only") { std::string s = i + 1 < argc ? argv[++i] : ""; for (; !s.empty(); s = s.find(',') == s.npos ? "" : s.substr(s.find(',') + 1)) only.push_back((u32)atoi(s.c_str())); } else if (a[0] == '-') { printf("unknown: %s\n", a.c_str()); return 2; } else files.push_back(a); }
    std::vector<Job> jobs; std::map<u32, u32> count;
    for (auto& f : files) {
        HANDLE h = CreateFileA(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); LARGE_INTEGER size; if (h == INVALID_HANDLE_VALUE || !GetFileSizeEx(h, &size)) { printf("cannot read %s\n", f.c_str()); return 2; }
        const u8* d = (const u8*)MapViewOfFile(CreateFileMappingA(h, nullptr, PAGE_READONLY, 0, 0, nullptr), FILE_MAP_READ, 0, 0, 0); if (!d) { printf("cannot map %s\n", f.c_str()); return 2; } u32 k = 0;
        for (u64 at = 0; at < (u64)size.QuadPart; k++) {
            const Head* x = (const Head*)(d + at); if (x->magic != 0x4A584D54 || x->version != 1 || at + x->bytes > (u64)size.QuadPart) { printf("%s is damaged at job %u\n", f.c_str(), k); return 2; } const u8* b = (const u8*)(x + 1); at += x->bytes; int p = find_program(x->program); if (p < 0) { printf("no program %s\n", x->program); return 2; }
            if ((!only.empty() && std::find(only.begin(), only.end(), (u32)p) == only.end()) || jobs.size() >= first || count[(u32)p] >= some) continue; count[(u32)p]++; const u32* t = (const u32*)(b + 2 * (2048 + LS)); jobs.push_back({ x, b, b + 2048, b + 2048 + LS, b + 4096 + LS, t, t + x->tape / 4, (u32)p, k });
        }
    }
    if (list) { for (auto& j : jobs) printf("job %4u %-16s flip %u SPU%u at %.4f s, %.3f ms in the game, base %X, tape %u bytes\n", j.number, j.h->program, j.h->flip, j.h->spu, j.h->at, j.h->ms, j.h->bias, j.h->tape); return 0; }
    tick_ns(); std::vector<Result> results(jobs.size()); std::atomic<size_t> at{ 0 }; static std::atomic<const Job*> now[64];
    CreateThread(nullptr, 0, [](void*) -> DWORD { u32 old = ~0u, still = 0; for (;;) { Sleep(1000); still = progress == old ? still + 1 : 0; old = progress; if (still == 60) { printf("HANGS:"); for (auto& x : now) if (const Job* j = x) printf(" job %u (%s)", j->number, j->h->program); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 5); } } }, nullptr, 0, nullptr);
    auto work = [&](u32 me) {
        spu::enter_spu_float_mode(); Run* r = (Run*)_aligned_malloc(sizeof(Run), 64); new (r) Run; r->ls = (u8*)VirtualAlloc(nullptr, LS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        for (size_t i; (i = at++) < jobs.size();) {
            Result& x = results[i]; now[me] = &jobs[i];
            try { u64 t = once(*r, jobs[i], true, interpret, abi, x.interpreted); x.ok = true; x.transfers = r->transfers; x.bytes = r->bytes; std::vector<double> v{ t * tick_ns() }; u64 n; for (u32 k = 0; k < times; k++) v.push_back(once(*r, jobs[i], false, interpret, abi, n) * tick_ns()); if (times) v.erase(v.begin()); std::sort(v.begin(), v.end()); x.ns = v[0]; x.middle = v[v.size() / 2]; }
            catch (Wrong& w) { x.text = w.text; } progress = progress + 1; now[me] = nullptr;
        }
    };
    std::vector<HANDLE> h; for (u32 t = 0; t < threads; t++) { auto* f = new std::function<void()>([&, t] { work(t); }); h.push_back(CreateThread(nullptr, 64 << 20, [](void* q) -> DWORD { (*(std::function<void()>*)q)(); return 0; }, f, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)); } for (HANDLE x : h) WaitForSingleObject(x, INFINITE);
    struct Sum { u32 n = 0, bad = 0; double ms = 0, middle = 0, game = 0, most = 0; u64 interpreted = 0, transfers = 0, bytes = 0; }; std::map<u32, Sum> sum; Sum all; u32 shown = 0;
    for (size_t i = 0; i < jobs.size(); i++) {
        const Job& j = jobs[i]; Result& x = results[i]; if (!x.ok && shown++ < 20) printf("DIFFERENT job %u, %s: %s\n", j.number, j.h->program, x.text.c_str()); if (each && x.ok) printf("job %4u %-14s %9.1f us (middle %9.1f), %9.1f us in the game\n", j.number, j.h->program, x.ns / 1e3, x.middle / 1e3, j.h->ms * 1e3);
        for (Sum* s : { &sum[j.program], &all }) { s->n++; s->bad += !x.ok; s->ms += x.ns / 1e6; s->middle += x.middle / 1e6; s->game += j.h->ms; s->most = std::max(s->most, x.ns / 1e6); s->interpreted += x.interpreted; s->transfers += x.transfers; s->bytes += x.bytes; }
    }
    printf("program           jobs different   best ms  middle ms  us a job  longest ms  ms in the game  transfers        KB  %s\n", interpret ? "instructions" : "interpreted"); auto line = [&](const char* n, const Sum& s) { printf("%-16s %5u %9u %9.3f %10.3f %9.1f %11.3f %15.3f %10llu %9llu  %llu\n", n, s.n, s.bad, s.ms, s.middle, s.ms * 1e3 / s.n, s.most, s.game, s.transfers, s.bytes >> 10, s.interpreted); };
    for (auto& [p, s] : sum) line(kSpuList[p]->name, s); line("all", all); return all.bad != 0 || !all.n;
}
