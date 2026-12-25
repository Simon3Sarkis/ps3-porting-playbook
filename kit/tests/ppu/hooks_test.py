"""The list of functions that the runtime may take over (ppu.exe --hooks): python ../kit/tests/ppu/hooks_test.py [PPU.exe] [PROGRAM.elf]        in the folder of the game; no compiler, the translator's text is read.
With a list only the functions in it get the question to the code table, one line each, and nothing else in the program changes. No list and an empty one are the same.
An address at which no function starts, a function of a system library, the same address twice and what is no address are refused, and the line is named. --program gives the same text in a name space of its own."""
import re, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
a = [Path(x).resolve() for x in sys.argv[1:]]; where.enter(); EXE = a[0] if a else Path('build/tools/ppu.exe').resolve(); ELF = a[1] if len(a) > 1 else Path('exe/game/EBOOT.elf').resolve(); bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
def run(T, text=None, *more):
    O = Path(T) / 'o'; O.mkdir(exist_ok=True); [p.unlink() for p in O.iterdir()]; c = [str(EXE), str(ELF), str(O), '--jobs', '2', *more]
    if text is not None: f = Path(T) / 'hooks.txt'; f.write_text(text, newline='\n'); c += ['--hooks', str(f)]
    r = subprocess.run(c, capture_output=True, text=True); return r.returncode, (r.stdout + r.stderr).strip(), {p.name: p.read_text(encoding='utf-8') for p in O.iterdir()}
with tempfile.TemporaryDirectory() as T:
    rc, said, plain = run(T); say(rc == 0 and len(plain) > 3, f'the program without a list: {len(plain)} files' + ('' if rc == 0 else '   ' + said[-200:]))
    if rc: sys.exit('nothing to compare with')
    say(not any('tmx::g_code[(' in t for t in plain.values()), '   nobody asks the code table')
    stubs = [int(x, 16) for x in re.findall(r'TM_FUNC\(f_(\w{8})\) \{ tmx::import_call', plain['ppu_table.cpp'])]; own = sorted({int(x, 16) for x in re.findall(r'TM_FUNC\(f_(\w{8})\);', plain['ppu_all.h'])} - set(stubs))
    pick = own[:1] + own[len(own) // 3:len(own) // 3 + 2] + own[-1:]; no = next(x + 4 for x in own if x + 4 not in own and x + 4 not in stubs)
    for what, text in (('an empty list', ''), ('a list of explanations only', '; nothing yet\n\n   ; no\n')): rc, said, new = run(T, text); say(rc == 0 and new == plain, f'{what}: the same bytes as without')
    rc, said, new = run(T, '; a list\n' + ''.join(f'{x:X} ; why\r\n' if k & 1 else f'  {x:08X}\n' for k, x in enumerate(pick))); say(rc == 0, f'a list of {len(pick)} functions: taken' + ('' if rc == 0 else '   ' + said[-200:]))
    want = dict(plain)
    for x in pick:
        n = next(n for n, t in want.items() if n != 'ppu_all.h' and f'TM_FUNC(f_{x:08X}) {{\n' in t)
        want[n] = want[n].replace(f'TM_FUNC(f_{x:08X}) {{\n', f'TM_FUNC(f_{x:08X}) {{\n{{ tmx::Fn* h = tmx::g_code[(0x{x:X} - tmx::g_code_begin) / 4]; if (h != f_{x:08X} && !c.pad0) return h(c, m); c.pad0 = 0; }}\n', 1)
    say(new == want, '   each of them asks, in one line at its start, and nothing else is different')
    for what, line in (('no function starts there', f'{no:X} ; wrong'), ('outside the program', 'FFFFFFF0'), *([('a function of a system library', f'{stubs[0]:X}')] if stubs else []), ('twice', f'{pick[0]:X}'), ('not an address', 'main'), ('two on a line', f'{pick[1]:X} {pick[2]:X}'), ('too long', f'0{pick[1]:08X}')):
        rc, said, new = run(T, f'; a list\n{pick[0]:X}\n{line}\n'); say(rc != 0 and not new and 'line 3:' in said and line in said, f'refused: {what}: {said[-150:]}')
    rc, said, _ = run(T, '', '--module', 'x', '1'); say(rc != 0 and 'not for a library' in said, 'refused: a list for a library')
    # a further program of the same game: the same text in a name space of its own, with hooks as well
    rc, said, new = run(T, f'{pick[0]:X}\n', '--program', 'program_x'); O = 'namespace tmx::program_x {\n'; rc2, _, first = run(T, f'{pick[0]:X}\n'); same = rc == rc2 == 0 and new.keys() == first.keys()
    for n in first if same else (): w = first[n]; same &= new[n] == (w.replace('using namespace tmx;\n', 'using namespace tmx;\n' + O, 1) + '}\n' if n == 'ppu_all.h' else w.replace('#include "ppu_all.h"\n\n', '#include "ppu_all.h"\n\n' + O, 1).replace('\nnamespace tmx {\nstruct', '}\n\nnamespace tmx {\nstruct', 1).replace('extern const CodeEntry kCode[]; extern', 'namespace program_x {\nextern const CodeEntry kCode[]; extern', 1)[:-2] + '} }\n' if n == 'ppu_table.cpp' else w.replace('#include "ppu_all.h"\n\n', '#include "ppu_all.h"\n\n' + O, 1) + '}\n')
    say(same, 'a second program: the same text in its own name space' + ('' if rc == 0 else '   ' + said[-200:]))
    r = subprocess.run([str(EXE), str(ELF), str(Path(T) / 'o'), '--hooks', str(Path(T) / 'gone.txt')], capture_output=True, text=True); say(r.returncode != 0 and 'cannot open' in r.stderr, 'refused: a list that is named but not there')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
