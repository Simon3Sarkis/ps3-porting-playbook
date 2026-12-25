#pragma once
#include <vector>
#include "uses.h"
// Runs interpreted and looks whether anybody reads what SpuProgram::kept calls rubbish: a register that a function wrote and that is not among those that are right when it returns
struct Rubbish { u32 pc, r, from; const char* p; u64 n; }; static std::vector<Rubbish> rubbish; static u64 walked, returns;
static u32 walk(Spu& c, u8* ls, u32 pc, u32 back) {
    struct Frame { u32 back, me; u64 kept[2], wrote[2]; }; std::vector<Frame> st; u64 bad[2]{}; static u32 from[128];
    while (pc != back && pc != kSpuExit) {
        pc &= 0x3FFFC; u32 w = ld32(ls + pc), u = kUses[w >> 21], t = u & 32 ? w >> 21 & 127 : w & 127, a = w >> 7 & 127, b = w >> 14 & 127, k = w & 127; walked++;
        auto see = [&](u32 r) { if (bad[r / 64] >> (r % 64) & 1) { for (auto& x : rubbish) if (x.pc == pc && x.r == r && x.from == from[r]) { x.n++; return; } const char* n = "?"; for (u32 i = 0; i < c.loaded_count; i++) if (pc >= c.loaded[i].lo && pc < c.loaded[i].hi) n = c.loaded[i].program->name; rubbish.push_back({ pc, r, from[r], n, 1 }); } };
        if (u & 1) see(t); if (u & 2) see(a); if (u & 4) see(b); if (u & 8) see(k); u32 next = spu_step(c, ls, pc);
        if (u & 16) { bad[t / 64] &= ~(1ull << (t % 64)); if (!st.empty()) st.back().wrote[t / 64] |= 1ull << (t % 64); }
        if (u & 64 && next != pc + 4) { Frame f{ pc + 4, next, { ~0ull, ~0ull }, {} }; for (u32 i = 0; i < c.loaded_count; i++) { if (next < c.loaded[i].lo || next >= c.loaded[i].hi) continue; const SpuProgram& P = *c.loaded[i].program; if (SpuFn* fn = spu_find(P, c.loaded[i].bias, next)) for (u32 n = 0; n < P.kept_count; n++) if (P.table[(P.kept[n].pc - P.lo) >> 2] == fn) f.kept[0] = P.kept[n].r[0], f.kept[1] = P.kept[n].r[1]; } st.push_back(f); }
        else if (u & 128 && next != pc + 4) { size_t n = st.size(); while (n && st[n - 1].back != next) n--; if (n) { returns++; while (st.size() >= n) { Frame f = st.back(); st.pop_back(); for (u32 i = 0; i < 2; i++) { u64 x = f.wrote[i] & ~f.kept[i]; for (u32 r = 0; r < 64; r++) if (x >> r & 1) from[r + 64 * i] = f.me; bad[i] |= x; if (!st.empty()) st.back().wrote[i] |= f.wrote[i]; } } } }
        pc = next;
    }
    return pc;
}
