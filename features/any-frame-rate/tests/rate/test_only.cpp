#include <mutex>
// Only in the builds of this folder: counts how often marked places run, and writes values from the game's memory once a picture.
//   TMX_MARKS=file      every 5 seconds: u64 time, u32 pictures, then one u32 per mark
//   TMX_WATCH=list,file  lines `name address[+offset...]`: the words there (the last is not followed); one row of u64 time and u32s per picture
//   TMX_FORCE=list      lines `from to address[+offset...] hexword`: writes the word in every picture between two moments (seconds)
#include "rt.h"
#include "rate.h"
#include <ppl.h>
#include <vector>
#include <memory>
#include <map>
#include <bit>
#include <cmath>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp")
namespace tmx { u32 code_marks[32768]; extern u32 files_waited; }
TM_FUNC(f_00066E68);
namespace tmx::rt { void overlay_start(bool) {}  extern void (*test_call)(Ppu&, u8*, u32);
namespace { struct Path { std::vector<u32> step; double from = 0, to = 0; u32 word = 0; bool set = false; }; std::vector<Path> watch, force; FILE *out, *marks; u32 ticks; double next_marks = 5; }
static Path path(const std::string& s) { Path p; for (size_t a = 0; a <= s.size();) { size_t b = std::min(s.find('+', a), s.size()); p.step.push_back((u32)strtoul(s.substr(a, b - a).c_str(), nullptr, 16)); a = b + 1; } return p; }
static u32 place(const Path& p, u8* m) { u32 a = p.step[0]; for (size_t i = 1; i < p.step.size(); i++) { if (a < 0x10000 || !readable(a, 4)) return 0; a = (u32)ld32(m + a) + p.step[i]; } return a >= 0x10000 && readable(a, 4) ? a : 0; }
// TMX_OBJECTS=from,to,file: every picture: u64 time, u32 how many, then for each u32 kind (index below), address, size and its bytes. The objects are the first argument of the game's update functions.
static const struct Kind { u32 at, size, most; } kinds[] = { { 0x1CFB88, 0xF180, 2 }, { 0x96710, 0x6000, 1 }, { 0x1F7EC8, 0xD00, 12 } };   // vehicle, camera, weapon in flight
static std::vector<u32> seen[3]; static std::vector<u32>& cars = seen[0]; static FILE* blocks; static double cars_from = 0, cars_to = 0;
// TMX_PLAN=second:rate:slow,...: from each second on another frame rate and another slow clock. rate: a number, u = unlimited, o = the original (30, the changes off), j = the time of each picture is drawn between 1/144 and 1/40 s, s = 120 and every 40th picture takes 150 ms, l = the original with every 10th picture of 150 ms
struct Phase { double at; char kind; u32 fps, slow; }; static std::vector<Phase> plan; static char phase_kind = 0; static u32 phase_pictures = 0;
// The helpers 63F8F0 and 63F940 (a share of the way, at least a least step) by their callers: mean size of the target and of the way in each phase. A target that shrinks with the time of a picture is an angle or a length per picture.
struct Sums { double n, target, way, least; }; static std::map<u32, Sums> sums; static std::mutex sums_lock; static std::string sums_file;
static void sums_say() { std::lock_guard l(sums_lock); if (!sums_file.empty()) if (FILE* f = fopen(sums_file.c_str(), "a")) { fprintf(f, "phase\n"); for (auto& [a, x] : sums) fprintf(f, "%X %.0f %.6g %.6g %.6g\n", a, x.n, x.target / x.n, x.way / x.n, x.least / x.n); fclose(f); } sums.clear(); }
static void phases() {
    while (!plan.empty() && seconds() >= plan[0].at) { Phase q = plan[0]; plan.erase(plan.begin()); sums_say(); slow_set(q.slow); rate_set(q.fps); phase_kind = q.kind; log("test: rate %c%u, clock %u times slower", q.kind, q.fps, q.slow); }
    static u32 seed = 1; static double next = 0; phase_pictures++; if (phase_kind != 'j' && !(phase_kind == 's' && phase_pictures % 40 == 0) && !(phase_kind == 'l' && phase_pictures % 10 == 0)) { next = seconds(); return; }
    seed = seed * 1664525 + 1013904223; double want = phase_kind == 's' || phase_kind == 'l' ? .15 : 1. / 144 + (seed >> 8) / 16777216. * (1. / 40 - 1. / 144); next = std::max(next, seconds() - .05) + want; double now = seconds(); if (next > now) sleep_micros((u64)((next - now) * 1e6));
}
// TMX_STEPS=from[+from...],pictures,file: which words of the memory change by exactly the same step (or factor) in every picture, although the pictures take different times: things that count pictures; and `approach`: the step itself shrinks by the same factor (a value on its way to a target): the same factor at 30 and at 60 pictures = a share per picture.
static std::vector<double> steps_from; static u32 steps_many = 0; static u32 steps_n = 0, steps_at = 0; static char steps_file[400];
// after each window: who writes the words that go an exactly round share per picture (a share made from the time is never round): their pages are write-protected for four pictures, every write near such a word is noted with its place in the code
struct Who { u32 word; float share; }; static std::vector<Who> who; static std::vector<u32> who_pages; static int who_left = 0; static u8* who_m = nullptr; static SRWLOCK who_lock = SRWLOCK_INIT; static std::map<std::pair<u64, u32>, u32> who_hits; static thread_local u8* who_step = nullptr;
static LONG CALLBACK who_fault(EXCEPTION_POINTERS* e) {
    DWORD old; auto& x = *e->ExceptionRecord;
    if (x.ExceptionCode == EXCEPTION_SINGLE_STEP && who_step) { AcquireSRWLockExclusive(&who_lock); if (who_left > 0) VirtualProtect(who_step, 4096, PAGE_READONLY, &old); who_step = nullptr; ReleaseSRWLockExclusive(&who_lock); return EXCEPTION_CONTINUE_EXECUTION; }
    if (x.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || !who_m || x.NumberParameters < 2 || x.ExceptionInformation[0] != 1) return EXCEPTION_CONTINUE_SEARCH;
    u8* p = (u8*)x.ExceptionInformation[1]; if (p < who_m || p >= who_m + 0x100000000ull) return EXCEPTION_CONTINUE_SEARCH;
    u32 a = (u32)(p - who_m); if (!std::binary_search(who_pages.begin(), who_pages.end(), a >> 12)) return EXCEPTION_CONTINUE_SEARCH;
    AcquireSRWLockExclusive(&who_lock); for (auto& w : who) if ((a & ~15u) == (w.word & ~15u) && (a == w.word || !(a & 15) || !((w.word - a) & ~7u))) who_hits[{ (u64)e->ContextRecord->Rip, w.word }]++;
    who_step = who_m + (a & ~4095u); VirtualProtect(who_step, 4096, PAGE_READWRITE, &old); ReleaseSRWLockExclusive(&who_lock); e->ContextRecord->EFlags |= 0x100; return EXCEPTION_CONTINUE_EXECUTION;
}
static void who_start(u8* m) {
    std::map<int, int> n; std::vector<Who> l; for (auto& w : who) if (n[(int)lrintf(w.share * 200)]++ < (phase_kind == 'j' ? 40 : 12)) l.push_back(w); who = l; who_pages.clear(); for (auto& w : who) who_pages.push_back(w.word >> 12);
    std::sort(who_pages.begin(), who_pages.end()); who_pages.erase(std::unique(who_pages.begin(), who_pages.end()), who_pages.end()); if (who.empty()) return;
    static void* h = AddVectoredExceptionHandler(1, who_fault); (void)h; who_m = m; who_left = 4; DWORD old; for (u32 g : who_pages) VirtualProtect(m + ((u64)g << 12), 4096, PAGE_READONLY, &old);
}
static void who_end(u8* m) {
    AcquireSRWLockExclusive(&who_lock); who_left = 0; DWORD old; for (u32 g : who_pages) VirtualProtect(m + ((u64)g << 12), 4096, PAGE_READWRITE, &old); auto hits = who_hits; who_hits.clear(); ReleaseSRWLockExclusive(&who_lock);
    static bool sym = SymInitialize(GetCurrentProcess(), nullptr, TRUE); (void)sym; FILE* o = fopen((std::string(steps_file) + ".who").c_str(), "a"); fprintf(o, "window\n");
    for (auto& [k, c] : hits) { alignas(8) char b[sizeof(SYMBOL_INFO) + 256] = {}; auto* s = (SYMBOL_INFO*)b; s->SizeOfStruct = sizeof(SYMBOL_INFO); s->MaxNameLen = 255; DWORD64 d = 0; IMAGEHLP_LINE64 li{ sizeof li }; DWORD ld = 0; bool line = SymGetLineFromAddr64(GetCurrentProcess(), k.first, &ld, &li);
        float q = 0; for (auto& w : who) if (w.word == k.second) q = w.share; fprintf(o, "%08X share %.5f %u writes by %s+%llX %s:%lu\n", k.second, q, c, SymFromAddr(GetCurrentProcess(), k.first, &d, s) ? s->Name : "?", (unsigned long long)d, line ? li.FileName : "", line ? li.LineNumber : 0); }
    fclose(o); who.clear();
}
static void steps(u8* m) {
    struct Area { u32 at, size; std::vector<u32> last; std::vector<float> d, q, w; std::vector<int> i; std::vector<u8> nd, nq, ni, nw; }; static std::vector<Area> all; static std::vector<double> dt;
    if (!steps_at) for (u32 a = 0xEE0000; a < 0x60000000; a += 0x10000) if (readable(a, 0x10000)) { if (all.empty() || all.back().at + all.back().size != a || all.back().size >= 0x400000) all.push_back({ a, 0 }); all.back().size += 0x10000; }
    dt.push_back(std::bit_cast<float>((u32)ld32(m + 0x17DFD88))); u8 k = (u8)steps_at;
    concurrency::parallel_for(0, (int)all.size(), [&](int n) { Area& r = all[n]; u32 w = r.size / 4; bool first = r.last.empty(); if (first) { r.last.resize(w); r.d.resize(w); r.q.resize(w); r.w.resize(w); r.nw.resize(w); r.i.resize(w); r.nd.resize(w); r.nq.resize(w); r.ni.resize(w); }
        for (u32 p = 0; p < w; p += 1024) { u32 b[1024]; for (u32 j = 0; j < 1024; j++) b[j] = (u32)ld32(m + r.at + (p + j) * 4); if (!first && !memcmp(b, &r.last[p], 4096)) continue;
            for (u32 j = 0; j < 1024; j++) { u32 x = b[j], y = r.last[p + j]; r.last[p + j] = x; if (first || x == y) continue; u32 o = p + j; int id = (int)(x - y); if (k == 1 || id == r.i[o]) r.ni[o]++; r.i[o] = id;
                float f = std::bit_cast<float>(x), g = std::bit_cast<float>(y); if (!std::isfinite(f) || !std::isfinite(g) || fabsf(f) > 1e7f || fabsf(f) < 1e-7f || fabsf(g) < 1e-7f) continue;
                float e = f - g, u = 3e-7f * std::max(fabsf(f), fabsf(g)), z = f / g; if (float h = r.d[o]; k > 1 && fabsf(h) > 100 * u) { float y1 = e / h; if (y1 > .2f && y1 < .998f && fabsf(y1 - r.w[o]) < .004f) r.nw[o]++; r.w[o] = y1; } if (k == 1 || fabsf(e - r.d[o]) <= u) r.nd[o] += fabsf(e) > 20 * u; r.d[o] = e; if (k == 1 || fabsf(z - r.q[o]) <= 1e-5f) r.nq[o] += fabsf(z - 1) > 1e-4f; r.q[o] = z; } } });
    if (++steps_at <= steps_n) return;
    FILE* o = fopen(steps_file, "a"); fprintf(o, "window %.1f\ndt", steps_from.front()); steps_from.erase(steps_from.begin()); for (double x : dt) fprintf(o, " %.5f", x); fprintf(o, "\n"); u32 need = steps_many - steps_many / 4;
    for (auto& r : all) for (u32 w = 0; w < r.size / 4; w++) { float v = std::bit_cast<float>(r.last[w]); u32 a = r.at + w * 4; if (r.nd[w] >= need) fprintf(o, "%08X step %u %.7g now %.7g\n", a, r.nd[w], r.d[w], v); else if (r.nq[w] >= need) fprintf(o, "%08X factor %u %.7g now %.7g\n", a, r.nq[w], r.q[w], v); else if (r.nw[w] >= need / 2) fprintf(o, "%08X approach %u %.5f now %.7g\n", a, r.nw[w], r.w[w], v); else if (r.ni[w] >= need && abs(r.i[w]) < 4096) fprintf(o, "%08X count %u %d now %08X\n", a, r.ni[w], r.i[w], r.last[w]); }
    { bool jitter = phase_kind == 'j'; auto round = [&](u32 a, float q) { if (jitter) { if (q > .02f && q < .9985f && who.size() < 1500) who.push_back({ a, q }); return; } float n = roundf(q * 200) / 200; if (q > .02f && q < .9975f && fabsf(q - n) < 1.3e-5f) who.push_back({ a, q }); };
        for (auto& r : all) for (u32 w = 0; w < r.size / 4; w++) if (r.nq[w] >= need && r.nd[w] < need) round(r.at + w * 4, r.q[w]); else if (r.nw[w] >= need / 2) round(r.at + w * 4, r.w[w]); }
    fclose(o); all.clear(); all.shrink_to_fit(); dt.clear(); steps_at = 0; if (steps_from.empty()) steps_n = 0; log("steps written"); who_start(m);
}
static void tick(u8* m) {
    if (who_left > 0 && !--who_left) who_end(m); if (steps_n && !who_left && seconds() >= steps_from.front()) steps(m);
    if (blocks) { double t = seconds(); if (t >= cars_from && t < cars_to) { u64 now = micros(); u32 n = 0; for (u32 k = 0; k < 3; k++) { std::sort(seen[k].begin(), seen[k].end()); if (seen[k].size() > kinds[k].most) seen[k].resize(kinds[k].most); n += (u32)seen[k].size(); } fwrite(&now, 8, 1, blocks); fwrite(&n, 4, 1, blocks); for (u32 k = 0; k < 3; k++) for (u32 a : seen[k]) { u32 h[3]{ k, a, kinds[k].size }; fwrite(h, 4, 3, blocks); fwrite(m + a, 1, kinds[k].size, blocks); } } } for (auto& l : seen) l.clear();
    ticks++; double t = seconds(); if (out) { u64 now = micros(); fwrite(&now, 8, 1, out); for (auto& p : watch) { u32 a = place(p, m), x = a ? (u32)ld32(m + a) : 0x7FC00000; fwrite(&x, 4, 1, out); } }
    for (auto& p : force) if (t >= p.from && t < p.to) if (u32 a = place(p, m)) st32(m + a, p.word);
    if (marks && t >= next_marks) { next_marks += 5; u64 now = micros(); fwrite(&now, 8, 1, marks); fwrite(&ticks, 4, 1, marks); fwrite(code_marks, 4, 32768, marks); fflush(marks); if (out) fflush(out); }
}
// TMX_PLACE=x,z,time[+time...]: at each time the first vehicle is put by the game's own function 66E68 on the start point nearest to x, z and the second on the point farthest from it: every part of the drive begins the same way
static std::vector<double> place_at; static float place_x = 0, place_z = 0;
static void put(Ppu& c, u8* m) {
    if (place_at.empty() || seconds() < place_at[0] || cars.size() < 2) return;
    u32 list = (u32)ld32(m + 0x17E73A0 + 4), n = (u32)ld32(m + 0x17E73A0 + 0xD0); auto f = [&](u32 a) { return std::bit_cast<float>((u32)ld32(m + a)); }; auto l = cars; std::sort(l.begin(), l.end());
    double lo = 1e30, hi = -1; u32 a = 0, b = 0, used = (u32)ld32(m + 0x17E73A0 + 0x24CB4); for (u32 k = 0; k < used && k < 64; k++) { u32 i = (u32)ld32(m + 0x17E73A0 + 0x1928 + k * 4); if (i >= n) continue; u32 p = list + i * 64; double d = hypot(f(p) - place_x, f(p + 8) - place_z); if (d < lo) lo = d, a = p; if (d > hi) hi = d, b = p; }
    place_at.erase(place_at.begin()); if (!a || !b) { log("test: no start points"); return; }
    auto keep = std::make_unique<Ppu>(c); c.r[3] = l[1]; c.r[4] = b; f_00066E68(c, m); c = *keep; c.r[3] = l[0]; c.r[4] = a; f_00066E68(c, m); c = *keep; log("test: vehicles put on %.1f %.1f %.1f and %.1f %.1f %.1f", f(a), f(a + 4), f(a + 8), f(b), f(b + 4), f(b + 8));
}
static const bool plain = getenv("TMX_PLAIN") != nullptr;           // the rate without the changes of the game: shows what they are for
static void call(Ppu& c, u8* m, u32 at) { 
    // the store of textures begins to read files into freed memory: how many pictures is the chip's queue behind at that moment? With the option on 3CB98C lets it come here only when it is not
    if (at == 0x63F8F0 || at == 0x63F940 || at == 0x63F9C0) { if (sums_file.empty()) return; std::lock_guard l(sums_lock); auto& x = sums[(u32)c.lr - 4]; double g = fabs(c.f[2]), w = fabs(c.f[2] - c.f[1]); if (std::isfinite(g) && std::isfinite(w)) x.n++, x.target += g, x.way += w, x.least += c.f[4]; return; }
    if (at == 0x1E8C30 || at == 0x634820) { static std::map<std::string, u32> seen_calls; std::string s; char b[20]; snprintf(b, 20, "%X:", at); s = b; u32 sp = (u32)c.r[1]; snprintf(b, 20, " %X", (u32)c.lr - 4); s += b; for (int i = 0; i < 7 && readable(sp, 32); i++) { sp = (u32)ld64(m + sp); if (!readable(sp, 32)) break; snprintf(b, 20, " %X", (u32)ld64(m + sp + 16) - 4); s += b; } u32 n = ++seen_calls[s]; if (n == 1 || n == 20) log("test: %s (%u times)", s.c_str(), n); return; }
    static u32 after = 0; static bool fresh = false; if (at == 0x3CB14C || at == 0x3CB1DC) { after = flips_asked + 1; fresh = true; return; } if (at == 0x3CB990) { if ((u32)c.r[7] == 5 && fresh) { fresh = false; int behind = (int)(after - flips_shown); if (behind > 0) log("test: textures are read %d pictures too early", behind); else log("test: textures are read in time, after waiting %u pictures", files_waited); } return; }
    if (at == 0x65EF5C && plain) { code_state().on[FPS] = 0; st32(m + (u32)c.r[31] + 0x254, 0); } if (at == 0x65EF5C) { put(c, m); tick(m); phases(); return; } for (u32 k = 0; k < 3; k++) if (at == kinds[k].at) if (u32 a = (u32)c.r[3]; readable(a, kinds[k].size) && std::find(seen[k].begin(), seen[k].end(), a) == seen[k].end()) seen[k].push_back(a); }
static const bool started = [] {
    if (const char* s = getenv("TMX_WATCH")) { std::string l, f = s; size_t k = f.find(','); std::ifstream i(f.substr(0, k)); while (std::getline(i, l)) { std::istringstream x(l); std::string n, a; if (x >> n >> a) watch.push_back(path(a)); } out = fopen(f.substr(k + 1).c_str(), "wb"); }
    if (const char* s = getenv("TMX_FORCE")) { std::string l; std::ifstream i(s); while (std::getline(i, l)) { std::istringstream x(l); double a, b; std::string p, w; if (x >> a >> b >> p >> w) { Path q = path(p); q.from = a; q.to = b; q.word = (u32)strtoul(w.c_str(), nullptr, 16); force.push_back(q); } } }
    if (const char* s = getenv("TMX_OBJECTS")) { std::string x = s; sums_file = x.substr(x.rfind(',') + 1) + ".sums"; char f[400] = ""; if (sscanf(s, "%lf,%lf,%399[^\n]", &cars_from, &cars_to, f) == 3) blocks = fopen(f, "wb"); }
    if (const char* s = getenv("TMX_STEPS")) { char l[200]; if (sscanf(s, "%199[^,],%u,%399[^\n]", l, &steps_n, steps_file) != 3) steps_n = 0; steps_many = steps_n; std::istringstream x(l); for (std::string v; std::getline(x, v, '+');) steps_from.push_back(atof(v.c_str())); }
    if (const char* s = getenv("TMX_PLACE")) { char l[200] = ""; if (sscanf(s, "%f,%f,%199s", &place_x, &place_z, l) == 3) { std::istringstream x(l); for (std::string v; std::getline(x, v, '+');) place_at.push_back(atof(v.c_str())); } }
    if (const char* s = getenv("TMX_PLAN")) { std::istringstream x(s); for (std::string v; std::getline(x, v, ',');) { double at; char k[20]; u32 n; if (sscanf(v.c_str(), "%lf:%19[^:]:%u", &at, k, &n) == 3) plan.push_back({ at, isdigit((u8)k[0]) ? ' ' : k[0], isdigit((u8)k[0]) ? (u32)atoi(k) : k[0] == 'o' || k[0] == 'l' ? 30u : k[0] == 's' ? 120u : 0u, n }); } }
    if (const char* s = getenv("TMX_MARKS")) marks = fopen(s, "wb"); test_call = call; code_state().on[TEST] = 1; return true; }();
}
