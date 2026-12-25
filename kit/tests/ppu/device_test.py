"""`device` in the game's patches.txt, for the registers of raw SPUs: python ../kit/tests/ppu/device_test.py [PPU.exe]        in the folder of the game; needs no program of a game, about 5 s
A program of our own, put together here word by word, is translated without and with marked places: exactly the marked lines may be different, and they are the calls of device_load and device_store. Then it is compiled and run: the
runtime's side must see the right addresses, values and order, also where a register is loaded over its own address and in a loop that waits. A wrong old word, and every instruction that is no plain lwz or stw, must be refused."""
import re, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter().resolve(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); bad = 0; TEXT = 0x10000
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
D = lambda op, d, a, i: op << 26 | d << 21 | a << 16 | i & 0xFFFF
lwz = lambda d, a, i: D(32, d, a, i); stw = lambda d, a, i: D(36, d, a, i); addi = lambda d, a, i: D(14, d, a, i); X = lambda d, a, b, x: 31 << 26 | d << 21 | a << 16 | b << 11 | x << 1
BLR = 0x4E800020; EIEIO = 0x7C0006AC; NOP = 0x60000000
PLAIN = [stw(5, 6, -8), lwz(3, 4, 16), lwz(7, 7, 0), stw(8, 0, 0x7000), stw(5, 6, 4), BLR]              # the last store is not marked
WAIT = [stw(5, 3, 0), lwz(0, 3, 0), D(11, 0, 0, 0), 16 << 26 | 4 << 21 | 2 << 16 | (-12 & 0xFFFC), EIEIO, lwz(0, 9, 0), D(28, 0, 0, 1), 16 << 26 | 12 << 21 | 2 << 16 | (-12 & 0xFFFC), BLR]      # give the command until it is taken (0), then look until bit 0 is set
OTHERS = [('stb', D(38, 5, 6, 0)), ('lbz', D(34, 5, 6, 0)), ('sth', D(44, 5, 6, 0)), ('lwzu', D(33, 5, 6, 4)), ('stwu', D(37, 5, 6, 4)), ('lwzx', X(5, 6, 7, 23)), ('stwx', X(5, 6, 7, 151)), ('std', D(62, 5, 6, 0)), ('ld', D(58, 5, 6, 0)), ('stfs', D(52, 5, 6, 0)), ('lmw', D(46, 31, 6, 0)), ('addi', addi(5, 6, 1)), ('bl', 18 << 26 | 1 | 8), ('b', 18 << 26 | 8), ('bctrl', 0x4E800421)]
OTHER = [w for _, w in OTHERS] + [BLR, BLR]
at = []; words = []
for f in (PLAIN, WAIT, OTHER): at.append(TEXT + 4 * len(words)); words += f + [NOP] * 2
def elf():
    code = struct.pack(f'>{len(words)}I', *words); n = len(code); sh = 0x200 + n + 7 & ~7; f = bytearray(b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, 0x20100, 64, sh, 0, 64, 56, 1, 64, 2, 0) + struct.pack('>IIQQQQQQ', 1, 5, 0x200, TEXT, TEXT, n, n, 0x10000))
    f += bytes(0x200 - len(f)) + code; return bytes(f + bytes(sh - len(f)) + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, TEXT, 0x200, n, 0, 0, 4, 0))
def run(T, lines=None):
    p = Path(T); (p / 'x.elf').write_bytes(elf()); (p / 'x.txt').write_text('\n'.join(f'{x:X}' for x in at)); more = []
    if lines is not None: (p / 'p.txt').write_text('\n'.join(lines) + '\n'); more = ['--patches', 'p.txt']
    r = subprocess.run([str(EXE), '--elf', 'x.elf', 'x.txt', 'o', '--jobs', '1', *more], cwd=p, capture_output=True, text=True); return r.returncode, (r.stdout + r.stderr).strip(), {f.name: f.read_text().split('\n') for f in sorted((p / 'o').glob('*'))} if r.returncode == 0 else {}
