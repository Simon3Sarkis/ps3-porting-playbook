// calls SNAPSHOTS PROGRAM CASES [SEED] [ONLY]     made-up calls: every function that the code of one SPU program calls, or whose address stands in its data, is called with made-up arguments and rubbish in all other
// registers, on a local store as a recording had it (replay.cpp, TMX_REPLAY_SNAP). Once instruction by instruction with the interpreter, once translated: the registers that a caller may count on, the whole local
// store and everything that goes out must be the same. What a recording never runs is tested this way. Channels answer something made up, the same both times.
#include "log.h"
#include <csetjmp>
#include <csignal>
#include <cstdarg>
#include <algorithm>
#include <set>
#include <string>
#ifndef _WIN32
#include <sys/time.h>
#else                                                                  // no timer that interrupts: a thread looks every two seconds, and a call that stands still ends the test with a word
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <thread>
#define aligned_alloc(a, n) _aligned_malloc(n, a)
#define SIGVTALRM SIGABRT
enum { ITIMER_VIRTUAL }; struct itimerval { struct { long tv_sec, tv_usec; } it_interval, it_value; }; static std::atomic<unsigned long long> calls_begun, calls_done;
static void setitimer(int, const itimerval* t, void*) {
    static const bool watch = [] { std::thread([] { for (;;) { unsigned long long b = calls_begun, d = calls_done; std::this_thread::sleep_for(std::chrono::seconds(4)); if (b == calls_begun && d == calls_done && b != d) { printf("a call STANDS STILL\n"); fflush(stdout); _Exit(3); } } }).detach(); return true; }(); (void)watch; if (t->it_value.tv_sec) calls_begun++; else calls_done = calls_begun.load();
}
#endif
#include <vector>
static jmp_buf out; static u64 sent, sends; static u32 asked, mask; static Dma dma; static u64 seed = 1;
static u64 next() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed * 0x2545F4914F6CDD1D; }
static u32 pick(u32 n) { return (u32)(next() >> 33) % n; }
static void note(u64 x) { sent = (sent ^ x) * 0x100000001B3 + (sent >> 29); sends++; }
namespace tmx {
void spu_bad(Spu&, u32, const char*) { longjmp(out, 2); }
u32 spu_read_channel(Spu&, u8*, u32 k) { note(k); u32 n = asked++; return k == 24 ? mask : k == 27 ? n % 3 : (n * 0x9E3779B9 >> 7) & (n & 1 ? 0xFF : 0x3FFFF); }
u32 spu_channel_count(Spu&, u8*, u32 k) { note(k); return 1; }
void spu_command(Spu& c, u8*, u32 op) { note(op); note(dma.lsa); note((u64)dma.size); pieces_of(c.ls, dma, op, [&](u32 a, u32 n, bool send) { note(a); note(n); if (send && a < LS && n <= LS - a) note(hash_of(c.ls + a, n)); }); }
void spu_write_channel(Spu& c, u8* ls, u32 k, u32 x) { if (k == 21) return spu_command(c, ls, x); note(k); note(x); if (k == 22) mask = x; dma.write(k, x); if (k == 14) c.srr0 = x & 0x3FFFC; }
u32 spu_stop(Spu&, u8*, u32, u32) { longjmp(out, 3); }
bool spu_event_due(Spu& c, bool window) { if (window) c.opened = false; return false; }
namespace rt { void log(const char*, ...) {} [[noreturn]] void stop(const char* t, ...) { printf("%s\n", t); exit(4); } } bool native_wanted(const char*) { return false; }
}
struct Snap { V r[128]; u8 ls[LS]; u32 n; Loaded l[16]; u8 fill[12]; };
static void late(int) { longjmp(out, 9); }
int main(int n, char** a) {
    FILE* f = fopen(a[1], "rb"); if (!f) return 2; static std::vector<Snap*> S; constexpr size_t kSize = 2048 + LS + 4 + sizeof(Loaded) * 16; u32 want = (u32)atoi(a[2]); const SpuProgram* p = kSpuList[want];
    for (;;) { Snap* s = (Snap*)aligned_alloc(64, (sizeof(Snap) + 63) & ~63ull); if (fread(s, kSize, 1, f) != 1) break; bool there = false; for (u32 i = 0; i < s->n; i++) there |= s->l[i].program == want && s->l[i].lo <= p->lo && s->l[i].hi >= p->hi; if (there) S.push_back(s); } fclose(f);
    if (S.empty()) return printf("no snapshot has program %u as a whole\n", want), 2;
    if (n > 4) seed = strtoull(a[4], nullptr, 0) * 0x9E3779B97F4A7C15 | 1; u32 only = n > 5 ? (u32)strtoul(a[5], nullptr, 16) : 0; spu::enter_spu_float_mode();
    // while a program is being loaded its code is there in part only: what most snapshots have is the program
    auto print = [&](const Snap* s) { u64 h = 0; for (u32 r = 0; r < p->run_count; r++) h = h * 31 + hash_of(s->ls + p->runs[r][0], p->runs[r][1] - p->runs[r][0]); return h; }; std::vector<u64> H; for (Snap* s : S) H.push_back(print(s)); u64 most = 0; size_t times = 0; for (u64 h : H) if (size_t x = (size_t)std::count(H.begin(), H.end(), h); x > times) times = x, most = h;
    std::vector<Snap*> whole; for (size_t i = 0; i < S.size(); i++) if (H[i] == most) whole.push_back(S[i]); printf("%zu of %zu snapshots have the whole program\n", whole.size(), S.size()); S = whole;
    const u8* code = S[0]->ls; auto word = [&](u32 at) { return (u32)ld32(code + at); }; auto fn = [&](u32 at) { return at >= p->lo && at < p->hi && !(at & 3) ? p->table[(at - p->lo) >> 2] : nullptr; };
    std::set<u32> F; for (u32 r = 0; r < p->run_count; r++) for (u32 at = p->runs[r][0]; at < p->runs[r][1]; at += 4) { u32 w = word(at); if (w >> 23 == 0x66) { u32 to = (at + ((s32)(w << 9) >> 16) * 4) & 0x3FFFF; if (to != at + 4 && fn(to)) F.insert(to); } }
    for (u32 k = 0; k < p->kept_count; k++) { u32 x = p->kept[k].pc; bool named = false; for (u32 at = p->lo & ~0xFFFu; at < 0x24000 && !named; at += 4) { u32 w = word(at); named = w == x || (w >> 25 == 0x21 && (w >> 7 & 0x3FFFF) == x); } if (named && fn(x)) F.insert(x); }
    std::vector<u32> fs(F.begin(), F.end()); if (only) fs = { only }; std::vector<u64> done(fs.size()), given(fs.size()), bad(fs.size()); static Spu c, d; static u8 *A = (u8*)aligned_alloc(4096, LS), *B = (u8*)aligned_alloc(4096, LS); u64 cases = strtoull(a[3], nullptr, 10), wrong = 0, odd = 0, loose = 0, rule = 0, ends = 0; constexpr u32 kBack = 0x40; signal(SIGVTALRM, late); u64 slow = 0;
    // What a random argument never meets is laid out for the function: { program, function, lay } writes into the local store and sets the arguments
    static u8* base = (u8*)aligned_alloc(4096, LS); struct Plant { u32 program, fn; void (*lay)(Spu&, u8*, u32 (*)(u32), u32 (*)()); }; static const Plant plants[] = {
        // program 37 mixes channels of sound from one layout into another: it chooses at 6FB8 by the first layout's kind (1 to 13) and at 7640 by the second's (0 to 11). Block: + 0 samples, + 2C the layout (its word at
        // + C is the kind), + 30 where it has to be fetched from (0: it is there), + 40 a pointer to the samples of every channel
        { 37, 0x6F00, [](Spu& c, u8* ls, u32 (*pick)(u32), u32 (*free)()) { u32 kinds[] = { pick(2) ? 13u : pick(15), pick(4) ? pick(13) : 11u }; for (int i = 0; i < 2; i++) {
            u32 block = free(), layout = free(); st32(ls + block, 64); st32(ls + block + 0x2C, layout); st32(ls + block + 0x30, 0); st32(ls + layout + 0xC, kinds[i]); c.r[4 + i] = _mm_set1_epi32((int)block); c.r[6] = _mm_set1_epi32(-(int)pick(2));
            for (u32 k = 0; k < 10; k++) { u32 at = free(); st32(ls + block + 0x40 + 4 * k, at); for (u32 x = 0; x < 0x100; x += 4) { float f = (float)((int)pick(60000) - 30000) / 32768; u32 w; memcpy(&w, &f, 4); st32(ls + at + x, w); } } } } } };
    static std::vector<u8> taken; auto free_place = +[]() -> u32 { for (;;) { u32 at = pick(LS / 16 - 16) * 16; bool ok = at >= 0x100 && at < 0x3A000; for (u32 k = at; k < at + 0x100 && ok; k += 16) ok = !taken[k / 16]; if (ok) return at; } };
    std::vector<u32> see; if (const char* e = getenv("TMX_CALLS_SEE")) for (const char* q = e; *q;) { char* z; u32 x = (u32)strtoul(q, &z, 16); if (z == q) break; see.push_back(x); q = z; } std::vector<u64> seen(see.size());      // how many of the compared calls pass these addresses
    auto setup = [&](Spu& x, const Snap& s, u8* ls) { for (u32 i = 0; i < s.n; i++) x.loaded[i] = { kSpuList[s.l[i].program], s.l[i].bias, s.l[i].lo, s.l[i].hi, 0 }; x.loaded_count = s.n; x.ls = ls; sent = sends = 0; asked = mask = 0; dma = {}; };
    for (u64 k = 0; k < cases; k++) {
        u32 w = (u32)(k % fs.size()); const Snap& s = *S[pick((u32)S.size())]; memset((void*)&c, 0, sizeof c); memcpy(base, s.ls, LS); memcpy(A, base, LS);
        auto data = [&] { u32 at; do at = pick(LS / 16) * 16; while (at >= p->lo && at < p->hi); return at; }; auto splat = [](u32 x) { return _mm_set1_epi32((int)x); };
        for (u32 r = 0; r < 128; r++) c.r[r] = _mm_set_epi64x((s64)next(), (s64)next());
        for (u32 r = 3; r < 12; r++) switch (pick(8)) {
            case 0: c.r[r] = splat(pick(9)); break; case 1: c.r[r] = splat(pick(600)); break; case 2: case 3: c.r[r] = s.r[3 + pick(125)]; break; case 4: c.r[r] = splat(data()); break; case 5: c.r[r] = spu::load(A, data()); break;
            case 6: { float v[4]; for (float& x : v) x = (float)((s32)pick(200000) - 100000) * (pick(2) ? 1e-5f : 1.f); c.r[r] = _mm_castps_si128(_mm_loadu_ps(v)); break; }
            default: { u32 x = 0; for (int t = 0; t < 40; t++) { x = spu::w0(spu::load(A, data())); if (x >= 0x100 && x < LS && !(x & 3)) break; } c.r[r] = splat(x < LS ? x : pick(2)); } }      // something that looks like a pointer
        u32 sp = spu::w0(s.r[1]) & 0x3FFF0; if (sp < 0x30000 || sp > 0x3FE00) sp = 0x3E000; c.r[1] = splat(sp - pick(64) * 16); c.r[0] = spu::word0(kBack);
        for (const Plant& x : plants) if (x.program == want && x.fn == fs[w] && pick(4)) { taken.assign(LS / 16, 0); for (u32 i = 0; i < s.n; i++) { const SpuProgram* q = kSpuList[s.l[i].program]; for (u32 r = 0; r < q->run_count; r++) for (u32 k = q->runs[r][0] + s.l[i].bias; k < q->runs[r][1] + s.l[i].bias && k < LS; k += 4) taken[k / 16] = 1; } x.lay(c, base, pick, free_place); memcpy(A, base, LS); }
        std::vector<bool> passed(see.size()); memcpy((void*)&d, (void*)&c, sizeof c); static Spu again; memcpy((void*)&again, (void*)&c, sizeof c); memcpy(B, A, LS); given[w]++;
        setup(c, s, A); u32 pc = fs[w]; if (setjmp(out)) { ends++; continue; } u32 steps = 0; bool broken = false; static const char* tr = getenv("TMX_CALLS_TRACE"); const bool show = tr && strtoull(tr, nullptr, 10) == k; while (pc != kBack && steps++ < 30000) { if (show) { u32 w0 = (u32)ld32(A + pc), t0 = w0 >> 21 & 127, t1 = w0 & 127; auto h = [](V v) { alignas(16) u32 q[4]; _mm_store_si128((V*)q, v); static char s[4][40]; static int i; i = (i + 1) & 3; snprintf(s[i], 40, "%08X.%08X.%08X.%08X", q[3], q[2], q[1], q[0]); return s[i]; }; printf("    %X %08X  a r%u=%s b r%u=%s t r%u=%s\n", pc, w0, w0 >> 7 & 127, h(c.r[w0 >> 7 & 127]), w0 >> 14 & 127, h(c.r[w0 >> 14 & 127]), t1, h(c.r[t1])); (void)t0; }
            // the rule that the translation counts on: a function gives r1 and r80 to r127 back. A made-up pointer into a frame that somebody still needs breaks it; no caller of the game hands one over
            struct Frame { u32 back; V sp, r[48]; }; static std::vector<Frame> frames; if (steps == 1) frames.clear(); u32 op = (u32)ld32(A + pc); if (op >> 23 == 0x66 || op >> 21 == 0x1A9) { Frame z; z.back = pc + 4; z.sp = c.r[1]; memcpy(z.r, c.r + 80, sizeof z.r); if (op >> 23 != 0x66 || (op >> 7 & 0xFFFF) != 1) frames.push_back(z); }
            for (size_t i = 0; i < see.size(); i++) if (pc == see[i]) passed[i] = true;
            pc = spu_step(c, A, pc) & 0x3FFFC; if (!frames.empty() && pc == frames.back().back && op >> 23 != 0x66) { broken |= memcmp(&frames.back().sp, &c.r[1], 16) || memcmp(frames.back().r, c.r + 80, sizeof frames.back().r); frames.pop_back(); } } if (pc != kBack) { slow++; continue; }
        bool hurt = false; for (u32 i = 0; i < s.n && !hurt; i++) hurt = memcmp(A + s.l[i].lo, base + s.l[i].lo, s.l[i].hi - s.l[i].lo) && [&] { const SpuProgram* q = kSpuList[s.l[i].program]; for (u32 r = 0; r < q->run_count; r++) { u32 lo = q->runs[r][0] + s.l[i].bias, hi = q->runs[r][1] + s.l[i].bias; if (memcmp(A + lo, base + lo, hi - lo)) return true; } return false; }();
        if (hurt || memcmp(A + kBack, base + kBack, 4)) { odd++; continue; }                                 // it wrote over code
        for (u32 r = 80; r < 128; r++) broken |= memcmp(&c.r[r], &again.r[r], 16) != 0; if (broken || memcmp(&c.r[1], &again.r[1], 16)) { rule++; continue; }
        u64 sent1 = sent, sends1 = sends; int why = setjmp(out); if (!why) { setup(d, s, B); itimerval t{ {}, { 2, 0 } }; setitimer(ITIMER_VIRTUAL, &t, nullptr); pc = spu_run(d, B, fs[w], kBack); } itimerval z{}; setitimer(ITIMER_VIRTUAL, &z, nullptr); done[w]++; for (size_t i = 0; i < see.size(); i++) seen[i] += passed[i]; std::string no;
        if (why) no = why == 9 ? "does not end" : "stops"; else {
            u64 m[2] = { ~0ull, ~0ull }; for (u32 i = 0; i < p->kept_count; i++) if (fn(p->kept[i].pc) == fn(fs[w])) m[0] = p->kept[i].r[0], m[1] = p->kept[i].r[1];
            m[0] &= ~1ull; for (u32 r = 1; r < 128; r++) if (m[r / 64] >> r % 64 & 1 && memcmp(&c.r[r], &d.r[r], 16)) no += " r" + std::to_string(r);
            if (memcmp(A, B, LS)) { u32 q = 0; while (A[q] == B[q]) q++; char t[90]; snprintf(t, sizeof t, " store at %X (r1 %X): %08X, must be %08X", q, spu::w0(c.r[1]), (u32)ld32(B + (q & ~3)), (u32)ld32(A + (q & ~3))); no += t; } if (sent1 != sent || sends1 != sends) no += " what goes out"; }
        if (!no.empty() && !why) {                                    // does it depend on registers that nobody handed over? Once more with the interpreter and other rubbish in r12 to r79 (bytes that then change are nobody's), and which of them it is
            // the same at every call inside: which function reads which register that its caller did not give it
            static u8* C = (u8*)aligned_alloc(4096, LS); static Spu e; std::string by; std::set<u32> inner{ fs[w] };
            for (int look = 0; look < 2; look++) for (u32 g : look ? std::vector<u32>(inner.begin(), inner.end()) : std::vector<u32>{ 0 }) for (u32 r = 12; r < (look ? 80 : 13); r++) {
                memcpy((void*)&e, (void*)&again, sizeof e); if (g == fs[w]) e.r[r] = _mm_xor_si128(e.r[r], _mm_set1_epi32(0x5A5A5A5A)); memcpy(C, base, LS); setup(e, s, C); u32 q = fs[w], z = 0; volatile u32 back = ~0u; static V was, set, top; if (setjmp(out)) continue;
                while (q != kBack && z++ < 30000) { u32 op = (u32)ld32(C + q); bool call = (op >> 23 == 0x66 && (op >> 7 & 0xFFFF) != 1) || op >> 21 == 0x1A9; q = spu_step(e, C, q) & 0x3FFFC; if (call) { if (!look) inner.insert(q); else if (q == g && back == ~0u) { was = e.r[r]; e.r[r] = _mm_xor_si128(was, _mm_set1_epi32(0x5A5A5A5A)); set = e.r[r]; back = spu::w0(e.r[0]) & 0x3FFFC; top = e.r[1]; } } if (q == back && !memcmp(&top, &e.r[1], 16)) { back = ~0u; if (!memcmp(&set, &e.r[r], 16)) e.r[r] = was; } }
                if (!look) continue; bool other = q != kBack || sent != sent1; for (u32 i = 0; i < LS && !other; i++) other = A[i] != B[i] && C[i] != A[i]; for (u32 i = 1; i < 128 && !other; i++) other = memcmp(&c.r[i], &d.r[i], 16) && memcmp(&c.r[i], &e.r[i], 16); if (other) { char u[24]; snprintf(u, sizeof u, " %X:r%u", g, r); by += u; } }
            if (!by.empty()) { no += " (reads what nobody handed over:" + by + ")"; loose++; }
        }
        if (!no.empty() && ++wrong && bad[w]++ < 2 && wrong < 40) printf("  %X, case %llu:%s after %u instructions\n", fs[w], (unsigned long long)k, no.c_str(), steps); fflush(stdout);
    }
    u32 any = 0, ten = 0; u64 all = 0; for (u64 x : done) any += x > 0, ten += x >= 10, all += x; printf("program %u, %zu snapshots: %zu functions, %u compared at least once, %u ten times; %llu of %llu calls compared (%llu too long, %llu wrote over code, %llu broke the calling rule: r1 or r80 to r127 not given back, by a pointer into a frame in use; %llu ended in a stop, a halt or no instruction), %llu DIFFERENT in %zu functions (%llu of them read registers that nobody handed over)\n", want, S.size(), fs.size(), any, ten, (unsigned long long)all, (unsigned long long)cases, (unsigned long long)slow, (unsigned long long)odd, (unsigned long long)rule, (unsigned long long)ends, (unsigned long long)wrong, (size_t)std::count_if(bad.begin(), bad.end(), [](u64 x) { return x > 0; }), (unsigned long long)loose);
    for (size_t i = 0; i < see.size(); i++) printf("  %X: passed by %llu of the compared calls\n", see[i], (unsigned long long)seen[i]);
    if (getenv("TMX_CALLS_NEVER")) { printf("never compared:"); for (size_t i = 0; i < fs.size(); i++) if (!done[i]) printf(" %X", fs[i]); printf("\n"); }
    return wrong != 0;
}
