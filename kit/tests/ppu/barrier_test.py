"""Barriers between a store and a load: python ../kit/tests/ppu/barrier_test.py [PPU.exe]        in the folder of the game; needs build/tools/ppu.exe and no program of a game, about 10 s
Two threads run translated code of our own: each stores its own word, passes a barrier and loads the word of the other. At least one of them must see the other's store, or a thread that goes to sleep and one that wakes it miss
each other. The system's own SPURS library does this with lwsync. Without any barrier it must go wrong here, else this PC shows nothing."""
import struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter().resolve(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); bad = 0; TEXT = 0x10000; ROUNDS = 3000000
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
D = lambda op, d, a, i: op << 26 | d << 21 | a << 16 | i & 0xFFFF
BLR = 0x4E800020; NOP = 0x60000000; SYNC = 0x7C0004AC; LWSYNC = 0x7C2004AC
flags = lambda op, barrier: [D(14, 0, 0, 1), D(38 if op == 'b' else 36, 0, 3, 0), barrier, D(34 if op == 'b' else 32, 3, 4, 0), BLR]        # li r0,1; stb/stw r0,0(r3); BARRIER; lbz/lwz r3,0(r4)
CASES = [('none, bytes', flags('b', NOP), False), ('sync, bytes', flags('b', SYNC), True), ('lwsync, bytes', flags('b', LWSYNC), True), ('lwsync, words', flags('w', LWSYNC), True)]
at = []; words = []
for _, f, _ in CASES: at.append(TEXT + 4 * len(words)); words += f + [NOP] * 3
def elf():
    code = struct.pack(f'>{len(words)}I', *words); n = len(code); sh = 0x200 + n + 7 & ~7; f = bytearray(b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, 0x20100, 64, sh, 0, 64, 56, 1, 64, 2, 0) + struct.pack('>IIQQQQQQ', 1, 5, 0x200, TEXT, TEXT, n, n, 0x100))
    f += bytes(0x200 - len(f)) + code; return bytes(f + bytes(sh - len(f)) + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, TEXT, 0x200, n, 0, 0, 4, 0))
HARNESS = r"""#include <tmx/ppu.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
using namespace tmx; namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; extern const CodeEntry kCode[]; extern const u32 kCodeCount; Fn** g_code; u32 g_code_begin, g_code_words;
void bad_call(Ppu&, u8*, u32, u32) { exit(3); } void bad_instruction(Ppu&, u32, u32) { exit(3); } void trap(Ppu&, u8*, u32) { exit(3); } void import_call(Ppu&, u8*, u32) { exit(3); } void system_call(Ppu&, u8*) { exit(3); }
bool store_conditional(Ppu&, u8*, u32, u64, u32) { exit(3); } void* jump_buffer(Ppu&, u32) { exit(3); } void long_jump(Ppu&, u32) { exit(3); } void code_hook(Ppu&, u8*, u32) { exit(3); } }
alignas(128) static u8 m[0x10000]; static u32 saw[2]; alignas(128) static std::atomic<u32> here; alignas(128) static std::atomic<u32> round_;
int main(int, char** a) {
    u32 at = (u32)strtoul(a[1], nullptr, 16), rounds = (u32)atoi(a[2]), missed = 0; Fn* f = nullptr; for (u32 i = 0; i < kCodeCount; i++) if (kCode[i].at == at) f = kCode[i].f; if (!f) return 4;
    auto side = [&](u32 me) { static Ppu cs[2]; Ppu& c = cs[me]; for (u32 n = 1; n <= rounds; n++) {
        while (round_.load(std::memory_order_acquire) != n) {} c.r[3] = me ? 0x5000 : 0x4000; c.r[4] = me ? 0x4000 : 0x5000; f(c, m); saw[me] = (u32)c.r[3]; here.fetch_add(1); } };
    std::thread x(side, 0u), y(side, 1u); for (u32 n = 1; n <= rounds; n++) { st32(m + 0x4000, 0); st32(m + 0x5000, 0); here = 0; round_.store(n); while (here.load(std::memory_order_acquire) != 2) {} missed += !saw[0] && !saw[1]; }
    x.join(); y.join(); printf("%u\n", missed); return 0;
}
"""
with tempfile.TemporaryDirectory() as T:
    p = Path(T); (p / 'x.elf').write_bytes(elf()); (p / 'x.txt').write_text('\n'.join(f'{x:X}' for x in at)); r = subprocess.run([str(EXE), '--elf', 'x.elf', 'x.txt', 'o', '--jobs', '1'], cwd=p, capture_output=True, text=True)
    if r.returncode: say(False, 'not translated: ' + (r.stdout + r.stderr)[-300:]); sys.exit(1)
    (p / 'h.cpp').write_text(HARNESS); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O2', '-EHsc', '-arch:AVX2', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', 'h.cpp', *(f'o/{x.name}' for x in (p / 'o').glob('*.cpp')), '-Feh.exe'], cwd=p, capture_output=True, text=True)
    if r.returncode: say(False, 'the translation does not compile: ' + (r.stdout + r.stderr)[-900:]); sys.exit(1)
    for (what, _, right), x in zip(CASES, at):
        r = subprocess.run([str(p / 'h.exe'), f'{x:X}', str(ROUNDS)], capture_output=True, text=True, timeout=300); n = int(r.stdout or -1); say(r.returncode == 0 and (n == 0) == right, f'{what}: in {n} of {ROUNDS} rounds neither saw the other' + ('' if right else ' (this PC can show the fault)'))
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
