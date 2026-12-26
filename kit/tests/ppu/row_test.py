"""Jumps into a row of stores (tools/ppu/analyze.cpp: read_row): python ../kit/tests/ppu/row_test.py [PPU.exe]        in the folder of the game; needs no program of a game
Two functions of our own that fill memory, put together here word by word, are translated, compiled and run for every length; then shapes that look like it and are none, which have to stay jumps through a pointer; and an import
stub, which is none of them."""
import re, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter().resolve(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); bad = 0; TEXT = 0x10000
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
D = lambda op, d, a, i: op << 26 | d << 21 | a << 16 | i & 0xFFFF
li = lambda d, i: D(14, d, 0, i); addi = lambda d, a, i: D(14, d, a, i); addis = lambda d, a, i: D(15, d, a, i); subfic = lambda d, a, i: D(8, d, a, i); cmpwi = lambda a, i: D(11, 0, a, i); stdu = lambda s, a, i: D(62, s, a, i | 1); std = lambda s, a, i: D(62, s, a, i); lwz = lambda d, a, i: D(32, d, a, i)
not_ = lambda a, s: 31 << 26 | s << 21 | a << 16 | s << 11 | 124 << 1; add = lambda d, a, b: 31 << 26 | d << 21 | a << 16 | b << 11 | 266 << 1; rlwinm = lambda a, s, sh, mb, me: 21 << 26 | s << 21 | a << 16 | sh << 11 | mb << 6 | me << 1; mtctr = lambda s: 0x7C0903A6 | s << 21; bc = lambda bo, bi, by: 16 << 26 | bo << 21 | bi << 16 | by & 0xFFFC
BCTR = 0x4E800420; BLR = 0x4E800020; NOP = 0x60000000
def const(d, at): return [li(d, at & 0xFFFF), addis(d, d, (at + 0x8000 >> 16) & 0xFFFF)]
def small(at, base=0, mask=(27, 29), between=(), before=()):           # r3: place, r4: value, r5: bytes, a multiple of 8 up to 56. The jump goes to the end of the row minus a word for every 8 bytes
    n = 8 + len(between) + len(before); row = at + 4 * n               # row: the word behind the bctr
    return const(9, row + base) + [rlwinm(10, 5, 31, *mask), subfic(10, 10, 28), *before, add(9, 9, 10), mtctr(9), *between, addi(3, 3, -8), BCTR] + [stdu(4, 3, 8)] * 7 + [BLR]
def large(at):                                                         # any multiple of 8: a loop for 32 bytes a time lies between the mtctr and the bctr; the value is added: 0 to 3 words of the row are left out
    head = [not_(8, 5), rlwinm(7, 8, 31, 28, 29), 0, 0, add(8, 7, 6), mtctr(8), cmpwi(5, 32), bc(12, 0, 4 * 9), std(4, 3, 0), std(4, 3, 8), std(4, 3, 16), std(4, 3, 24), addi(5, 5, -32), addi(3, 3, 32), cmpwi(5, 32), bc(4, 0, -28), addi(3, 3, -8), BCTR]
    head[2:4] = const(6, at + 4 * len(head)); return head + [stdu(4, 3, 8)] * 3 + [BLR]
