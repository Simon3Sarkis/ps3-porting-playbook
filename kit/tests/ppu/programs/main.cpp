// Loads the PowerPC program into guest memory, runs each test function translated and native, compares.
#include <tmx/ppu.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
using namespace tmx;
#define TESTS(X) X(t_crc) X(t_sort) X(t_integers) X(t_floats) X(t_vectors) X(t_calls) X(t_structs) X(t_jumps)
#define X(n) extern "C" u64 n(u64);
TESTS(X)
#undef X
namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; extern const CodeEntry kCode[]; extern const u32 kCodeCount, kText, kTextEnd;
Fn** g_code; u32 g_code_begin, g_code_words; static std::map<u32, _JBTYPE*> jumps;
void bad_call(Ppu& c, u8*, u32 from, u32 to) { printf("bad call %X -> %X, lr %llX\n", from, to, c.lr); exit(3); }
void bad_instruction(Ppu&, u32 at, u32 w) { printf("bad instruction %X %08X\n", at, w); exit(3); }
void trap(Ppu&, u8*, u32 at) { printf("trap %X\n", at); exit(3); }
void import_call(Ppu&, u8*, u32) { exit(3); } void system_call(Ppu&, u8*) { exit(3); } u64 timebase() { return 0; }
bool store_conditional(Ppu&, u8*, u32, u64, u32) { exit(3); }
void* jump_buffer(Ppu&, u32 b) { auto& j = jumps[(b + 15) & ~15u]; if (!j) j = (_JBTYPE*)_aligned_malloc(sizeof(jmp_buf), 16); return j; }
void long_jump(Ppu&, u32 b) { longjmp(jumps.at((b + 15) & ~15u), 1); }
}
static TM_FUNC(missing) { printf("no function here, ctr %llX\n", c.ctr); (void)m; exit(3); }
int main(int argc, char** argv) { // ELF, names: "address name" per line
    std::vector<u8> d; FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) != d.size() || argc < 3) return 2; fclose(f);
    const u32 size = 0x12000000; u8* m = (u8*)_aligned_malloc(size, 65536); memset(m, 0, size);
    for (u32 i = 0; i < ld16(&d[56]); i++) { const u8* p = &d[ld64(&d[32]) + 56 * i]; if (ld32(p) == 1) memcpy(m + ld64(p + 16), &d[ld64(p + 8)], ld64(p + 32)); }
    g_code_begin = kText; g_code_words = (kTextEnd - kText) / 4; g_code = new Fn*[g_code_words]; for (u32 i = 0; i < g_code_words; i++) g_code[i] = missing; for (u32 i = 0; i < kCodeCount; i++) g_code[(kCode[i].at - kText) / 4] = kCode[i].f;
    std::map<std::string, u32> at; f = fopen(argv[2], "r"); char n[128]; u32 a; while (fscanf(f, "%x %127s", &a, n) == 2) at[n] = a;
    int bad = 0, count = 0; static Ppu c; enter_guest_float_mode();
    auto run = [&](const char* name, u64 (*native)(u64)) { u64 s = 0x123456789ABCDEFull; int fails = 0; for (int k = 0; k < 200; k++) {
        s = s * 6364136223846793005ull + 1442695040888963407ull; u64 seed = s ^ s >> 31;
        memset(&c, 0x5A, sizeof c); memset(c.cr, 0, 32); c.ca = c.so = c.ov = 0; c.r[1] = size - 4096; c.r[3] = seed; c.r[12] = at.at(name); g_code[(at.at(name) - kText) / 4](c, m);
        u64 want = native(seed); count++; if (c.r[3] != want || c.r[1] != size - 4096) { if (!fails++) printf("%s(%llX): translated %llX, native %llX\n", name, seed, c.r[3], want); } } printf("%-12s %s\n", name, fails ? "FAILED" : "same"); bad += fails; };
#define X(n) run(#n, n);
    TESTS(X)
    printf("%d runs, %d differences\n", count, bad); return bad != 0;
}
