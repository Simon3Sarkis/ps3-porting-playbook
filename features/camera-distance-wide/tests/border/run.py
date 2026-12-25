"""No black border unless the player chose one (runtime/src/border.cpp), without the game, a few seconds: python tests/border/run.py [--mutate]"""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; R = Path(os.environ.get('TMX_ROOT', T.parents[1])); os.chdir(R); SRC = Path('runtime/src'); O = Path('build/border_test')
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; FLAGS = '-nologo -std:c++20 -O1 -EHsc -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -Ithird_party -w'.split()
MUTANTS = [('words(m, 40, 24)', 'true'), ('words(m, 40, 24)', 'false'), ('title(c, m); if (words(m, 39, 24)) nothing(m);', 'title(c, m);'), ('o[3] == 24', 'true'), ('memset(o, 0, 4);', ';'), ('c.pad0 = 1; title', 'title'), ('u32 page = (u32)c.r[3]; c.pad0 = 1; reset(c, m);', 'c.pad0 = 1; reset(c, m); u32 page = (u32)c.r[3];'),
    ('memset(m + page + kPage, 0, 16);', ''), ('kPage, 0, 16)', 'kPage, 0, 20)'), ('(s && atoi(s))', 'false'), ('none_ && ', ''), ('(u32)ld32(m + kWords + 12) == top', 'true')]
def one(out, src):
    out.mkdir(parents=True, exist_ok=True); r = subprocess.run([CL, *FLAGS, f'-I{SRC}', str(T / 'border_test.cpp'), str(src), f'-Fo{out}/', f'-Fe{out}/border_test.exe', '-link', 'user32.lib'], capture_output=True, text=True)
    if r.returncode: return None, r.stdout + r.stderr
    a = [subprocess.run([str((out / 'border_test.exe').resolve()), x], capture_output=True, text=True, timeout=30) for x in ('none', 'console')]; return any(x.returncode for x in a), a[0].stdout + a[1].stdout
def mutant(i):
    a, b = MUTANTS[i]; d = O / f'm{i}'; d.mkdir(parents=True, exist_ok=True); t = (SRC / 'border.cpp').read_text(encoding='utf8')
    if t.count(a) != 1: return i, 'does not fit'
    (d / 'border.cpp').write_text(t.replace(a, b), encoding='utf8'); r, s = one(d, d / 'border.cpp'); return i, 'found' if r else 'does not build' if r is None else 'NOT FOUND'
bad, text = one(O, SRC / 'border.cpp'); print(text, end='')
if '--mutate' in sys.argv and bad is False:
    with ThreadPoolExecutor(6) as x:
        for i, s in x.map(mutant, range(len(MUTANTS))): print(f'mutant {i}: {s}'); bad = bad or s != 'found'
sys.exit(bad is not False)
