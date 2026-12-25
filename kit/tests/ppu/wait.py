"""The game's loops that wait for another processor must stay loops: python ../kit/tests/ppu/wait.py        (needs generated/ppu; --mutate reads the words the ordinary way and expects the test to notice)"""
import os, re, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where; K = where.enter(); O = Path('build/tests/wait'); O.mkdir(parents=True, exist_ok=True)
CL = where.CLANG_CL
flags = re.search(r"^flags = '([^']*)'", (K / 'tools/build_game.py').read_text(encoding='utf8'), re.M)[1].split()
texts = [p.read_text(encoding='utf8') for p in Path('generated/ppu').glob('ppu_0*.cpp')]
def function(name): t = next(t for t in texts if f'TM_FUNC({name})' in t); i = t.index(f'TM_FUNC({name})'); return t[i:t.index('\n}', i) + 2]
def loop(label, end=''):  # from a label to the first jump back to it
    t = next(t for t in texts if f'\n{label}:;' in t); i = t.index(f'\n{label}:;') + 1; j = t.index(f'goto {label};', i); return f'TM_FUNC(loop_{label}) {{\n{t[i:t.index(chr(10), j)]}\n{end}}}\n'
code = function('f_0094C448') + '\n' + loop('L94C188') + loop('LB6EAA8') + loop('LB6F648', 'LB6F660:;\n')
if '--mutate' in sys.argv: code = re.sub(r'\bldv(8|16|32|64)\(', r'ld\1(', code)
print(len(re.findall(r'\bldv\d+\(', code)), 'loads that wait')
cases = '''struct Case { const char* name; void (*f)(Ppu&, u8*); void (*prepare)(Ppu&, u8*); void (*release)(u8*); };
static const Case kCases[] = {
  { "f_0094C448", f_0094C448, [](Ppu& c, u8* m) { c.r[3] = 0x10000; c.r[4] = 0; st32(m + 0x10000, 0x20000); st32(m + 0x10000 + 400, 1); st32(m + 0x20040, 0xFFFFFFFF); }, [](u8* m) { st32(m + 0x20040, 5); } },
  { "94C188", loop_L94C188, [](Ppu& c, u8* m) { c.r[9] = 0x20000; st32(m + 0x20040, 0xFFFFFFFF); }, [](u8* m) { st32(m + 0x20040, 5); } },
  { "B6EAA8", loop_LB6EAA8, [](Ppu& c, u8*) { c.r[29] = 0x20001; }, [](u8* m) { st8(m + 0x20001, 2); } },
  { "B6F648", loop_LB6F648, [](Ppu& c, u8*) { c.r[29] = 0x20001; }, [](u8* m) { st8(m + 0x20001, 1); } },
};
'''
(O / 'wait_cases.inc').write_text(code + '\n' + cases, encoding='utf8')
r = subprocess.run([CL, *flags, f'-I{O}', f'-I{K}/runtime/include', '-Wno-everything', K / 'tests/ppu/wait.cpp', f'-Fe{O}/wait.exe', f'-Fo{O}/wait.obj'], capture_output=True, text=True)
if r.returncode: sys.exit((r.stdout + r.stderr)[:3000])
r = subprocess.run([str(O / 'wait.exe')], capture_output=True, text=True); print(r.stdout, end=''); sys.exit(r.returncode)
