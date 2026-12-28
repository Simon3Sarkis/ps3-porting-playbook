// Programs that lie in a file without Cg's head (shaders.cpp, bare_code): the numbers must be those that the chip's side finds for the same program in memory (vertex_code, fragment_code). No card, no game. For the kit's tests/gpu, sources: shaders, state
#include "programs.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
using namespace tmx::rt::gpu;
namespace tmx::rt::gpu { u64 bare_code(const u8* p, size_t bytes, bool fragment, size_t& length); bool raw_program(const State& s, bool fragment, u64 code, std::vector<u8>& text); }
int main() {
    std::mt19937 r(7); auto s = std::make_unique<State>(); auto mem = std::make_unique<TextMemory>(); u32 wrong = 0, taken = 0, moved = 0, count[2]{}, constants = 0, jumps = 0, early = 0, longest = 0; static u8 file[1200 * 16 + 64];
    for (int turn = 0; turn < 20000; turn++) for (int k = 0; k < 2; k++) {
        for (u8& x : file) x = (u8)r(); const u32 off = r() % 16 * 4 % 64; u8* p = file + off; const u32 n = 1 + r() % (turn % 10 ? 40 : k ? 900 : kProgram);
        for (u32 i = 0; i < n; i++) {                                 // plausible words; the end's bit only in the last one, or early under a jump beyond it
            u8* w = p + i * 16; if (k) { w[1] &= ~1; w[8 + 2] &= 0x7F; if (r() % 40 == 0) w[8 + 2] |= 0x80, w[1 + 0] &= ~1; } else { w[15] &= ~1; if (r() % 8) w[4] &= 7; }
        }
        u8* e = p + (n - 1) * 16; if (k) e[1] |= 1; else e[15] |= 1; if (r() % 6 == 0 && n > 4) { (k ? p[(n / 2) * 16 + 1] : p[(n / 2) * 16 + 15]) |= 1; }
        size_t length, room = sizeof file - off; u64 bare = bare_code(p, room, k, length); if (!bare) continue; count[k]++; early += length < n * 16; longest += !k && length / 16 > 512;
        Program q{}; q.fragment = k; q.head[10] = (u8)k; q.text.assign(p, p + length); memset(s.get(), 0, sizeof(State)); s->memory = mem.get(); place_program(*s, q, mem->text); u32 a, b; u64 real = k ? fragment_code(*s, a, b) : vertex_code(*s, a, b);
        if (real != bare) { if (wrong++ < 5) printf("%s program of %zu words: another number\n", k ? "fragment" : "vertex", length / 16); }
        std::vector<u8> back; const bool got = raw_program(*s, k, bare, back); if (!got || back.size() != length || memcmp(back.data(), p, length)) { if (wrong++ < 5) printf("%s program of %zu words: does not come back out of the chip's memory as it went in\n", k ? "fragment" : "vertex", length / 16); } taken++; if (raw_program(*s, k, bare + 1, back)) wrong++, printf("a program with another number was taken\n");
        if (!k && length / 16 < 400) {                                // the same one further back: comes out too, unless it jumps (its targets are places)
            const u32 at = 100; for (u32 i = (u32)(length / 16); i-- > 0;) memcpy(s->program[at + i], s->program[i], 16); memset(s->program, 0, at * 16); s->reg[0x1EA0 >> 2] = at; const u64 there = vertex_code(*s, a, b); if (raw_program(*s, false, there, back)) { moved++; if (back.size() != length || memcmp(back.data(), p, length)) wrong++, printf("a moved vertex program came out changed\n"); } }
        if (size_t l2; bare_code(p, length, k, l2) != bare || l2 != length) wrong++, printf("needs more than its length\n"); if (size_t l2; bare_code(p, length - 16, k, l2)) wrong++, printf("%s: a cut program was taken\n", k ? "fragment" : "vertex");
        if (k) { p[2 + (length / 16 - 1) * 16] ^= 8; size_t l2; u64 other = bare_code(p, room, k, l2); constants += other == bare; p[2 + (length / 16 - 1) * 16] ^= 8; }      // a constant behind the last instruction does not count
    }
    memset(file, 0, sizeof file); size_t l; if (bare_code(file, sizeof file, 0, l) || bare_code(file, sizeof file, 1, l)) wrong++, printf("empty memory is no program\n");
    printf("%u vertex and %u fragment programs without a head, %u ended early, %u ended with a constant, %u vertex programs longer than 512; %u wrong\n", count[0], count[1], early, constants, longest, wrong); printf("%u came back out of the chip's memory, %u of them from another place\n", taken, moved); return wrong || count[0] < 5000 || count[1] < 5000 || constants < 100 || taken < 10000 || moved < 200 || longest < 20;
}
