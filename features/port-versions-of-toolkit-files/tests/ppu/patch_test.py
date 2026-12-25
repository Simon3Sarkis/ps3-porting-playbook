"""`tick` in tools/ppu/patches.txt on a call, also one through a pointer: python tests/ppu/patch_test.py [PPU.exe]        about 5 s; no compiler, no game: the translator's text is read.
What it must write for a call: with the option on the call only in a picture in which a new 1/30 s begins, else the original line; nothing else in the program may change; what is not a call must be refused."""
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; EXE = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else R / 'build/tools/ppu.exe'; bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
def run(T, lines):
    O = Path(T) / 'o'; O.mkdir(exist_ok=True); [p.unlink() for p in O.iterdir()]; a = []
    if lines: (Path(T) / 'p.txt').write_text('\n'.join(lines) + '\n'); a = ['--patches', str(Path(T) / 'p.txt')]
    r = subprocess.run([str(EXE), str(R / 'exe/v106/EBOOT.elf'), str(O), *a], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr, {p.name: p.read_text(encoding='utf-8').split('\n') for p in O.glob('ppu_*.cpp')}
ON = 'if (tmx::code_state().on[tmx::FPS]) '
with tempfile.TemporaryDirectory() as T:
    rc, _, plain = run(T, []); say(rc == 0 and len(plain) > 50, 'the program without patches')
    for what, line, call in (('a call through a pointer (bctrl)', '2DE610 4E9E0421 tick FPS', '{ c.lr = 0x2DE614; call(c, m, 0x2DE610, (tmx::u32)c.ctr & ~3u); }'), ('a call (bl)', '3218C4 4BEA131D tick FPS', '{ c.lr = 0x3218C8; f_001C2BE0(c, m); }')):
        rc, said, new = run(T, [line]); say(rc == 0, f'{what}: taken' + ('' if rc == 0 else '   ' + said.strip()[-120:]))
        d = [(a, b) for n in plain if n in new for a, b in zip(plain[n], new[n]) if a != b]; same = rc == 0 and plain.keys() == new.keys() and all(len(plain[n]) == len(new[n]) for n in plain)
        say(same and d == [(call, f'{ON}{{ if (tmx::code_state().tick) {{ {call} }} }} else {{ {call} }}')], '   one line is different, and it is the right one')
    for what, line in (('a return (blr)', '461AC 4E800020'), ('a jump through a pointer (bctr)', '%s'), ('a branch', '2DE1D4 41820018'), ('a jump', '2DE338 4BFFFEB4')):
        if '%s' in line:      # the first bctr of the program that is a jump table
            d = (R / 'exe/v106/EBOOT.elf').read_bytes(); import struct; off, = struct.unpack_from('>Q', d, 32); _, _, o, va, _, fs, _ = struct.unpack_from('>IIQQQQQ', d, off)
            i = next(i for i in range(0, fs, 4) if d[o + i:o + i + 4] in (b'\x4E\x80\x04\x20', b'\x4E\x9E\x04\x20') and va + i > 0x20000); line = f'{va + i:X} {d[o + i:o + i + 4].hex().upper()}'
        rc, said, _ = run(T, [line + ' tick FPS']); say(rc != 0 and 'jumps cannot be replaced' in said, f'refused: {what} {line}' + ('' if rc else '   it was taken') + ('' if 'jumps' in said or not rc else '   ' + said.strip()[-100:]))
    rc, said, _ = run(T, ['2DE610 4E9E0421 instead FPS']); say(rc != 0 and 'jumps cannot be replaced' in said, 'refused: `instead` of a call through a pointer')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
