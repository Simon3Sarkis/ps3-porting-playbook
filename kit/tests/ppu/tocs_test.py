"""A program with several TOCs (tools/ppu/analyze.cpp: find_code): python ../kit/tests/ppu/tocs_test.py [PPU.exe]        in the folder of the game; needs no program of a game
A made-up program whose functions are known by their descriptors alone. Those of a second TOC in the data have to be found; a few with an odd word behind them, many with a word from outside of the data, and records whose first word only looks like an address of code, are none."""
import re, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; where.enter(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
TEXT, DATA, SIZE = 0x10000, 0x20000, 0x8000; BLR, INSIDE = 0x4E800020, 0x38600000      # INSIDE: li r3, 0: whoever stands behind it stands in the middle of a function
def run(groups, steps=()):                                             # (how many functions, the word behind each address, the instruction in front of each function, how often each stands there); the distances that the stubs between two TOCs add
    groups = [(*x, *(BLR, 1)[len(x) - 2:]) for x in groups]; code = struct.pack('>I', BLR) + b''.join(struct.pack('>2I', x[2], BLR) for x in groups for _ in range(x[0]))[8:] + b''.join(struct.pack('>4I', 0xF8410028, 0x3C420000 | (x + 0x8000 >> 16 & 0xFFFF), 0x38420000 | x & 0xFFFF, BLR) for x in steps); b = bytearray(SIZE); at = 0; f = 0; entry = None      # function 0 stands at the first address of the code, each other one behind its instruction
    for k, toc, _, times in groups:
        if toc == A and entry is None: entry = DATA + at
        for _ in range(k): struct.pack_into(f'>{2 * times}I', b, at, *(TEXT + 8 * f, toc) * times); at += 8 * times; f += 1
    struct.pack_into('>8I', b, SIZE - 0x40, 0x28, 0x1B434CEC, 0, 0, 0, 0, 0, 0)      # what makes it a program for the console: here without any library
    o = 0x400; data = o + len(code) + 15 & ~15; sh = data + SIZE
    h = b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, entry, 64, sh, 0, 64, 56, 3, 64, 2, 0)
    h += struct.pack('>IIQQQQQQ', 1, 5, o, TEXT, TEXT, len(code), len(code), 16) + struct.pack('>IIQQQQQQ', 1, 6, data, DATA, DATA, SIZE, SIZE, 16) + struct.pack('>IIQQQQQQ', 0x60000002, 4, data + SIZE - 0x40, DATA + SIZE - 0x40, 0, 0x28, 0x28, 8)
    d = h + bytes(o - len(h)) + code; d += bytes(data - len(d)) + b + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, TEXT, o, len(code), 0, 0, 4, 0)
    with tempfile.TemporaryDirectory() as T:
        (Path(T) / 'x.elf').write_bytes(d); r = subprocess.run([str(EXE), 'x.elf', 'o', '--jobs', '1'], cwd=T, capture_output=True, text=True); s = r.stdout + r.stderr; m = re.search(r'functions (\d+) \((\d+) from descriptors', s)
    return tuple(map(int, m.groups())) if m and not r.returncode else s[-300:]
A, B, C = DATA + 0x4000, DATA + 0x6000, DATA + 0x7000
for what, groups, want in (('one TOC', [(10, A)], 10), ('two', [(10, A), (100, B)], 110), ('three', [(10, A), (64, B), (70, C)], 144), ('a word that stands there 63 times is none', [(10, A), (63, B)], 10), ('nor one that is not in the data', [(10, A), (200, 0x35000000)], 10)):
    got = run(groups); say(got == (want, want), f'{what}: {want} functions' + ('' if got == (want, want) else f'   but {got}'))
for what, groups, steps, want in (('a few, but a stub leads there', [(10, A), (20, B)], [B - A], 30), ('a stub leads from there', [(10, A), (20, B)], [A - B], 30), ('a stub to somewhere else', [(10, A), (20, B)], [B - A + 4], 10),
                                  ('over a third one', [(10, A), (20, B), (3, C)], [B - A, B - C], 33), ('two that only know each other', [(10, A), (20, B), (30, C)], [C - B], 10)):
    got = run(groups, steps); say(got == (want, want), f'{what}: {want} functions' + ('' if got == (want, want) else f'   but {got}'))
for what, groups, steps, want, records in (('records whose first word lies inside functions', [(10, A), (70, B, INSIDE)], [], 10, 10), ('the same few places many times', [(10, A), (17, B, INSIDE, 40)], [], 10, 10),
                                           ('two real ones among them, many times', [(10, A), (2, B, BLR, 50), (17, B, INSIDE)], [], 10, 10), ('half of the places inside', [(10, A), (40, B), (40, B, INSIDE)], [], 10, 10),
                                           ('behind a call', [(10, A), (70, B, 0x48000001)], [], 10, 10), ('behind a return on a condition', [(10, A), (70, B, 0x4C820020)], [], 10, 10),
                                           ('a second TOC with a few odd records', [(10, A), (64, B), (20, B, INSIDE)], [], 94, 94), ('one odd record many times', [(10, A), (40, B), (1, B, INSIDE, 100)], [], 51, 150),
                                           ('the first address of the code is a start', [(1, B), (32, B), (32, B, INSIDE), (10, A)], [], 75, 75), ('false ones beside a real one', [(10, A), (64, B), (100, C, INSIDE)], [], 74, 74),
                                           ('a stub leads there: as it was', [(10, A), (70, B, INSIDE)], [B - A], 80, 80),
                                           *((f'a second TOC behind {w}', [(10, A), (64, B, x)], [], 74, 74) for w, x in (('bctr', 0x4E800420), ('b', 0x48000100), ('b backwards', 0x4BFFFF00), ('zero words', 0), ('nops', 0x60000000)))):
    got = run(groups, steps); say(got == (want, records), f'{what}: {want} functions, {records} descriptors' + ('' if got == (want, records) else f'   but {got}'))
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
