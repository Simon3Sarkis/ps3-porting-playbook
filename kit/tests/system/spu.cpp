// SPU threads under load. The SPU programs here are C++ functions entered through a one-word "translated program", so the real thread, channel,
// transfer and reservation code runs below them.
#include <tmx/spu.h>
#include "test.h"
#include "waits.h"
#include <algorithm>
#pragma warning(disable : 4312)
#undef A
static std::function<void(Spu&, u8*, u32)> spu_body; static u32 word(const Spu& c, u32 n) { return (u32)_mm_extract_epi32(c.r[n], 2); }
static u32 entry(Spu& c, u8* ls, u32) { u32 me = word(c, 3); spu_body(c, ls, me); if (c.srr0 == 1) return kSpuExit; spu_write_channel(c, ls, 28, me * 7 + 1); return spu_stop(c, ls, 0x102, 0); }
static SpuFn* const kTable[] = { entry }; static const u32 kRuns[][2] = { { 0x1000, 0x1004 } }; static SpuProgram program{ "native", 0, 0x1000, 0x1004, 0x1000, false, 0, 16, kTable, 0, 1, kRuns };
static SpuFn* const kNone[2048] = {}; static const u32 kLarge[][2] = { { 0x7000, 0x7F00 }, { 0x8100, 0x9000 } }; static SpuProgram large{ "large", 0, 0x7000, 0x9000, 0x7000, false, 0, 0x2000, kNone, 0, 2, kLarge }; static const u32 kLong[][2] = { { 0x5000, 0x5400 } }, kShort[][2] = { { 0, 0x100 } }; static SpuProgram overlay{ "overlay", 0, 0x5000, 0x5400, 0x5000, false, 0, 0x400, kNone, 0, 1, kLong }, second{ "second", 1, 0, 0x100, 0, true, 0, 0x100, kNone, 0, 1, kShort };
extern SpuProgram raw_first, raw_second;                               // raw_spu.cpp
// two jobs that run anywhere, begin at their word 0x80 and have the same first 64 bytes, and two that begin at 0, as every real one does, and have the same first 0x60. They note who ran. job_next: where an interpreted job goes on
static u32 job_ran, job_steps, job_next; static bool may_step; constexpr u32 kJobEnds = 0x3000; template <u32 N> static u32 job_body(Spu&, u8*, u32) { job_ran = N; return kJobEnds; }
template <u32 N> struct JobTable { SpuFn* at[128]{}; constexpr JobTable() { at[0x80 / 4] = job_body<N>; } }; static const JobTable<1> kJobOne; static const JobTable<2> kJobTwo; static const u32 kJob[][2] = { { 0, 0x200 } };
static SpuProgram job_one{ "job one", 1, 0, 0x200, 0x80, true, 0, 0x200, kJobOne.at, 0, 1, kJob }, job_two{ "job two", 1, 0, 0x200, 0x80, true, 0, 0x200, kJobTwo.at, 0, 1, kJob };
template <u32 N> struct FrontTable { SpuFn* at[128]{}; constexpr FrontTable() { at[0] = at[0x140 / 4] = job_body<N>; } }; static const FrontTable<3> kJobThree; static const FrontTable<4> kJobFour; static const u32 kFront[][2] = { { 0, 0x180 } };      // the last 0x80 bytes are data
static SpuProgram job_three{ "job three", 1, 0, 0x200, 0, true, 0, 0x200, kJobThree.at, 0, 1, kFront }, job_four{ "job four", 1, 0, 0x200, 0, true, 0, 0x200, kJobFour.at, 0, 1, kFront };
namespace tmx { extern const SpuProgram* const kSpuList[] = { &program, &overlay, &second, &raw_first, &raw_second, &large, &job_one, &job_two, &job_three, &job_four }; extern const u32 kSpuProgramCount = 10; u32 spu_step(Spu& c, u8*, u32 pc) { if (may_step) { job_steps++; const u32 to = job_next ? job_next : kJobEnds; job_next = 0; return to; } spu_bad(c, pc, "nothing to interpret"); } }
#ifdef TMX_SPU_MFC                                                   // what translated code does itself, and the way through the runtime, by turns
static u32 in(Spu& c, u32 k) { c.at = 0x1000; return ++c.clock & 1 ? spu_in(c, c.ls, k) : spu_read_channel(c, c.ls, k); } static void out(Spu& c, u32 k, u32 x) { c.at = 0x1000; if (++c.clock % 3) spu_out(c, c.ls, k, x); else spu_write_channel(c, c.ls, k, x); }
#else
static u32 in(Spu& c, u32 k) { c.at = 0x1000; return spu_read_channel(c, c.ls, k); } static void out(Spu& c, u32 k, u32 x) { c.at = 0x1000; spu_write_channel(c, c.ls, k, x); }
#endif
static u32 count(Spu& c, u32 k) { return spu_channel_count(c, c.ls, k); }
static void mfc(Spu& c, u32 op, u32 lsa, u32 ea, u32 size, u32 tag = 0) { out(c, 16, lsa); out(c, 17, 0); out(c, 18, ea); out(c, 19, size); out(c, 20, tag); out(c, 21, op); }
static u32 wait_tags(Spu& c, u32 mask, u32 how = 2) { out(c, 22, mask); out(c, 23, how); return in(c, 24); }
void spu_images() {                                                    // where the images of the programs above lie. The runtime looks at that once, when the first SPU of any kind is made: raw_spu.cpp calls this too
    if (!program.guest) { u32 a = user_memory.take(0x10000, 0x10000); program.guest = a; overlay.guest = a + 0x1000; second.guest = a + 0x5000; large.guest = a + 0x1400; job_one.guest = a + 0x6000; job_two.guest = a + 0x6400; job_three.guest = a + 0x6800; job_four.guest = a + 0x6C00; for (u32 i = 0; i < 0x200; i += 4) { st32(g + job_three.guest + i, 0x53000000 + i); st32(g + job_four.guest + i, (i < 0x60 ? 0x53000000 : 0x54000000) + i); st32(g + job_one.guest + i, 0x51000000 + i); st32(g + job_two.guest + i, (i < 0x40 ? 0x51000000 : 0x52000000) + i); } for (u32 i = 0; i < 0x2000; i += 4) st32(g + large.guest + i, 0x70000000 + i); for (u32 i = 0; i < 0x400; i += 4) { st32(g + overlay.guest + i, 0x40000000 + i); if (i < 0x100) st32(g + second.guest + i, 0x50000000 + i); } }
}
static u32 group(Ppu& c, u32 n, std::vector<u32>* id = nullptr) {
    spu_images(); u32 p = mem(32), a = mem(16), at = mem(16), seg = mem(24), image = mem(16), args = mem(32), name = str("test"); st32(g + a, 5); st32(g + a + 4, name); CHECK(!S(170, p, n, 100, a)); u32 o = rd(p);
    st32(g + seg, 1); st32(g + seg + 4, 0x1000); st32(g + seg + 8, 16); st32(g + seg + 16, program.guest); st32(g + image + 4, 0x1000); st32(g + image + 8, seg); st32(g + image + 12, 1);
    for (u32 i = 0; i < n; i++) { st64(g + args, i); CHECK(!S(172, p, o, i, image, at, args)); if (id) id->push_back(rd(p)); } return o;
}
void run_group(Ppu& c, u32 n, std::function<void(Spu&, u8*, u32)> f, std::function<void()> meanwhile = {}) { spu_body = f; u32 o = group(c, n), r = mem(16); CHECK(!S(173, o)); if (meanwhile) meanwhile(); CHECK(!S(178, o, r, r + 4)); CHECK(rd(r) == 2); CHECK(!S(171, o)); }

