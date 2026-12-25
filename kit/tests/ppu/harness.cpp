// Runs translated instructions on prepared states: harness IN OUT. Each record is one case (see Case; run.py writes them).
#include <tmx/ppu.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tmx;
struct Word { u32 word; Fn* f; }; extern const Word kWords[];
extern const u32 kWordCount;
constexpr u32 kBase = 0x10000, kMem = 512;

#pragma pack(push, 1)
struct Case {
    u32 index, trapped; u64 r[32], f[32]; u8 v[32][16];
    u32 cr, ca; u64 ctr, lr; u32 res_addr, res_size; u8 mem[kMem];
};
#pragma pack(pop)

namespace tmx {
Fn** g_code; u32 g_code_begin, g_code_words; static bool trapped;
void bad_call(Ppu&, u8*, u32, u32) { abort(); }
void bad_instruction(Ppu&, u32, u32) { abort(); }
void trap(Ppu&, u8*, u32) { trapped = true; }
void import_call(Ppu&, u8*, u32) { abort(); }
void system_call(Ppu&, u8*) {}
u64 timebase() { return 0; }
void* jump_buffer(Ppu&, u32) { abort(); }
void long_jump(Ppu&, u32) { abort(); }
bool store_conditional(Ppu& c, u8* m, u32 ea, u64 x, u32 size) {
    bool ok = c.res_size == size && c.res_addr == ea && (size == 4 ? ld32(m + ea) : ld64(m + ea)) == c.res_value;
    c.res_size = 0; if (ok) { if (size == 4) st32(m + ea, x); else st64(m + ea, x); } return ok;
}
}

int main(int, char** argv) {
    FILE* i = fopen(argv[1], "rb"), *o = fopen(argv[2], "wb"); if (!i || !o) return 2;
    u8* m = (u8*)_aligned_malloc(kBase + kMem, 4096); static Ppu c; std::vector<Case> all;
    fseek(i, 0, SEEK_END); all.resize(ftell(i) / sizeof(Case)); fseek(i, 0, SEEK_SET); if (fread(all.data(), sizeof(Case), all.size(), i) != all.size()) return 2;
    enter_guest_float_mode();
    for (Case& k : all) {
        if (k.index >= kWordCount) return 2;
        memcpy(c.r, k.r, 256); memcpy(c.f, k.f, 256); for (int n = 0; n < 32; n++) c.v[n] = rev(_mm_loadu_si128((V*)k.v[n]));
        set_cr(c, 255, k.cr); c.ca = (u8)k.ca; c.so = c.ov = 0; c.ctr = k.ctr; c.lr = k.lr; memcpy(m + kBase, k.mem, kMem); trapped = false;
        c.res_addr = k.res_addr; c.res_size = k.res_size; c.res_value = !k.res_size ? 0 : k.res_size == 4 ? ld32(m + k.res_addr) : ld64(m + k.res_addr);
        kWords[k.index].f(c, m);
        memcpy(k.r, c.r, 256); memcpy(k.f, c.f, 256); for (int n = 0; n < 32; n++) _mm_storeu_si128((V*)k.v[n], rev(c.v[n]));
        k.cr = get_cr(c); k.ca = c.ca; k.ctr = c.ctr; k.lr = c.lr; memcpy(k.mem, m + kBase, kMem); k.trapped = trapped;
    }
    return fwrite(all.data(), sizeof(Case), all.size(), o) == all.size() && !fclose(o) ? 0 : 2;
}