def elf(functions, stub=False):                                        # each function: words made for its address. Returns the file and where they start
    words = []; at = []
    for f in functions: at.append(TEXT + 4 * len(words)); words += f(at[-1]) + [NOP] * 2
    if stub: at.append(TEXT + 4 * len(words)); words += [li(12, 0), addis(12, 12, 2), lwz(12, 12, 0x200), std(2, 1, 40), lwz(0, 12, 0), lwz(2, 12, 4), mtctr(0), BCTR]
    code = struct.pack(f'>{len(words)}I', *words); size = len(code); shoff = 0x200 + size + 7 & ~7
    h = b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, 0x20100, 64, shoff, 0, 64, 56, 3 if stub else 1, 64, 2, 0)
    seg = struct.pack('>IIQQQQQQ', 1, 5, 0x200, TEXT, TEXT, size, size, 0x10000)
    if stub:                                                           # one library with one function, as a program for the console names it; the entry's descriptor has a TOC, so that the whole search runs
        o = shoff + 128; v = 0x20000; b = bytearray(0x300); b[0x40:0x46] = b'libro\0'; struct.pack_into('>I', b, 0x50, 0x12345678); struct.pack_into('>I', b, 0x200, at[-1]); struct.pack_into('>2I', b, 0x100, at[0], 0x28000)
        struct.pack_into('>BBHHHIIIII', b, 0, 0x2C, 0, 1, 9, 1, 0, 0, 0, v + 0x40, v + 0x50); struct.pack_into('>I', b, 24, v + 0x200); struct.pack_into('>8I', b, 0x80, 0x28, 0x1B434CEC, 0, 0, 0, 0, v, v + 0x2C)
        seg += struct.pack('>IIQQQQQQ', 1, 6, o, v, v, len(b), len(b), 0x10000) + struct.pack('>IIQQQQQQ', 0x60000002, 4, o + 0x80, v + 0x80, 0, 0x28, 0x28, 8)
    f = bytearray(h + seg); f += bytes(0x200 - len(f)) + code; f += bytes(shoff - len(f)) + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, TEXT, 0x200, size, 0, 0, 4, 0); return bytes(f) + (bytes(b) if stub else b''), at
def translate(T, functions, stub=False):
    d, at = elf(functions, stub); p = Path(T); (p / 'x.elf').write_bytes(d); (p / 'x.txt').write_text('\n'.join(f'{x:X}' for x in at)); r = subprocess.run([str(EXE), '--elf', 'x.elf', 'x.txt', 'o', '--jobs', '1'], cwd=p, capture_output=True, text=True)
    s = r.stdout + r.stderr; n = re.search(r'jump tables (\d+), (\d+) targets; (\d+) jumps', s); return r.returncode, s, tuple(map(int, n.groups())) if n else None, at