static void spu_keeps(Ppu& c) {                                       // what an SPU had in its memory, for the search after a stop
    char p[MAX_PATH], dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); CHECK(GetTempFileNameA(dir, "tmx", 0, p)); std::vector<u8> was(0x40000);
    run_group(c, 1, [&](Spu& c, u8* ls, u32) { for (u32 i = 0x8000; i < 0x40000; i += 4) st32(ls + i, i * 69069 + 1); for (u32 i = 100; i < 128; i++) c.r[i] = _mm_set1_epi32((int)(i * 77777)); memcpy(was.data(), ls, 0x40000); CHECK(spu_keep(ls, c.r, p)); CHECK(spu_keep(ls, c.r, p)); });
    std::vector<u8> is(0x50000); FILE* f = fopen(p, "rb"); CHECK(f); size_t n = fread(is.data(), 1, is.size(), f); fclose(f); DeleteFileA(p); CHECK(n == 0x40800); CHECK(!memcmp(is.data(), was.data(), 0x40000));
    for (u32 i = 100; i < 128; i++) for (u32 k = 0; k < 4; k++) { u32 x; memcpy(&x, &is[0x40000 + i * 16 + k * 4], 4); CHECK(x == i * 77777); }
    CHECK(!spu_keep(was.data(), was.data(), "?:/no such folder/x"));
}
static void spu_moves(Ppu& c) {
    u32 a = user_memory.take(0x200000, 0x100000); u32 x = 99; for (u32 i = 0; i < 0x100000; i += 4) { x = x * 69069 + 1; st32(g + a + i, x); }
    run_group(c, 6, [&](Spu& c, u8* ls, u32 me) {
        u32 y = me + 5, from = a + me * 0x20000, to = from + 0x100000; auto rnd = [&](u32 n) { y = y * 69069 + 1; return (y >> 9) % n; };
        for (int i = 0; i < 3000; i++) {
            u32 n, off, lsa; if (i & 1) { n = 1u << rnd(4); off = rnd(0x1F000 / n) * n; lsa = 0x10000 + rnd(256) * 16 + (off & 15); } else { n = (rnd(1024) + 1) * 16; off = rnd((0x20000 - n) / 16) * 16; lsa = 0x10000 + rnd(256) * 16; }
            memset(ls + lsa - 16, 0xA5, n + 32); mfc(c, 0x40, lsa, from + off, n, i & 31); CHECK(wait_tags(c, 1u << (i & 31)) == 1u << (i & 31)); CHECK(!memcmp(ls + lsa, g + from + off, n)); CHECK(ls[lsa - 1] == 0xA5 && ls[lsa + n] == 0xA5);
            mfc(c, 0x20, lsa, to + off, n, 3); CHECK(!memcmp(g + to + off, g + from + off, n)); }
        // a list of 40 pieces that stops twice; commands of the same tag wait behind it, others do not
        u32 list = 0x8000, buf = 0x20000, all = 0; for (u32 i = 0; i < 40; i++) { u32 n = i % 5 == 4 ? 4 : 16 * (1 + rnd(20)), o = i * 0x400 + (n == 4 ? 8 : 0); st32(ls + list + i * 8, n | (i == 10 || i == 25 ? 0x80000000u : 0)); st32(ls + list + i * 8 + 4, from + o); }
        memset(ls + buf, 0, 0x10000); out(c, 16, buf); out(c, 17, 0); out(c, 18, list); out(c, 19, 320); out(c, 20, 5); out(c, 21, 0x44); mfc(c, 0x42, 0x3000, from, 16, 5); mfc(c, 0x40, 0x3100, from, 16, 6);   // getl, then getf behind it
        memset(ls + 0x3000, 0, 16); CHECK(count(c, 25) == 1); CHECK(wait_tags(c, 1u << 6) == 1u << 6); CHECK(wait_tags(c, 0x60, 1) == 1u << 6); out(c, 22, 1u << 5); out(c, 23, 2); CHECK(!count(c, 24)); CHECK(in(c, 25) == 1u << 5); CHECK(!count(c, 25)); u32 at = buf; auto check = [&](u32 b, u32 e, bool there) { for (u32 i = b; i < e; i++) { u32 h = (u32)ld32(ls + list + i * 8) & 0x7FFF, ea = (u32)ld32(ls + list + i * 8 + 4); if (there) CHECK(!memcmp(ls + at + (ea & 15), g + ea, h)); at += (h + 15) & ~15u; all += h; } };
        check(0, 11, true); u32 zero = 0; for (u32 i = 0; i < 256; i++) zero |= ls[at + i]; CHECK(!zero); out(c, 26, 5); CHECK(in(c, 25) == 1u << 5); check(11, 26, true); CHECK(!ld64(ls + 0x3000)); out(c, 26, 5); CHECK(!count(c, 25)); check(26, 40, true); CHECK(!memcmp(ls + 0x3000, g + from, 16)); CHECK(count(c, 24) == 1); CHECK(in(c, 24) == 1u << 5);
    });
    // one thread writes into another's local store and signals it there
    run_group(c, 2, [&](Spu& c, u8* ls, u32 me) { if (me == 0) { for (u32 i = 1; i <= 300; i++) { st32(ls + 0x2000, i * 3); mfc(c, 0x20, 0x2000, 0xF0100000 + 0x5000, 4); st32(ls + 0x240C, i); mfc(c, 0x20, 0x240C, 0xF0100000 + 0x5400C, 4); CHECK(in(c, 4) == i + 1000); } } else for (u32 i = 1; i <= 300; i++) { CHECK(in(c, 3) == i); CHECK(ld32(ls + 0x5000) == i * 3); st32(ls + 0x240C, i + 1000); mfc(c, 0xA0, 0x240C, 0xF0000000 + 0x5C00C, 4); } });
}
// counters in one 128-byte line: SPUs and PPU threads add with reservations, and another thread writes its own word there with plain stores all the time
static void spu_lines(Ppu& c) {
    u32 line = mem(128), plain = line + 64; const u32 N = 30000; std::atomic<bool> stop_{ false }; std::atomic<u64> lost{ 0 };
    HANDLE w = CreateThread(nullptr, 0, [](void* v) -> DWORD { auto* a = (std::pair<std::atomic<bool>*, u32>*)v; u32 k = 0; while (!*a->first) { u32 now = rd(a->second); if (now != k) { CHECK(!"a plain store was undone"); k = now; } st32(g + a->second, ++k); for (int i = 0; i < 20; i++) _mm_pause(); } return 0; }, new std::pair<std::atomic<bool>*, u32>{ &stop_, plain }, 0, nullptr);
    run_group(c, 4, [&](Spu& c, u8* ls, u32 me) { for (u32 i = 0; i < N; i++) for (;;) { mfc(c, 0xD0, 0x4000, line, 128); CHECK(in(c, 27) == 4); CHECK(ld64(ls + 0x4000) == ld64(ls + 0x4008)); st64(ls + 0x4000, ld64(ls + 0x4000) + 1); st64(ls + 0x4008, ld64(ls + 0x4008) + 1); st32(ls + 0x4020 + me * 4, (u32)ld32(ls + 0x4020 + me * 4) + 1); st32(ls + 0x4044, (u32)ld32(ls + 0x4044) + 1); mfc(c, 0xB4, 0x4000, line, 128); if (!in(c, 27)) break; lost++; } },
        [&] { go(c, 4, [&](Ppu& c, int me) { for (u32 i = 0; i < N; i++) for (;;) { u64 x = reserve64(c, g, line + 96); stcx(c, g, line + 96, x + 1, 8); if (c.cr[2]) break; } for (u32 i = 0; i < N; i++) { u32 at = line + 32 + (me & 3) * 4; for (;;) { u32 x = (u32)reserve32(c, g, at); stcx(c, g, at, x + 1, 4); if (c.cr[2]) break; } } }); });
    stop_ = true; WaitForSingleObject(w, INFINITE); CHECK(ld64(g + line) == 4 * N && ld64(g + line + 8) == 4 * N); CHECK(ld64(g + line + 96) == 4 * N); for (u32 i = 0; i < 4; i++) CHECK(rd(line + 32 + i * 4) == 2 * N); CHECK(rd(plain) > 1000); CHECK(rd(plain + 4) == 4 * N); CHECK(lost > 0);
    // a conditional store without, or with another line's, or with a lost reservation
    run_group(c, 1, [&](Spu& c, u8* ls, u32) { u32 b = mem(256); mfc(c, 0xB4, 0x4000, b, 128); CHECK(in(c, 27) == 1); mfc(c, 0xD0, 0x4000, b, 128); in(c, 27); mfc(c, 0xB4, 0x4000, b + 128, 128); CHECK(in(c, 27) == 1); mfc(c, 0xB4, 0x4000, b, 128); CHECK(in(c, 27) == 1);
        mfc(c, 0xD0, 0x4000, b, 128); in(c, 27); st32(g + b + 124, 5); mfc(c, 0xB4, 0x4000, b, 128); CHECK(in(c, 27) == 1); CHECK(rd(b + 124) == 5); mfc(c, 0xD0, 0x4000, b, 128); in(c, 27); st32(ls + 0x4000, 9); mfc(c, 0xB4, 0x4000, b, 128); CHECK(in(c, 27) == 0); CHECK(rd(b) == 9);
        Ppu p{}; reserve32(p, g, b); mfc(c, 0xB0, 0x4000, b, 128); CHECK(in(c, 27) == 2); stcx(p, g, b, 1, 4); CHECK(!p.cr[2]); mfc(c, 0xB8, 0x4000, b, 128); CHECK(wait_tags(c, 1) == 1); });
}
// an SPU sleeps until somebody changes its line: with a conditional store (which wakes it), a plain one (seen within about 1 ms), or a plain one after which somebody looks at the lines of all who sleep (as import_call does behind Sony's libraries: as quick as the first)
enum { CONDITIONAL, ALONE, LOOKED }; template <int KIND> static void spu_wake(Ppu& c) {
    constexpr bool PLAIN = KIND == ALONE;
    u32 ask = mem(128), answer = mem(128); const u32 N = PLAIN ? 300 : 4000; u64 worst = 0, sum = 0, slept = 0;
    run_group(c, 1, [&](Spu& c, u8* ls, u32) { out(c, 1, 0x400); for (u32 want = 1; want <= N; want++) { for (;;) { mfc(c, 0xD0, 0x4000, ask, 128); in(c, 27); if (ld32(ls + 0x4000) == want) break; CHECK(in(c, 0) == 0x400); out(c, 2, 0x400); } if (count(c, 0)) out(c, 2, 0x400); st32(ls + 0x4080, want); mfc(c, 0x20, 0x4080, answer, 4); } },
        [&] { for (u32 i = 1; i <= N; i++) { if (i % 40 == 0) Sleep(1); u64 t = micros(); if (KIND) { st32(g + ask, i); if (KIND == LOOKED && line_sleepers) lines_looked_at(); } else { do reserve32(c, g, ask); while ((stcx(c, g, ask, i, 4), !c.cr[2])); if (line_sleepers) line_changed(ask, 4); } while (*(volatile u32*)(g + answer) != _byteswap_ulong(i)) _mm_pause(); t = micros() - t; sum += t; if (i % 40 == 0) slept += t; worst = std::max(worst, t); } });
    printf("  %s store to a waiting SPU and back: %.1f us on average, %.1f us when it sleeps, %llu us at worst\n", KIND == ALONE ? "plain" : KIND ? "looked at plain" : "conditional", (double)sum / N, (double)slept / (N / 40), worst); CHECK(PLAIN ? worst < 60000 : slept / (N / 40) < 250);
}
static void spu_events(Ppu& c) {
    u32 q = mem(16), a = mem(64), f = mem(16), fa = mem(32), r = mem(16); st32(g + a, 1); st32(g + a + 4, 1); CHECK(!S(128, q, a, 0, 127)); u32 id = rd(q); st32(g + fa, 1); st32(g + fa + 20, 0x20000); CHECK(!S(82, f, fa, 0)); u32 flag = rd(f); std::vector<u32> t; const u32 N = 2000;
    spu_body = [&](Spu& c, u8*, u32 me) { for (u32 i = 0; i < N; i++) { CHECK(in(c, 29) == i + me); out(c, 28, i * 5); out(c, 30, 71u << 24 | (me << 8)); }   // 64 + port: without an answer, which the next message could overtake
        for (u32 i = 0; i < 30; i++) { out(c, 28, (N + i) * 5); out(c, 30, 7u << 24 | (me << 8)); CHECK(in(c, 29) == 0); }   // with an answer
        out(c, 28, 1); out(c, 30, 9u << 24); CHECK(in(c, 29) == (u32)ENOTCONN_); out(c, 28, flag); out(c, 30, 128u << 24 | (10 + me)); CHECK(in(c, 29) == 0); CHECK(!count(c, 29)); CHECK(count(c, 28) == 1); Sleep(30); CHECK(in(c, 3) == 6); CHECK(!count(c, 3));
        out(c, 7, 798000); out(c, 1, 0x20); u64 t0 = micros(); CHECK(in(c, 0) == 0x20); t0 = micros() - t0; CHECK(t0 >= 9900 && t0 < 30000); out(c, 2, 0x20); CHECK(!count(c, 0)); out(c, 1, 0x210); in(c, 0); out(c, 2, 0x210); };   // 10 ms on the decrementer, then a mailbox or a signal
    u32 o = group(c, 3, &t); for (u32 x : t) { CHECK(!S(191, x, id, 1, 7)); CHECK(S(191, x, id, 1, 7) == EISCONN_); CHECK(!S(187, x, 1)); } CHECK(!S(173, o)); CHECK(S(173, o) == EINVAL_); CHECK(S(171, o) == EBUSY_);
    for (u32 k = 0; k < 3; k++) CHECK(!S(190, t[k], k)); u32 next[3]{}; for (u32 i = 0; i < 3 * (N + 30); i++) { CHECK(!S(130, id, 0, 2000000)); CHECK(c.r[4] == 0xFFFFFFFF53505501ull); u32 k = (u32)c.r[5] & 7; CHECK(c.r[5] == t[k]); CHECK(c.r[6] == (7ull << 32 | k << 8)); CHECK(c.r[7] == next[k] * 5); if (++next[k] < N) CHECK(!S(190, t[k], next[k] + k)); }
    CHECK(!S(85, flag, 0x1C00, 1, r, 2000000)); CHECK(ld64(g + r) == 0x1C00); for (u32 x : t) { CHECK(!S(184, x, 0, 2)); CHECK(!S(184, x, 0, 4)); } Sleep(60); for (u32 x : t) CHECK(!S(190, x, 1));
    CHECK(!S(178, o, r, r + 4)); for (u32 k = 0; k < 3; k++) { CHECK(!S(165, t[k], r)); CHECK(rd(r) == k * 7 + 1); } CHECK(!S(171, o)); CHECK(!S(83, flag)); CHECK(!S(129, id, 0));
}
static void spu_groups(Ppu& c) {
    u32 r = mem(16); std::atomic<u32> runs{ 0 }; spu_body = [&](Spu& c, u8* ls, u32) { CHECK(!ld32(ls + 0x9000)); st32(ls + 0x9000, 1); CHECK(spu::w0(c, 1) == 0x3FFF0); runs++; }; u32 o = group(c, 6); for (int i = 0; i < 150; i++) { CHECK(!S(173, o)); CHECK(!S(178, o, r, r + 4)); CHECK(rd(r) == 2); } CHECK(runs == 900); CHECK(S(178, o, r, r + 4) == ESTAT_); CHECK(!S(171, o)); CHECK(S(171, o) == ESRCH_);
    spu_body = [&](Spu& c, u8* ls, u32 me) { if (me == 2) { Sleep(3); out(c, 28, 77); CHECK(spu_stop(c, ls, 0x101, 0) == kSpuExit); c.srr0 = 1; } else if (me == 0) in(c, 29); else if (me == 1) in(c, 3); else if (me == 3) { u32 b = 0x4000; out(c, 1, 0x400); mfc(c, 0xD0, b, r & ~127u, 128); in(c, 27); for (;;) { in(c, 0); out(c, 2, 0x400); mfc(c, 0xD0, b, r & ~127u, 128); in(c, 27); } } };
    for (int i = 0; i < 40; i++) { o = group(c, 4); CHECK(!S(173, o)); u32 v = mem(16); CHECK(!S(178, o, v, v + 4)); CHECK(rd(v) == 1 && rd(v + 4) == 77); CHECK(!S(171, o)); }   // one ends the group, the others wait for things that never come
    spu_body = [&](Spu& c, u8*, u32) { in(c, 29); in(c, 29); }; for (int i = 0; i < 100; i++) { std::vector<u32> t; o = group(c, 3, &t); CHECK(!S(173, o)); if (i & 1) CHECK(!S(190, t[1], 1)); if (i & 2) Sleep(1); CHECK(!S(177, o, 55)); u32 v = mem(16); CHECK(!S(178, o, v, v + 4)); CHECK(rd(v) == 4 && rd(v + 4) == 55); CHECK(!S(171, o)); }
    spu_body = [&](Spu& c, u8*, u32 me) { if (me) for (;;) mfc(c, 0x40, 0x4000, r & ~127u, 16); in(c, 29); }; for (int i = 0; i < 20; i++) { o = group(c, 2); CHECK(!S(173, o)); Sleep(1); CHECK(!S(177, o, 56)); u32 v = mem(16); CHECK(!S(178, o, v, v + 4)); CHECK(rd(v) == 4 && rd(v + 4) == 56); CHECK(!S(171, o)); }   // one that only ever starts transfers ends too
}
static void spu_code(Ppu& c) {                                       // which programs the runner believes to be in local store
    run_group(c, 1, [&](Spu& c, u8* ls, u32) {
        auto is = [&](const SpuProgram& p, u32 lo, u32 hi) { for (u32 i = 0; i < c.loaded_count; i++) if (c.loaded[i].program == &p) return c.loaded[i].lo == lo && c.loaded[i].hi == hi; return lo == hi; };
        auto get = [&](u32 lsa, u32 ea, u32 n) { mfc(c, 0x40, lsa, ea, n); wait_tags(c, 1); };
        CHECK(is(overlay, 0, 0)); get(0x5000, overlay.guest, 0x400); CHECK(is(overlay, 0x5000, 0x5400)); get(0x5000, overlay.guest, 0x400); CHECK(is(overlay, 0x5000, 0x5400));
        SpuUntil inside{ 0x5310, c.until }, before{ 0x5010, &inside }; c.until = &before;
        get(0x5300, second.guest, 0x100); CHECK(is(overlay, 0x5000, 0x5300)); CHECK(is(second, 0x5300, 0x5400)); CHECK(inside.pc == kNowhere && before.pc == 0x5010);   // its end is gone, and the way back into it
        get(0x5300, overlay.guest + 0x300, 0x100); CHECK(is(overlay, 0x5000, 0x5400)); CHECK(is(second, 0, 0)); CHECK(inside.pc == kNowhere && before.pc == 0x5010);     // and comes back
        get(0x5080, overlay.guest + 0x80, 0x80); CHECK(is(overlay, 0x5000, 0x5400)); u32 other = mem(0x100); get(0x5000, other, 0x100); CHECK(is(overlay, 0x5100, 0x5400)); CHECK(before.pc == kNowhere);   // data over its beginning
        get(0x5000, overlay.guest, 0x100); CHECK(is(overlay, 0x5000, 0x5400)); memcpy(g + other, g + overlay.guest + 0x40, 0x80); get(0x5040, other, 0x80); CHECK(is(overlay, 0x5000, 0x5400)); c.until = inside.outer;   // the same words from elsewhere change nothing
    });
}
// A job that is copied within local store, with loads and stores and no transfer: what begins there is what runs, not what was there before
static void spu_jobs(Ppu& c) {
    run_group(c, 1, [&](Spu& c, u8* ls, u32) {
        const u32 A = 0x20000, B = 0x21000, C = 0x22000; auto get = [&](u32 lsa, u32 ea, u32 n) { mfc(c, 0x40, lsa, ea, n); wait_tags(c, 1); };
        auto put = [&](u32 to, const SpuProgram& p) { memcpy(ls + to, g + p.guest, 0x200); }; auto runs = [&](u32 at) { job_ran = job_steps = 0; may_step = true; CHECK(spu_run(c, ls, at + 0x80, kJobEnds) == kJobEnds); may_step = false; return job_steps ? 100 : job_ran; };
        auto known = [&](u32 at, const SpuProgram& p) { u32 n = 0; for (u32 i = 0; i < c.loaded_count; i++) if (c.loaded[i].program == &p && c.loaded[i].bias == at) n += c.loaded[i].hi - c.loaded[i].lo; return n; };
        get(A, job_one.guest, 0x200); get(B, job_two.guest, 0x200); CHECK(runs(A) == 1 && runs(B) == 2);
        memmove(ls + A, ls + B, 0x200); CHECK(runs(A) == 2); CHECK(known(A, job_two) == 0x200 && !known(A, job_one)); CHECK(runs(A) == 2); put(A, job_one); CHECK(runs(A) == 1); CHECK(runs(B) == 2);      // over another one, and back
        CHECK(!known(C, job_two)); put(C, job_two); CHECK(runs(C) == 2); CHECK(known(C, job_two) == 0x200);                                                        // to where nothing was known
        u32 other = mem(0x100); get(A + 0x100, other, 0x100); CHECK(known(A, job_one) == 0x100); CHECK(runs(A) == 1); CHECK(known(A, job_one) == 0x100); put(A, job_one); CHECK(runs(A) == 1); CHECK(known(A, job_one) == 0x200);  // half of it was gone, and stays so until it is there again
        ls[A + 0x20] ^= 1; CHECK(runs(A) == 100); CHECK(!known(A, job_one)); ls[A + 0x20] ^= 1; CHECK(runs(A) == 1); ls[A + 0x90] ^= 1; CHECK(runs(A) == 100); CHECK(!known(A, job_one));                                       // a job that nobody knows is interpreted
        ls[A + 0x90] ^= 1; ls[A + 0x1FC] ^= 1; CHECK(runs(A) == 100); ls[A + 0x1FC] ^= 1; CHECK(runs(A) == 1); put(C + 0x408, job_two); CHECK(runs(C + 0x408) == 100);                                                               // also with a difference at its end, or at an address that translated code cannot stand
        // jobs whose entry is their first byte and that differ from 0x60 on: one over the other
        const u32 D = 0x24000; auto begin = [&](u32 pc, u32 next = 0) { job_ran = job_steps = 0; job_next = next; may_step = true; CHECK(spu_run(c, ls, pc, kJobEnds) == kJobEnds); may_step = false; return job_steps * 100 + job_ran; };
        get(D, job_three.guest, 0x200); CHECK(begin(D) == 3); put(D, job_four); CHECK(begin(D) == 4); CHECK(known(D, job_four) == 0x200 && !known(D, job_three));
        // a job that nobody knows and that is longer than the one before it: what it covers further on is forgotten, what still stands there stays, also half of one, and one whose data has changed
        for (u32 i = 1; i < 4; i++) get(D + i * 0x200, job_four.guest, 0x200); get(D + 0x700, other, 0x100); ls[D + 0x5F0] ^= 1; CHECK(begin(D + 0x340) == 4); CHECK(known(D + 0x600, job_four) == 0x100);
        for (u32 i = 0; i < 0x400; i += 4) st32(ls + D + i, 0x5F000000 + i); CHECK(begin(D, D + 0x340) == 200); CHECK(!known(D, job_four) && !known(D + 0x200, job_four)); CHECK(known(D + 0x400, job_four) == 0x200 && known(D + 0x600, job_four) == 0x100); CHECK(begin(D, D + 0x540) == 104);
        // a job that begins inside an older program, where that one cannot be entered: in a job and in a program of another kind. What nobody knows there is interpreted
        const u32 E = 0x26000; get(E, job_one.guest, 0x200); put(E + 0x100, job_three); CHECK(begin(E + 0x100) == 3); CHECK(known(E + 0x100, job_three) == 0x200 && known(E, job_one) == 0x100);
        get(0x5000, overlay.guest, 0x400); CHECK(known(0, overlay) == 0x400); CHECK(begin(0x5100) == 100); put(0x5100, job_four); CHECK(begin(0x5100) == 4); CHECK(known(0x5100, job_four) == 0x200 && known(0, overlay) == 0x100);
        // a job in place of a known one, entered from code that is being interpreted: it is compared there too
        const u32 F = 0x28000; get(F, job_three.guest, 0x200); put(F, job_four); CHECK(begin(F + 0x800, F) == 104); CHECK(known(F, job_four) == 0x200 && !known(F, job_three));
    });
}
// Pieces of two programs and other words arrive in any order, at any place: what the runner takes for code must be that code, word by word. The hash of all it believed must be the same as with a build that looks at every
// transfer (-DTMX_LOOK_ALWAYS): the maps may only save looking, never change what comes out
static void spu_arrivals(Ppu& c) {
    run_group(c, 1, [&](Spu& c, u8* ls, u32) {
        u32 other = mem(0x800), x = 7, words = 0, best = 0; for (u32 i = 0; i < 0x800; i += 4) st32(g + other + i, 0x60000000 + i); auto rnd = [&](u32 n) { x = x * 69069 + 1; return (x >> 9) % n; }; u64 h = 0;
        for (u32 i = 0; i < 60000; i++) {
            u32 n = 16 * (1 + rnd(rnd(4) ? 8 : 64)), from, to; switch (rnd(12)) {
                case 0: case 1: case 2: n = std::min(n, 0x400u); from = rnd((0x400 - n) / 16 + 1) * 16; to = 0x5000 + from; from += overlay.guest; break;        // a piece of the long one where it belongs
                case 3: n = std::min(n, 0x400u); from = overlay.guest + rnd((0x400 - n) / 16 + 1) * 16; to = 0x4C00 + rnd(0x80) * 16; break;                         // somewhere else
                case 4: case 5: n = std::min(n, 0x100u); from = rnd((0x100 - n) / 16 + 1) * 16; to = 0x4C00 + rnd(0x100) * 16 + from; from += second.guest; break;    // the one that runs anywhere, also over a copy of itself
                case 6: n = 0x400; from = overlay.guest; to = 0x5000; break;
                case 7: case 8: n = 16 * (1 + rnd(0x100)); from = rnd((0x2000 - n) / 16 + 1) * 16; to = 0x7000 + from; from += large.guest; break;                      // one of several KB, which comes and goes in pieces: its borders move
                case 9: case 10: n = std::min(n, 0x800u); from = other + rnd((0x800 - n) / 16 + 1) * 16; to = 0x6C00 + rnd((0x2800 - n) / 16) * 16; break;
                default: from = other + rnd((0x800 - n) / 16 + 1) * 16; to = 0x4C00 + rnd(0x80) * 16; }
            mfc(c, 0x40, to, from, n); wait_tags(c, 1); u32 all = 0; u64 one = 0;       // the order in which programs are kept says nothing
            for (u32 k = 0; k < c.loaded_count; k++) { auto& l = c.loaded[k]; const SpuProgram& p = *l.program; if (&p == &program) continue; u64 y = ((&p == &second) + 2 * (&p == &large) ^ (u64)l.lo << 8 ^ (u64)l.hi << 28 ^ (u64)l.bias << 46) * 0x9E3779B97F4A7C15; one += (y ^ y >> 31) * 0xBF58476D1CE4E5B9;
                for (u32 a = l.lo; a < l.hi; a += 4) { if (&p == &large && a >= 0x7F00 && a < 0x8100) continue; CHECK(ld32(ls + a) == ld32(g + p.guest + (a - l.bias - p.lo))); all++; } } words += all; best = std::max(best, all); h = (h ^ one) * 0x9E3779B97F4A7C15 ^ h >> 31; }
        CHECK(best >= 0x100 && words > 60000 * 20); printf("  code known after 60,000 transfers: %.0f words on average, hash %016llX\n", words / 60000., (unsigned long long)h); CHECK(h == 0xD9C29967969B024Eull);
    });
}
static void mailboxes(Ppu& c) {                                       // a message that comes just while the SPU falls asleep is not lost: nothing else would wake it
    std::atomic<u32> got{ 0 }; const u32 N = 1200; spu_body = [&](Spu& c, u8*, u32) { for (u32 i = 1; i <= N; i++) { CHECK(in(c, 29) == i); got = i; } }; std::vector<u32> t; u32 o = group(c, 1, &t), v = mem(16); CHECK(!S(173, o));
    for (u32 i = 1; i <= N; i++) { u64 from = __rdtsc(), wait = (u64)((180 + i % 400 * 0.25) * ticks_per_micro); while (__rdtsc() - from < wait) _mm_pause(); CHECK(!S(190, t[0], i)); from = micros(); while (got != i) { CHECK(micros() - from < 1000000); _mm_pause(); } }
    CHECK(!S(178, o, v, v + 4)); CHECK(!S(171, o)); CHECK(!line_sleepers);
}
static void places(Ppu&) {                                            // which logical processors threads get on processors of several kinds: { caches, cores under each, threads of a core, how fast }
    struct Kind { u32 caches, cores, threads, speed; }; auto cpu = [](std::vector<Kind> kinds) { std::vector<Cpu> v; u32 cache = 0, core = 0; for (auto& k : kinds) for (u32 a = 0; a < k.caches; a++, cache++) for (u32 b = 0; b < k.cores; b++, core++) for (u32 t = 0; t < k.threads; t++) v.push_back({ 0x100 + (u32)v.size(), core, cache, k.speed, !t, true }); return v; };
    auto check = [&](const std::vector<Cpu>& all, size_t spus, size_t others, u32 cache = ~0u) { auto p = places_for(all); CHECK(p.spu.size() == spus && p.other.size() == others); u32 fast = 0; for (auto& c : all) fast = std::max(fast, c.kind);
        for (auto* v : { &p.spu, &p.other }) for (auto set : *v) { auto& c = all[set - 0x100]; CHECK(c.first == (v == &p.spu) && c.kind == fast); if (cache == ~0u) cache = c.cache; CHECK(c.cache == cache); } };
    check(cpu({ { 2, 8, 2, 0 } }), 8, 8, 0); check(cpu({ { 1, 8, 1, 0 } }), 8, 0); check(cpu({ { 2, 6, 2, 0 } }), 6, 6); check(cpu({ { 1, 4, 2, 0 } }), 0, 0); check(cpu({ { 4, 4, 2, 0 } }), 0, 0); check({}, 0, 0);
    { auto v = cpu({ { 2, 8, 2, 0 } }); for (u32 i = 0; i < 16; i++) v[i].awake = false; check(v, 8, 8, 1); }                                          // the first half sleeps
    { auto v = cpu({ { 1, 8, 2, 1 }, { 1, 16, 1, 0 } }); for (auto& c : v) c.cache = 0; check(v, 8, 8); }                                               // fast and slow cores under one cache
    { auto v = cpu({ { 1, 4, 2, 1 }, { 1, 8, 1, 0 } }); for (auto& c : v) c.cache = 0; check(v, 0, 0); }                                                // too few fast ones
}
static void short_waits(Ppu& c) {                                    // usleep never ends early, and short times end soon after; eight SPUs in a group
    std::vector<u64> late; for (u32 us : { 1u, 40u, 150u, 390u, 700u, 1000u }) for (int i = 0; i < 40; i++) { LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); CHECK(!S(141, us)); QueryPerformanceCounter(&b); double t = 1e6 * (b.QuadPart - a.QuadPart) / f.QuadPart; CHECK(t >= us * 0.995 - 0.2); if (us < 400) late.push_back((u64)(t - us + 1)); }
    std::sort(late.begin(), late.end()); printf("  short sleeps end %llu us late in the middle, %llu at worst\n", late[late.size() / 2], late.back()); CHECK(late[late.size() / 2] < 30);
    std::atomic<u32> who{ 0 }; run_group(c, 8, [&](Spu&, u8*, u32 me) { who |= 1u << me; }); CHECK(who == 0xFF);
    // the wait for an SPU's answer wakes at once for a conditional store and a transfer, soon for a plain one
    u32 line = mem(128), back = mem(128); double mean[4]; for (int how = 0; how < 4; how++) { std::vector<u64> all; st32(g + line, 0); st32(g + back, 0);
        run_group(c, 2, [&](Spu& c, u8* ls, u32 me) { const u32 N = how == 3 ? 300 : 400; if (me) { out(c, 1, 0x400); for (u32 want = 1; want <= N; want++) { for (;;) { mfc(c, 0xD0, 0x4000, line, 128); in(c, 27); if (ld32(ls + 0x4000) >= want) break; in(c, 0); out(c, 2, 0x400); } st32(ls + 0x4080, want); mfc(c, 0x20, 0x4080, back, 4); } return; }
            for (u32 i = 1; i <= N; i++) { u64 t = micros(); while (micros() - t < (how == 3 ? 400 + i * 37 % 900 : 60 + i * 7 % 40)) _mm_pause(); t = __rdtsc(); if (how == 0 || how == 3) do { mfc(c, 0xD0, 0x4000, line, 128); in(c, 27); st32(ls + 0x4000, i); mfc(c, 0xB4, 0x4000, line, 128); } while (in(c, 27)); else if (how == 1) { st32(ls + 0x4000, i); mfc(c, 0x20, 0x4000, line, 4); } else st32(g + line, i); while (*(volatile u32*)(g + back) != _byteswap_ulong(i)) _mm_pause(); all.push_back(__rdtsc() - t); } });
        std::sort(all.begin(), all.end()); mean[how] = all[all.size() / (how == 3 ? 10 : 2)] / ticks_per_micro; CHECK(!line_sleepers); }
    printf("  a waiting SPU answers a conditional store in %.1f us, a transfer in %.1f, a plain store in %.1f, a conditional one after a long time in %.1f (quickest tenth)\n", mean[0], mean[1], mean[2], mean[3]); if (processors() < 16) { printf("  not checked: with %u processors these times depend on what else runs\n", processors()); return; }
    CHECK(mean[3] < 40);   // then it really sleeps, and without a wake-up would look every millisecond. The quickest tenth: when Windows runs the woken thread is not ours to say
    if (!can_rest()) CHECK(mean[0] < 40 && mean[1] < 40 && mean[2] < 100); else CHECK(mean[0] * 2 < mean[2] && mean[1] * 2 < mean[2] && mean[2] < 100);   // a plain store is only seen at the next look, 20 us apart; the others must not have to wait for that
}
static void reopen(Spu& c) { spu::interrupts(c, 0x20); spu::interrupts(c, 0x10); }   // what a loop does that waits for an interrupt
static void spu_interrupts(Ppu& c) {
    std::vector<u32> t; std::atomic<int> ready{ 0 }; u32 r = mem(16), list = 0x8000;
    spu_body = [&](Spu& c, u8* ls, u32) {
        auto next = [&](bool window) { return spu_interrupt(c, 0x1234, window); };
        st32(ls + list, 0x80000000u); st32(ls + list + 4, 0); st32(ls + list + 8, 0); st32(ls + list + 12, 0);
        CHECK(next(true) == 0x1234); mfc(c, 0x44, 0x9000, list, 16, 5); CHECK(next(true) == 0x1234); out(c, 1, 2); CHECK(next(true) == 0x1234);            // nobody lets them in
        c.int_enabled = true; CHECK(!next(false)); CHECK(c.srr0 == 0x1234 && !c.int_enabled); CHECK(next(true) == 0x1234);                                  // comes at once, and shuts the door
        CHECK(in(c, 0) == 2); out(c, 2, 2); CHECK(in(c, 25) == 1u << 5); out(c, 26, 5); c.int_enabled = true; CHECK(next(true) == 0x1234); CHECK(c.int_enabled);
        out(c, 1, 0); mfc(c, 0x44, 0x9000, list, 16, 6); CHECK(next(true) == 0x1234); in(c, 25); out(c, 26, 6);                                             // an event that is not asked for
        for (int i = 0; i < 200; i++) { out(c, 1, 0x10); c.int_enabled = true; ready = i + 1; u64 t0 = micros(); u32 to; do { reopen(c); to = spu_interrupt(c, 0x40 + i * 4, true); } while (to && micros() - t0 < 3000000); CHECK(!to && c.srr0 == 0x40u + i * 4); CHECK(in(c, 0) == 0x10); CHECK(in(c, 29) == (u32)i); out(c, 2, 0x10); }
        c.srr0 = 0; ready = -1; out(c, 1, 0x200); c.int_enabled = true; for (;;) { reopen(c); spu_interrupt(c, 0x40, true); }                                // must be able to end while it waits
    };
    u32 o = group(c, 1, &t); CHECK(!S(173, o)); for (int i = 0; i < 200; i++) { while (ready != i + 1 && ready >= 0) SwitchToThread(); if (i % 20 == 0) Sleep(5); CHECK(!S(190, t[0], i)); }
    while (ready >= 0) Sleep(1); Sleep(3); CHECK(!S(177, o, 9)); CHECK(!S(178, o, r, r + 4)); CHECK(rd(r) == 4 && rd(r + 4) == 9); CHECK(!S(171, o));
}
// A loop that computes with its interrupts open must keep its processor, one that only opens them must not hold it; both must be able to end
static void spu_computes(Ppu& c) {
    std::vector<u32> t; std::atomic<int> at{ 0 }; std::atomic<u64> took[2]{}; u32 r = mem(16), o;
    for (bool waits : { false, true }) {
        at = 0; t.clear(); spu_body = [&](Spu& c, u8*, u32) {
            out(c, 1, 0x200); reopen(c); auto round = [&] { if (waits) reopen(c); else spu::interrupts(c, 0x10); CHECK(spu_interrupt(c, 0x40, true) == 0x40); };
            u64 t0 = micros(); for (int i = 0; i < 20000 && micros() - t0 < 2000000; i++) round(); took[waits] = micros() - t0; at = 1; for (;;) round();
        };
        o = group(c, 1, &t); CHECK(!S(173, o)); while (!at) Sleep(1); Sleep(3); u64 t0 = micros(); CHECK(!S(177, o, 9)); CHECK(!S(178, o, r, r + 4)); CHECK(micros() - t0 < 1000000); CHECK(rd(r) == 4 && rd(r + 4) == 9); CHECK(!S(171, o));
    }
    printf("  20000 rounds with interrupts open: %llu us computing, %llu us waiting\n", took[0].load(), took[1].load()); CHECK(took[0] < 500000); CHECK(took[1] >= 1000000);   // each rest of a waiting one is 100 us or more
}
static void event_flags(Ppu& c) {
    u32 p = mem(16), a = mem(32), v = mem(16); st32(g + a, 2); st32(g + a + 20, 0x20000); CHECK(!S(82, p, a, 5)); u32 id = rd(p); CHECK(!S(139, id, v)); CHECK(ld64(g + v) == 5); CHECK(S(86, id, 7, 1, v) == EBUSY_); CHECK(!S(86, id, 6, 2, v)); CHECK(ld64(g + v) == 5); CHECK(!S(86, id, 4, 0x11, v)); CHECK(!S(139, id, v)); CHECK(ld64(g + v) == 1); CHECK(S(85, id, 2, 3, v, 0) == EINVAL_); CHECK(S(85, id, 2, 1, v, 15000) == ETIMEDOUT_); CHECK(!S(118, id, 0));
    std::atomic<u64> sum{ 0 }; go(c, 9, [&](Ppu& c, int me) { u32 v = mem(16); for (int i = 0; i < 8000; i++) if (!me) {} else if (me < 5) { CHECK(!S(85, id, 1ull << me, 0x11, v, 0)); CHECK(ld64(g + v) >> me & 1); sum++; CHECK(!S(87, id, 1ull << (me + 32))); } else { CHECK(!S(87, id, 1ull << (me - 4))); CHECK(!S(85, id, 1ull << (me + 28), 0x12, v, 0)); } }); CHECK(sum == 32000); CHECK(!S(139, id, v)); CHECK(!ld64(g + v));   // a ping-pong of four pairs
    std::atomic<int> gone{ 0 }; go(c, 3, [&](Ppu& c, int me) { u32 v = mem(16); if (me) { CHECK(S(85, id, 1, 1, v, 0) == ECANCELED_); gone++; } else { Sleep(40); CHECK(S(83, id) == EBUSY_); CHECK(!S(132, id, v)); CHECK(rd(v) == 2); } }); CHECK(gone == 2); CHECK(!S(83, id)); CHECK(S(87, id, 1) == ESRCH_); st32(g + a + 20, 0x10000); CHECK(!S(82, p, a, 0)); id = rd(p); go(c, 2, [&](Ppu& c, int me) { if (me) CHECK(S(85, id, 1, 1, 0, 60000) == ETIMEDOUT_); else { Sleep(20); CHECK(S(85, id, 1, 1, 0, 0) == EPERM_); } }); CHECK(!S(83, id));
}
// The event "reservation lost" comes when the line changes, not when somebody looks: whoever finds out by a conditional store that fails, or takes the next line, finds it waiting. The broad half of a collision program slept for ever without it
static void spu_lost(Ppu& c) {
    u32 a = mem(128), b = mem(128), x = 1; run_group(c, 1, [&](Spu& c, u8*, u32) {
        const u32 LOST = 0x400; auto take = [&](u32 l) { mfc(c, 0xD0, 0x2000, l, 128); CHECK(in(c, 27) == 4); }; auto put = [&](u32 l) { mfc(c, 0xB4, 0x2000, l, 128); return in(c, 27); }; auto change = [&](u32 l) { st32(g + l + 8, ++x); }; auto told = [&] { u32 n = count(c, 0); if (n) CHECK(in(c, 0) == LOST); out(c, 2, LOST); return n; }; out(c, 1, LOST); out(c, 2, LOST); CHECK(!told());
        take(a); change(a); CHECK(put(a) == 1); CHECK(told()); CHECK(!told()); take(a); CHECK(put(a) == 0); CHECK(!told()); CHECK(put(a) == 1); CHECK(!told());      // the last: there was no reservation, so none was lost
        take(a); change(a); take(b); CHECK(told()); take(a); CHECK(!told()); change(a); take(a); CHECK(told()); take(a); CHECK(!told()); take(a); CHECK(put(b) == 1); CHECK(!told()); out(c, 1, 0); });
}
static Test all_[] = { { "spulost", spu_lost }, { "spuarrivals", spu_arrivals }, { "spujobs", spu_jobs }, { "flags", event_flags }, { "spumoves", spu_moves }, { "spulines", spu_lines }, { "spuwake", spu_wake<CONDITIONAL> }, { "spuplain", spu_wake<ALONE> }, { "spulooked", spu_wake<LOOKED> }, { "spuevents", spu_events }, { "spugroups", spu_groups }, { "spucode", spu_code }, { "spuinterrupts", spu_interrupts }, { "spucomputes", spu_computes }, { "shortwaits", short_waits }, { "mailboxes", mailboxes }, { "spukeeps", spu_keeps }, { "places", places } };
