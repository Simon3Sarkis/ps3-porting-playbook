"""Loops that wait for another thread through a function of their own (tools/ppu/emit.cpp: find_waits): python ../kit/tests/ppu/waits_test.py [PPU.exe]        in the folder of the game; needs no program of a game
Functions of our own, put together word by word, are translated and compiled as a game's are. Each waits for a word of memory that another thread changes after a while. The compiler takes such a loop out (or never looks
again) unless its loads are marked, so each has to end neither before the change nor never. Without --careful-waits nothing is marked, as in the first game."""
import re, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter().resolve(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); bad = 0; sys.argv = sys.argv[:1]
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
TEXT = 0x10000; src = (K / 'tests/ppu/row_test.py').read_text('utf8'); exec(src[src.index('D = lambda'):src.index('def const(')] + src[src.index('def elf('):src.index('def translate(')])      # the same small assembler and the same file around the words
stw = lambda s, a, i: 36 << 26 | s << 21 | a << 16 | i & 0xFFFF; mr = lambda a, s: 31 << 26 | s << 21 | a << 16 | s << 11 | 444 << 1
bl = lambda words: 18 << 26 | (words * 4) & 0x3FFFFFC | 1; again = lambda words: bc(12, 2, words * 4)      # beq
FUNCTIONS = [lambda at: [mr(31, 31)] * 8 + [BLR],                          # 0: a short delay, 8 words that do nothing. Each function has two words of filling behind it
             lambda at: [lwz(5, 4, 0), BLR],                              # 1: looks for somebody else
             lambda at: [stw(6, 4, 64), BLR],                             # 2: writes
             lambda at: [bl(-19), lwz(0, 4, 0), cmpwi(0, 0), again(-3), li(3, 7), BLR],                  # 3: delay, look, again
             lambda at: [bl(-16), cmpwi(5, 0), again(-2), li(3, 7), BLR],                                # 4: the other one looks, again
             lambda at: [bl(-19), lwz(0, 4, 0), cmpwi(0, 0), again(-3), li(3, 7), BLR],                  # 5: through one that writes
             lambda at: [lwz(0, 4, 0), cmpwi(0, 0), again(22), *[stw(6, 4, 64)] * 19, li(3, 7), BLR, *[mr(31, 31)] * 33, 18 << 26 | (-57 * 4) & 0x3FFFFFC]]      # 6: the waiting half lies behind the end, as Sony's compiler does it (27 December 2026)
starts = []; n = 0
for f in FUNCTIONS: starts.append(n); n += len(f(0)) + 2
FUNCTIONS[3] = lambda at: [bl(starts[0] - starts[3]), lwz(0, 4, 0), cmpwi(0, 0), again(-3), li(3, 7), BLR]; FUNCTIONS[4] = lambda at: [bl(starts[1] - starts[4]), cmpwi(5, 0), again(-2), li(3, 7), BLR]; FUNCTIONS[5] = lambda at: [bl(starts[2] - starts[5]), lwz(0, 4, 0), cmpwi(0, 0), again(-3), li(3, 7), BLR]
MAIN = src[src.index('HARNESS = r"""') + 14:src.index('int main(int, char** a) {')].replace('#include <vector>', '#include <vector>\n#include <chrono>\n#include <thread>') + r"""
int main(int, char** a) {
    static Fn* table[0x4000]; for (auto& f : table) f = missing; g_code = table; g_code_begin = 0x10000; g_code_words = 0x4000; for (u32 i = 0; i < kCodeCount; i++) table[(kCode[i].at - 0x10000) / 4] = kCode[i].f; static u8 m[0x4000]; int wrong = 0;
    for (int k = 3; k < 7; k++) { u32 at = (u32)strtoul(a[1 + k], nullptr, 16); static Ppu c; memset(&c, 0, sizeof c); st32(m + 0x1000, 0); c.r[4] = 0x1000; auto t0 = std::chrono::steady_clock::now(); static volatile bool done; done = false;
        std::thread w([&] { std::this_thread::sleep_for(std::chrono::milliseconds(150)); *(volatile u32*)(m + 0x1000) = 0x01000000; }), end([&] { for (int i = 0; i < 100 && !done; i++) std::this_thread::sleep_for(std::chrono::milliseconds(20)); if (!done) { printf("%d never ends\n", k); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); } });
        table[(at - 0x10000) / 4](c, m); auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); done = true; w.join(); end.join(); if (ms < 140 || c.r[3] != 7) { wrong++; printf("%d ended before the change\n", k); } }
    printf("%d wrong\n", wrong); return wrong != 0;
}
"""
flags = re.search(r"^flags = '([^']*)'", (K / 'tools/build_game.py').read_text('utf8'), re.M)[1].split()
with tempfile.TemporaryDirectory() as T:
    T = Path(T); d, at = elf(FUNCTIONS); (T / 'x.elf').write_bytes(d); (T / 'x.txt').write_text('\n'.join(f'{x:X}' for x in at)); (T / 'h.cpp').write_text('#include <windows.h>\n' + MAIN)
    for careful in (True, False):
        r = subprocess.run([str(EXE), '--elf', 'x.elf', 'x.txt', 'o', '--jobs', '1', *(['--careful-waits'] if careful else [])], cwd=T, capture_output=True, text=True); s = r.stdout + r.stderr; t = ''.join(p.read_text() for p in (T / 'o').glob('ppu_0*.cpp')); body = lambda k: t[t.index(f'TM_FUNC(f_{at[k]:08X})'):].split('\n}')[0]
        said = re.search(r'loops that may wait through a function which only reads: (.*)', s); say(r.returncode == 0 and said and said[1].strip() == ('2, protected' if careful else '2, NOT protected (careful_waits)'), f'two of the three loops wait through a function that only reads ({said and said[1].strip()})')
        say([('ldv32(' in body(k)) for k in range(1, 7)] == ([True, False, True, False, False, True] if careful else [False] * 6), 'the loads that are marked' + ('' if careful else ': none without the option'))
        if not careful: continue
        r = subprocess.run([str(where.CLANG_CL), *flags, '-EHsc', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', 'h.cpp', *(f'o/{p.name}' for p in (T / 'o').glob('*.cpp')), '-Feh.exe'], cwd=T, capture_output=True, text=True)
        if r.returncode: say(False, 'does not compile: ' + (r.stdout + r.stderr)[-900:]); continue
        r = subprocess.run([str(T / 'h.exe'), *(f'{x:X}' for x in at)], capture_output=True, text=True); say(r.returncode == 0, 'every loop waits for the change and then ends: ' + r.stdout.strip().replace('\n', ', '))
        for f in (T / 'o').glob('ppu_0*.cpp'): f.write_text(f.read_text().replace('ldv32(', 'ld32('))
        subprocess.run([str(where.CLANG_CL), *flags, '-EHsc', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', 'h.cpp', *(f'o/{p.name}' for p in (T / 'o').glob('*.cpp')), '-Feh.exe'], cwd=T, capture_output=True, text=True)
        r = subprocess.run([str(T / 'h.exe'), *(f'{x:X}' for x in at)], capture_output=True, text=True); say(r.returncode != 0, 'and without the marks this test notices it: ' + r.stdout.strip().replace('\n', ', '))
print('all right' if not bad else f'{bad} BAD'); sys.exit(bad != 0)
