"""Tests of what came with 1.0.0: python tests/extras/run.py [night bring report pause pages] [--mutants] [--out FOLDER]
Each is a program of its own and needs no game, no window and no sound that anybody hears. --mutants plants the mistakes of *.mutants.py in a copy, one at a time; each must be noticed."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
P = Path(__file__).resolve().parents[2]; T = Path(__file__).resolve().parent; a = sys.argv[1:]; O = Path(a[a.index('--out') + 1]) if '--out' in a else P / 'build/tests/extras'; O.mkdir(parents=True, exist_ok=True); a = [x for i, x in enumerate(a) if x != '--out' and (not i or a[i - 1] != '--out')]
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; R = 'runtime/src/'; L = 'launcher/src/'
OPT = [L + 'options.cpp', L + 'sources.cpp', L + 'packages.cpp']
TESTS = {  # test: its sources beside tests/extras/NAME_test.cpp
    'night': [R + 'night_mode.cpp'],
    'bring': [L + 'bring_saves.cpp', *OPT],
    'report': [L + 'report.cpp', *OPT],
    'pause': [],                                                       # takes pause_self.cpp in itself
    'pages': [R + 'menu_extras.cpp', R + 'menu_book.cpp', R + 'menu_texts.cpp', L + 'pc_settings.cpp', L + 'bring_saves.cpp', L + 'report.cpp', *OPT],
}
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -DUNICODE -D_UNICODE -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS -DTMX_INPUT_LAYER=1 -DTMX_OVERLAY=1 -Wno-deprecated-declarations -Wno-unused-function -Wno-macro-redefined'.split()
JOBS = int(os.environ.get('TMX_JOBS', 6)); LIBS = 'user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dxgi.lib bcrypt.lib'.split()
INSIDE = {'pause'}                                                     # the test's own file takes the source in: it is compiled anew with a mistake
def cc(src, obj, root=None): inc = [x for r in (root, P) if r for x in (f'-I{r}', f'-I{r / "runtime/src"}', f'-I{r / "runtime/include"}', f'-I{r / "launcher"}', f'-I{r / "launcher/shared"}', f'-I{r / "launcher/src"}')]; r = subprocess.run([CL, *FLAGS, *inc, '-c', str(src), f'-Fo{obj}'], capture_output=True, text=True, cwd=P); return r.returncode, r.stdout + r.stderr
def link(objs, exe): r = subprocess.run([CL, '-nologo', *map(str, objs), f'-Fe{exe}', '-link', *LIBS], capture_output=True, text=True, cwd=P); return r.returncode, r.stdout + r.stderr
def objects(name): return [(T / f'{name}_test.cpp', O / name / 'test.obj')] + [(P / f, O / name / (Path(f).stem + '.obj')) for f in TESTS[name]]
def build(name):
    (O / name).mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(JOBS) as ex: res = list(ex.map(lambda x: cc(*x), objects(name)))
    for c, o in res:
        if c: return c, o
    return link([o for _, o in objects(name)], O / name / 'test.exe')
def go(name, d, t=90):
    e = os.environ | {'TMX_TEST_DIR': str(d / 'files')}
    try: r = subprocess.run([str(d / 'test.exe')], capture_output=True, text=True, encoding='utf8', errors='replace', timeout=t, cwd=P, env=e); return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired: return 99, 'stands still'
def mutant(job):                                                       # only what holds the mistake is compiled again
    name, k, (f, old, new) = job; s = (P / f).read_bytes().decode('utf8')
    if s.count(old) != 1: return f'{name} {k}: text found {s.count(old)} times: {old[:60]}'
    d = O / f'{name}_m{k}'; q = d / 'root' / f; q.parent.mkdir(parents=True, exist_ok=True); q.write_bytes(s.replace(old, new).encode('utf8')); src = T / f'{name}_test.cpp' if name in INSIDE else q; was = O / name / ('test.obj' if name in INSIDE else Path(f).stem + '.obj'); c, o = cc(src, d / was.name, d / 'root')
    if c: return f'{name} {k}: does not compile: {o[:300]}'
    c, o = link([d / was.name if x == was else x for _, x in objects(name)], d / 'test.exe')
    if c: return f'{name} {k}: does not link: {o[:300]}'
    c, o = go(name, d); return '' if c else f'{name} {k}: NOT NOTICED: {old[:70]} -> {new[:50]}'
if __name__ == '__main__':
    want = [x for x in a if not x.startswith('--')] or [t for t in TESTS if (T / f'{t}_test.cpp').exists()]; wrong = 0
    for t in want:
        c, o = build(t)
        if c: print(o[:4000]); sys.exit(f'{t} does not compile')
        c, o = go(t, O / t); print(o.rstrip()[-5000:]); wrong += c != 0
    if '--mutants' in a and not wrong:
        jobs = [(t, k, m) for t in want if (T / f'{t}.mutants.py').exists() for k, m in enumerate(eval((T / f'{t}.mutants.py').read_text('utf8')))]
        with ThreadPoolExecutor(JOBS) as ex: res = list(ex.map(mutant, jobs))
        for r in filter(None, res): print(r)
        print(sum(not r for r in res), 'of', len(res), 'planted mistakes noticed'); wrong += any(res)
    sys.exit(wrong != 0)