word = lambda x: words[(x - TEXT) // 4]
ON = 'if (tmx::code_state().on[tmx::ALWAYS]) '
P, W, O = at
MARKS = [(P, 'st32(m + (tmx::u32)(c.r[6] + -8), c.r[5]);', 'tmx::device_store(c, m, (tmx::u32)(c.r[6] + -8), (tmx::u32)c.r[5], 4);'), (P + 4, 'c.r[3] = ld32(m + (tmx::u32)(c.r[4] + 16));', 'c.r[3] = (tmx::u32)tmx::device_load(c, m, (tmx::u32)(c.r[4] + 16), 4);'),
         (P + 8, 'c.r[7] = ld32(m + (tmx::u32)(c.r[7] + 0));', 'c.r[7] = (tmx::u32)tmx::device_load(c, m, (tmx::u32)(c.r[7] + 0), 4);'), (P + 12, 'st32(m + 0x7000u, c.r[8]);', 'tmx::device_store(c, m, 0x7000u, (tmx::u32)c.r[8], 4);'),
         (W, 'st32(m + (tmx::u32)(c.r[3] + 0), c.r[5]);', 'tmx::device_store(c, m, (tmx::u32)(c.r[3] + 0), (tmx::u32)c.r[5], 4);'), (W + 4, 'c.r[0] = ldv32(m + (tmx::u32)(c.r[3] + 0));', 'c.r[0] = (tmx::u32)tmx::device_load(c, m, (tmx::u32)(c.r[3] + 0), 4);'),
         (W + 20, 'c.r[0] = ldv32(m + (tmx::u32)(c.r[9] + 0));', 'c.r[0] = (tmx::u32)tmx::device_load(c, m, (tmx::u32)(c.r[9] + 0), 4);')]
line = lambda x: f'{x:X} {word(x):08X} device ALWAYS ; a register'
HARNESS = r"""#include <tmx/ppu.h>
#include <cstdio>
#include <cstdlib>
using namespace tmx; namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; extern const CodeEntry kCode[]; extern const u32 kCodeCount; Fn** g_code; u32 g_code_begin, g_code_words;
void bad_call(Ppu&, u8*, u32, u32) { exit(3); } void bad_instruction(Ppu&, u32, u32) { exit(3); } void trap(Ppu&, u8*, u32) { exit(3); } void import_call(Ppu&, u8*, u32) { exit(3); } void system_call(Ppu&, u8*) { exit(3); } u64 timebase() { return 0; }
bool store_conditional(Ppu&, u8*, u32, u64, u32) { exit(3); } void* jump_buffer(Ppu&, u32) { exit(3); } void long_jump(Ppu&, u32) { exit(3); } void code_hook(Ppu&, u8*, u32) { exit(3); }
static u32 asked; static bool waits; static struct Few { u32 n; void one() { if (++n > 100) exit(5); } } few;      // a wrong translation may wait for ever
u64 device_load(Ppu&, u8* m, u32 ea, u32 size) { few.one(); printf("load %X %u, before it %X\n", ea, size, (u32)ld32(m + 0x7000)); if (!waits) return 0xFFFFFFFF80000000ull + ea; asked++; return ea == 0x43014 ? asked < 3 : asked > 5; }
void device_store(Ppu&, u8* m, u32 ea, u64 v, u32 size) { few.one(); printf("store %X %llX %u\n", ea, v, size); if (size == 4 && ea < 0x8000) st32(m + ea, (u32)v); } }
int main(int, char** a) {
    static u8 m[0x10000]; static Ppu c; auto f = [](const char* s) { u32 at = (u32)strtoul(s, nullptr, 16); for (u32 i = 0; i < kCodeCount; i++) if (kCode[i].at == at) return kCode[i].f; exit(4); };
    c.r[4] = 0x44000; c.r[5] = 0xAAAAAAAA00000005ull; c.r[6] = 0x7000; c.r[7] = 0x1234; c.r[8] = 0xBBBBBBBB00000008ull; f(a[1])(c, m); printf("%llX %llX %X\n", c.r[3], c.r[7], (u32)ld32(m + 0x7004));
    waits = true; c.r[3] = 0x43014; c.r[5] = 0x40; c.r[9] = 0x4322C; f(a[2])(c, m);
    code_state().on[ALWAYS] = 0; st32(m + 0x6000, 77); c.r[4] = 0x5FF0; c.r[6] = 0x7008; c.r[7] = 0x6000; f(a[1])(c, m); printf("%llX %llX %X\n", c.r[3], c.r[7], (u32)ld32(m + 0x7000)); return 0;
}
"""
WANT = """store 6FF8 5 4
load 44010 4, before it 0
load 1234 4, before it 0
store 7000 8 4
80044010 80001234 5
store 43014 40 4
load 43014 4, before it 8
store 43014 40 4
load 43014 4, before it 8
store 43014 40 4
load 43014 4, before it 8
load 4322C 4, before it 8
load 4322C 4, before it 8
load 4322C 4, before it 8
4D 4D 8"""
with tempfile.TemporaryDirectory() as T:
    rc, said, plain = run(T); say(rc == 0 and len(plain) == 3, 'the program without a list' + ('' if rc == 0 else '   ' + said[-200:])); say(run(T, ['; nothing'])[2] == plain != {}, 'an empty list changes no byte'); say(not any('device' in l for t in plain.values() for l in t), 'and the new functions are not named')
    def differ(new): return sorted((x, y) for n in plain for x, y in zip(plain[n], new.get(n, [])) if x != y) if plain.keys() == new.keys() and all(len(plain[n]) == len(new[n]) for n in plain) else None
    for x, was, now in MARKS: rc, said, new = run(T, [line(x)]); d = differ(new); say(d == [(was, f'{ON}{{ {now} }} else {{ {was} }}')], f'{was}   one line is different, and it is the right one' + ('' if d and len(d) == 1 else f'   but {d} {said[-200:]}'))
    rc, said, new = run(T, [line(x) for x, *_ in MARKS]); say(rc == 0 and len(differ(new) or []) == len(MARKS), f'all {len(MARKS)} together: as many lines are different')
    (Path(T) / 'h.cpp').write_text(HARNESS); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O2', '-EHsc', '-arch:AVX2', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', 'h.cpp', *(f'o/{p.name}' for p in (Path(T) / 'o').glob('*.cpp')), '-Feh.exe'], cwd=T, capture_output=True, text=True)
    if r.returncode: say(False, 'the translation does not compile: ' + (r.stdout + r.stderr)[-900:])
    else: r = subprocess.run([str(Path(T) / 'h.exe'), f'{P:X}', f'{W:X}'], capture_output=True, text=True, timeout=60); say(r.returncode == 0 and r.stdout.strip() == WANT, 'run: addresses, values and order are right, and with the group off it is memory again' + ('' if r.stdout.strip() == WANT else f'   exit {r.returncode}\n{r.stdout}'))
    def refused(what, l, why): rc, said, _ = run(T, l); say(rc != 0 and why in said, f'refused: {what}' + ('' if rc else '   it was taken') + ('' if why in said or not rc else '   ' + said[-150:]))
    refused('a wrong old word', [f'{P:X} {word(P) ^ 1:08X} device ALWAYS'], f'at {P:08X} stands {word(P):08X}, not {word(P) ^ 1:08X}'); refused('a place twice', [line(P)] * 2, 'twice'); refused('a place without code', [f'{P + 4 * len(PLAIN):X} {NOP:08X} device ALWAYS'], 'no plain load or store')
    for i, (n, w) in enumerate(OTHERS): refused(f'{n} ({w:08X})', [f'{O + 4 * i:X} {w:08X} device ALWAYS'], 'no plain load or store of a word')
    refused('blr', [f'{P + 4 * len(PLAIN) - 4:X} {BLR:08X} device ALWAYS'], 'no plain load or store of a word')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