HARNESS = r"""#include <tmx/ppu.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tmx; namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; extern const CodeEntry kCode[]; extern const u32 kCodeCount; Fn** g_code; u32 g_code_begin, g_code_words;
void bad_call(Ppu&, u8*, u32 from, u32 to) { printf("bad call %X -> %X\n", from, to); exit(3); } void bad_instruction(Ppu&, u32, u32) { exit(3); } void trap(Ppu&, u8*, u32) { exit(3); } void import_call(Ppu&, u8*, u32) { exit(3); } void system_call(Ppu&, u8*) { exit(3); } u64 timebase() { return 0; }
bool store_conditional(Ppu&, u8*, u32, u64, u32) { exit(3); } void* jump_buffer(Ppu&, u32) { exit(3); } void long_jump(Ppu&, u32) { exit(3); } }
static TM_FUNC(missing) { (void)c; (void)m; puts("no function here"); exit(3); }
int main(int, char** a) {
    static Fn* table[0x4000]; for (auto& f : table) f = missing; g_code = table; g_code_begin = 0x10000; g_code_words = 0x4000; for (u32 i = 0; i < kCodeCount; i++) table[(kCode[i].at - 0x10000) / 4] = kCode[i].f;
    std::vector<u8> v(0x4000), want; int runs = 0, wrong = 0; static Ppu c; for (int which = 0; which < 2; which++) for (u32 n = 0; n <= (which ? 600u : 56u); n += 8) {
        u32 at = (u32)strtoul(a[1 + which], nullptr, 16); memset(&c, 0x5A, sizeof c); memset(c.cr, 0, 32); for (auto& x : v) x = 0xEE; want = v; c.r[3] = 0x1000; c.r[4] = 0x0123456789ABCDEFull; c.r[5] = n; for (u32 i = 0; i < n; i++) want[0x1000 + i] = (u8)(0x0123456789ABCDEFull >> (56 - 8 * (i & 7)));
        table[(at - 0x10000) / 4](c, v.data()); runs++; if (v != want) { wrong++; printf("function %d, %u bytes: wrong\n", which, n); } }
    printf("%d runs, %d wrong\n", runs, wrong); return wrong != 0;
}
"""
with tempfile.TemporaryDirectory() as T:
    rc, s, n, at = translate(T, [small, large]); say(rc == 0 and n == (2, 12, 0), 'two memory fills: 2 tables, 8 and 4 targets, no jump through a pointer' + ('' if n == (2, 12, 0) else f'   but {n} {s[-200:]}'))
    (Path(T) / 'h.cpp').write_text(HARNESS); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O2', '-EHsc', '-arch:AVX2', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', 'h.cpp', *(f'o/{p.name}' for p in (Path(T) / 'o').glob('*.cpp')), '-Feh.exe'], cwd=T, capture_output=True, text=True)
    if r.returncode: say(False, 'the translation does not compile: ' + (r.stdout + r.stderr)[-600:])
    else: r = subprocess.run([str(Path(T) / 'h.exe'), *(f'{x:X}' for x in at)], capture_output=True, text=True); say(r.returncode == 0 and r.stdout.strip() == '84 runs, 0 wrong', '   run for every length: ' + r.stdout.strip()[-200:])
    for what, f in (('the constant is not the address behind the jump', lambda at: small(at, 4)), ('the constant leads in front of the jump', lambda at: small(at, -8)), ('the value may be odd', lambda at: small(at, mask=(27, 30))), ('the value has more bits than the row has words', lambda at: small(at, mask=(20, 29))),
                    ('the value may be anything', lambda at: small(at, mask=(29, 2))), ('CTR counts a loop in between', lambda at: small(at, between=[NOP, bc(16, 0, -4)])), ('a call in between', lambda at: small(at, between=[0x48000001 | 8])), ('the register is loaded in between', lambda at: small(at, before=[lwz(9, 3, 0)])),
                    ('the register is written as the second one', lambda at: small(at, before=[D(33, 11, 9, 4)])), ('the constant went through a mask', lambda at: small(at, before=[rlwinm(9, 9, 0, 0, 31)])), ('several registers are loaded', lambda at: small(at, before=[D(46, 8, 3, 0)])), ('an ordinary jump through a pointer', lambda at: [lwz(9, 3, 0), mtctr(9), BCTR])):
        rc, s, n, at = translate(T, [f]); t = ''.join(p.read_text() for p in (Path(T) / 'o').glob('ppu_0*.cpp')); say(rc == 0 and n == (0, 0, 1) and re.search(r'call\(c, m, 0x\w+, \(tmx::u32\)c\.ctr & ~3u\); return;', t) is not None, f'stays a jump through a pointer: {what}' + ('' if n == (0, 0, 1) else f'   but {n} {s[-200:]}'))
    rc, s, n, at = translate(T, [lambda at: small(at), lambda at: [lwz(9, 3, 0), mtctr(9), BCTR]], True); say(rc == 0 and '1 imports' in s and n == (1, 8, 1), 'a program with an import: its stub is not counted, the real one is' + ('' if n == (1, 8, 1) else f'   but {n} {s[-300:]}'))
    def plain(at, load=0, by=9):                                       # a switch of code that was not optimised: the place in the table is a sum of its own, then a plain lwz. The table stands behind the bctr
        t = at + 4 * 10; return const(8, t) + [rlwinm(9, 3, 2, 0, 29), add(by, 9, 8), lwz(0, 9, load), NOP, NOP, add(0, 0, 8), mtctr(0), BCTR, 12, 16, 20, BLR, NOP, BLR]
    rc, s, n, at = translate(T, [plain], True); say(rc == 0 and n == (1, 3, 0), 'a switch with a plain load: 1 table, 3 targets' + ('' if n == (1, 3, 0) else f'   but {n} {s[-300:]}'))
    for what, f in (('the load has a distance', lambda at: plain(at, 4)), ('the loaded place is no sum', lambda at: plain(at, by=10))): rc, s, n, at = translate(T, [f], True); say(rc == 0 and n == (0, 0, 1), f'stays a jump through a pointer: {what}' + ('' if n == (0, 0, 1) else f'   but {n} {s[-300:]}'))
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
