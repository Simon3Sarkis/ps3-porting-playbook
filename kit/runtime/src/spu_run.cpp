// Runs SPU code: translated where the address can be entered, interpreted everywhere else.
#include <tmx/spu.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace tmx {
std::atomic<unsigned long long> spu_dropped;
// For a fault hunt: TMX_SPU_INTERPRET=44_module_E24480,12_job: these programs (by the beginnings of their names, * for all) are never counted as loaded, so the interpreter does them instruction by instruction. If a fault goes away with it, the translation is to blame; if it stays, look elsewhere. Very slow
static bool only_interpreted(const char* name) {
    static const char* const list = getenv("TMX_SPU_INTERPRET"); if (!list || !*list) return false; if (*list == '*') return true;
    for (const char* s = list; *s;) { const char* e = strchr(s, ','); const size_t n = e ? (size_t)(e - s) : strlen(s); if (n && !strncmp(name, s, n)) return true; s += n + (e != nullptr); } return false;
}
void spu_load(Spu& c, const SpuProgram* p, u32 at, u32 from, u32 to) {
    if (only_interpreted(p->name)) return;
    u32 bias = p->relocatable ? at : 0, lo = p->lo + bias, hi = p->hi + bias; lo = lo > from ? lo : from; hi = hi < to ? hi : to; if (lo >= hi) return;
    if (bias & 15) spu_bad(c, lo, "a program loaded at an address that is not a multiple of 16");      // the translated code counts on it
    for (u32 k = c.loaded_count; k--;) if (auto& l = c.loaded[k]; l.program != p || l.bias != bias) spu_overwritten(c, k, lo, hi); else if (l.lo <= hi && l.hi >= lo) { lo = lo < l.lo ? lo : l.lo; hi = hi > l.hi ? hi : l.hi; l = c.loaded[--c.loaded_count]; }      // a part of the same program that joins on
    constexpr u32 ROOM = sizeof c.loaded / sizeof c.loaded[0]; if (c.loaded_count == ROOM) { u32 old = 0; for (u32 k = 1; k < ROOM; k++) if (c.loaded[k].used < c.loaded[old].used) old = k; spu_dropped++; spu_overwritten(c, old, 0, 0x40000); }      // 16 were too few for a game whose jobs load some twenty small pieces each: its job manager, loaded once and never again, was always the oldest and ran interpreted. spu_dropped is said at the end of the log
   // the one not used for longest; interpreted if anybody wants it
    c.loaded[c.loaded_count++] = { p, bias, lo, hi, ++c.clock };
}
// The console jumps to addresses, translated code returns to callers. When the code of a caller is gone its return address means nothing any more:
// the code that stands there now may pass through the same address, and a run that ended there would go on in the middle of the old program.
void spu_overwritten(Spu& c, u32 k, u32 from, u32 to) {
    auto& l = c.loaded[k]; from = from > l.lo ? from : l.lo; to = to < l.hi ? to : l.hi; if (from >= to) return;
    if (from - l.lo >= l.hi - to) { to = l.hi; } else from = l.lo;           // the larger rest stays
    for (SpuUntil* u = c.until; u; u = u->outer) if (u->pc >= from && u->pc < to) u->pc = kNowhere;
    if (to == l.hi) l.hi = from; else l.lo = to; if (l.lo >= l.hi) { l = c.loaded[--c.loaded_count]; }
}
int spu_repair(const SpuProgram& p, u32 k, u8* memory, u32& there) {
    const SpuRepair& r = p.repairs[k]; u8* at = memory + p.guest + r.at; there = (u32)ld32(at); if (there == r.is) return 0; if (there != r.was) return -1; st32(at, r.is); return 1;
}
// TMX_SPU_STEPS=1: where the interpreter had to begin, how often, and how many instructions it did from there, until translated code could go on. For natives.txt (`entry`) and for the translator; spu_steps_report writes it at the end of the log
struct Step { std::atomic<u64> key, times, count; }; static Step steps[4096]; static const bool steps_on = [] { const char* e = getenv("TMX_SPU_STEPS"); return e && *e == '1'; }();
static Step* step_at(Spu& c, u32 pc) {
    u32 k = c.loaded_count; for (u32 i = 0; i < c.loaded_count; i++) if (pc >= c.loaded[i].lo && pc < c.loaded[i].hi) { k = i; break; } const SpuProgram* p = k < c.loaded_count ? c.loaded[k].program : nullptr; const u64 key = (u64)(uintptr_t)p >> 3 << 18 | ((p ? pc - c.loaded[k].bias : pc) & 0x3FFFF);
    for (u32 i = (u32)((key ^ key >> 21) * 0x9E3779B1u >> 7) & 4095, n = 0; n < 64; i = (i + 1) & 4095, n++) { u64 was = 0; if (steps[i].key == key + 1 || steps[i].key.compare_exchange_strong(was, key + 1) || was == key + 1) return &steps[i]; } return nullptr;
}
// Code that belongs to no program (built by the game while it runs): its different contents, 1 KB from the place on or up to the end of the memory; TMX_SPU_STEPS_TO=FOLDER keeps the first eight of each place as step_PLACE_NUMBER.bin
struct Text { std::atomic<u32> pc, hash, times; }; static Text texts[256];
static void text_at(const u8* ls, u32 pc) {
    const u32 n = std::min(0x400u, 0x40000 - pc); u32 h = 2166136261u; for (u32 i = 0; i < n; i++) h = (h ^ ls[pc + i]) * 16777619u; h |= 1; u32 same = 0;
    for (auto& t : texts) { u32 was = 0; if (t.pc == pc && t.hash == h) { t.times++; return; } same += t.pc == pc; if (same < 8 && t.pc.compare_exchange_strong(was, pc)) { t.hash = h; t.times = 1; if (const char* e = getenv("TMX_SPU_STEPS_TO")) { char b[400]; snprintf(b, sizeof b, "%s/step_%05X_%u.bin", e, pc, same); if (FILE* f = fopen(b, "wb")) { fwrite(ls, 1, 0x40000, f); fclose(f); } } return; } if (same >= 8) return; }
}
void spu_steps_report(FILE* f) {
    if (!steps_on) return; for (auto& t : texts) if (t.pc) fprintf(f, "  code of no program at %05X, content %08X: %u times of those looked at\n", t.pc.load(), t.hash.load(), t.times.load()); std::vector<const Step*> v; for (auto& s : steps) if (s.key) v.push_back(&s); std::sort(v.begin(), v.end(), [](auto a, auto b) { return a->count > b->count; });
    fprintf(f, "  interpreted SPU code: program, address as it was linked, times begun, instructions\n"); for (size_t i = 0; i < v.size() && i < 200; i++) { const u64 k = v[i]->key - 1; const SpuProgram* p = (const SpuProgram*)(uintptr_t)(k >> 18 << 3); fprintf(f, "  step %-28s %05X %10llu %12llu\n", p ? p->name : "-", (u32)(k & 0x3FFFF), (unsigned long long)v[i]->times.load(), (unsigned long long)v[i]->count.load()); }
}
bool (*spu_recognise)(Spu& c, const u8* ls, u32 pc);                      // spu_threads.cpp: is this code of a program that is known, although nobody saw it come? Then it counts as loaded
// A straight row of whole registers stored to and loaded from fixed places (stqa, lqa), in code of no program, in one go: an engine builds such rows while it runs, to put 76 registers away and to fetch them (3FEC0, 1.4 million rows a second in one game).
// The same as that many single steps: each instruction is read when its turn comes, for the row may write over itself. It ends where a program begins, and at every address that somebody waits for. Returns where it goes on; the same address: no row here
u32 spu_row(Spu& c, u8* ls, u32 pc) {
    u32 end = 0x40000; for (u32 k = 0; k < c.loaded_count; k++) { const auto& l = c.loaded[k]; if (pc >= l.lo && pc < l.hi) return pc; if (l.lo > pc && l.lo < end) end = l.lo; } for (const SpuUntil* u = c.until; u; u = u->outer) if (u->pc > pc && u->pc < end) end = u->pc;
    for (; pc < end; pc += 4) { const u32 w = (u32)ld32(ls + pc), at = (u32)((s32)(s16)(w >> 7) * 4) & 0x3FFF0; if (w >> 23 == 0x41) spu::stqa(ls, c.r[w & 127], at); else if (w >> 23 == 0x61) c.r[w & 127] = spu::lqa(ls, at); else break; }
    return pc & 0x3FFFC;
}
u32 spu_run(Spu& c, u8* ls, u32 pc, u32 until) {
    u32 bias = c.bias, depth = c.depth; c.depth = 0; SpuUntil here{ until, c.until }; c.until = &here; Step* step = nullptr; bool strange = false;      // strange: the interpreter is at work already
    // A nested run also ends where an outer one does: the callers in between see an address that is not theirs and return too
    auto ends = [&] { for (SpuUntil* u = c.until; u; u = u->outer) if (pc == u->pc) return true; return pc == kSpuExit; };
    while (!ends()) {
        SpuFn* f = nullptr; pc &= 0x3FFFC; const SpuProgram* p = nullptr;
        for (u32 k = 0; k < c.loaded_count && !f; k++) if (pc >= c.loaded[k].lo && pc < c.loaded[k].hi && (f = spu_find(*c.loaded[k].program, c.loaded[k].bias, pc))) { c.bias = c.loaded[k].bias; c.loaded[k].used = ++c.clock; if (pc == c.loaded[k].program->entry + c.bias) p = c.loaded[k].program; }
        if (p && p->kind == 1 && spu_natives) if (SpuNative* n = spu_natives(*p); n && n(c, ls)) { pc = spu::go(c.r[0]); continue; }    // a job at its beginning, done by effects_*.cpp
        if (!f && !strange && spu_recognise && spu_recognise(c, ls, pc)) { strange = true; continue; } strange = !f;
        if (!f && !c.int_enabled) if (const u32 to = spu_row(c, ls, pc); to != pc) { const u32 n = (to - pc & 0x3FFFC) / 4; c.interpreted += n; c.interpreted_at = pc; if (steps_on) { if (!step && (step = step_at(c, pc))) step->times++; if (step) step->count += n; } pc = to; continue; }
        if (!f) { c.interpreted++; c.interpreted_at = pc; if (steps_on) { if (!step && (step = step_at(c, pc))) { step->times++; if (step->key - 1 < 0x40000 && (step->times < 16 || !(step->times & 255))) text_at(ls, pc); } if (step) step->count++; } } else step = nullptr;
        pc = f ? f(c, ls, pc) : spu_step(c, ls, pc); if (pc == kUnwind) { if (here.outer) break; pc = c.resume; continue; } if (!f && c.int_enabled) pc = spu_interrupt(c, pc, true);
    }
    c.until = here.outer; c.bias = bias; c.depth = depth; return pc;
}
u32 spu_interrupt(Spu& c, u32 next, bool window) { if (!c.int_enabled || !spu_event_due(c, window)) return next; c.srr0 = next; c.int_enabled = false; return 0; }
#ifdef TMX_SPU_COUNT
u32 spu_count_why; SpuSite* spu_sites; SpuHit* spu_hits; SpuSize* spu_sizes;                                                          // the register that was not as expected, and what about it
#define NO(k) { spu_count_why = n.r << 4 | k; return false; }
#else
#define NO(k) return false;
#endif
bool spu::holds_all(const V* r, const Need* need, u32 count) {
    for (u32 i = 0; i < count; i++) {
        const Need& n = need[i]; V x = r[n.r]; if (!_mm_testz_si128(x, quad(n.kz[1], n.kz[0])) || !_mm_testc_si128(x, quad(n.ko[1], n.ko[0]))) NO(1)
        if (n.lane && !same(x, n.lane == 4 ? _mm_srai_epi32(x, 31) : n.lane == 2 ? _mm_srai_epi16(x, 15) : _mm_cmpgt_epi8(zero(), x))) NO(2)
        if (n.canon && !same(x, vi(_mm_and_ps(vf(x), _mm_cmpneq_ps(vf(x), _mm_setzero_ps()))))) NO(3)   // NaN patterns are unequal to 0 and stay
        if (n.e < 200 && any(_mm_cmpgt_epi32(size(x), i32((u32)((n.e + 127) << 23) - 1)))) NO(4)
    }
    return true;
}
u32 spu_odd(Spu& c, u8* ls, u32 pc) { c.interpreted++; c.interpreted_at = pc; pc = spu_step(c, ls, pc); return c.int_enabled && pc < 0x40000 ? spu_interrupt(c, pc, true) : pc; }
// A call to an address its own program cannot enter: another program, or code nobody translated
u32 spu_call_outside(Spu& c, u8* ls, u32 pc, u32 back) {
    // Programs also call what never returns: SPURS and its modules hand the SPU to each other that way. Those runs would pile up, so at some point the
    // outermost one takes over; whoever does return then enters its caller at the return address.
    if (c.depth >= kSpuDepth || c.nested >= kSpuNested) { c.resume = pc; return kUnwind; }
    u32 depth = c.depth; c.nested++; u32 n = spu_run(c, ls, pc, back); c.nested--; c.depth = depth; return n;
}
}
