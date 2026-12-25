// Runs one SPU instruction per case, translated (for AVX2, for AVX-512) and interpreted: harness IN OUT (run.py writes and reads them)
#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tmx;
struct Word { u32 word; void (*f)(Spu&, u8*); }; extern const Word kWords[], kWordsWide[]; extern const u32 kWordCount;
constexpr u32 kPc = 0x1000;
#pragma pack(push, 1)
struct Case { u32 index, word, t, a, b, k, fpscr, pad; u8 v[4][16]; };                              // values for a, b, k, t in this order
struct Result { u8 t[16]; u32 others, stored, at, pc, fpscr, halt, channel, value, interrupts, pad[3]; u8 data[16]; };
#pragma pack(pop)
static Result* now;
namespace tmx {
extern const SpuProgram* const kSpuList[] = { nullptr }; extern const u32 kSpuProgramCount = 0;
u32 spu_read_channel(Spu&, u8*, u32 n) { return 0xC0000000 | n; }
u32 spu_channel_count(Spu&, u8*, u32 n) { return 0xD0000000 | n; }
void spu_write_channel(Spu&, u8*, u32 n, u32 x) { now->channel = n + 1; now->value = x; }
u32 spu_interrupt(Spu&, u32 next, bool) { return next; }
u32 spu_stop(Spu&, u8*, u32 s, u32 next) { now->halt = s; return next; }
void spu_bad(Spu&, u32 pc, const char* what) { printf("bad at %X: %s\n", pc, what); exit(3); }
}
int main(int, char** argv) {
    FILE* i = fopen(argv[1], "rb"), *o = fopen(argv[2], "wb"); if (!i || !o) return 2; fseek(i, 0, SEEK_END); std::vector<Case> in(ftell(i) / sizeof(Case)); fseek(i, 0, SEEK_SET); if (fread(in.data(), sizeof(Case), in.size(), i) != in.size()) return 2;
    const u32 size = 0x40000; u8* ls = (u8*)_aligned_malloc(size, 4096), *clean = (u8*)_aligned_malloc(size, 4096); for (u32 x = 0; x < size; x++) clean[x] = (u8)(x * 167 + (x >> 8) * 59 + 13); memcpy(ls, clean, size);
    static Spu c; std::vector<Result> out(in.size() * 3); const bool wide = spu_can_wide(); if (!wide) puts("no AVX-512"); spu::enter_spu_float_mode();
    for (size_t n = 0; n < in.size(); n++) for (int way = 0; way < 3; way++) {
        const Case& q = in[n]; Result& r = out[n * 3 + way]; now = &r; memset(&r, 0, sizeof r); st32(clean + kPc, q.word); memcpy(ls + kPc, clean + kPc, 4);
        V before[128]; for (u32 x = 0; x < 128; x++) c.r[x] = _mm_set1_epi32((int)(x * 0x01030507));
        const u32 to[4] = { q.a, q.b, q.k, q.t }; for (int x = 0; x < 4; x++) c.r[to[x]] = rev(_mm_loadu_si128((const V*)q.v[x])); memcpy(before, c.r, sizeof before);
        c.ls = ls; c.fpscr = q.fpscr; c.int_enabled = false; r.pc = kPc + 4;
        if (way == 1) r.pc = spu_step(c, ls, kPc); else { const Word* w = way && wide ? kWordsWide : kWords; if (!w[q.index].f) continue; w[q.index].f(c, ls); }
        for (u32 x = 0; x < 128; x++) if (x != q.t && memcmp(&before[x], &c.r[x], 16)) r.others++;
        _mm_storeu_si128((V*)r.t, rev(c.r[q.t])); r.fpscr = c.fpscr; r.interrupts = c.int_enabled; if ((_mm_getcsr() & ~63u) != spu::kSpuMxcsr) return 4;
        if (memcmp(ls, clean, size)) for (u32 x = 0; x < size; x += 16) if (memcmp(ls + x, clean + x, 16)) { r.stored++; r.at = x; memcpy(r.data, ls + x, 16); memcpy(ls + x, clean + x, 16); }
        for (u32 x = 0; x < 4; x++) clean[kPc + x] = (u8)((kPc + x) * 167 + (kPc >> 8) * 59 + 13); memcpy(ls + kPc, clean + kPc, 4);
    }
    return fwrite(out.data(), sizeof(Result), out.size(), o) == out.size() && !fclose(o) ? 0 : 2;
}
