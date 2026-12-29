"""Closing while shaders are being prepared, without a graphics card:  python launcher/tests/halt_test.py WORK_FOLDER --programs FILE --project FOLDER [--mutants]      after launcher/connect.py. FILE: "programs" of a shader store"""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
a = sys.argv[1:]; R = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(R / 'tools')); import game_file, where; game_file.make(where.GAME); SRC = where.sources(R, where.GAME / 'src')      # R: the kit
def take(n): i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return Path(v).resolve()
mutants = '--mutants' in a; a = [x for x in a if x != '--mutants']; programs, P = take('--programs'), take('--project'); W = Path(a[0]).resolve(); shutil.rmtree(W, ignore_errors=True); W.mkdir(parents=True)
CL = where.CLANG_CL; F = f'-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -w'.split()
def cc(f, o, first=()): r = subprocess.run([CL, *F, *(f'-I{x}' for x in (*first, *SRC.folders, where.GAME / 'build/made', where.GAME, R / 'runtime/include', R / 'third_party')), '-c', str(f), f'-Fo{o}'], capture_output=True, text=True); return r.returncode and (r.stdout + r.stderr)[:3000]
def build(d, text=None):
    d.mkdir(exist_ok=True)
    if text: (d / 'pipes.cpp').write_text(text, 'utf8')
    if e := cc(R / 'launcher/tests/halt_test.cpp', d / 'halt_test.obj', (d,)): return e
    r = subprocess.run([CL, '-nologo', *map(str, [d / 'halt_test.obj', *(W / f'{x}.obj' for x in OTHERS)]), f"-Fe{d / 'halt_test.exe'}", '-link', '-STACK:16777216', 'user32.lib'], capture_output=True, text=True); return r.returncode and (r.stdout + r.stderr)[:3000]
def run(d):
    T = d / 'temp'; T.mkdir(exist_ok=True)
    try: r = subprocess.run([str(d / 'halt_test.exe'), str(programs)], capture_output=True, text=True, timeout=90, env={**{k: v for k, v in os.environ.items() if not k.startswith('TMX_')}, 'TMX_SHADERC': str(P / 'build/runtime/libshaderc_shared.dll'), 'TEMP': str(T), 'TMP': str(T)}); return r.returncode, (r.stdout + r.stderr).strip()
    except subprocess.TimeoutExpired: return 77, 'FAILED: not done after 90 seconds'
OTHERS = ['programs', 'shaders', 'state', 'vk']
with ThreadPoolExecutor(4) as p: bad = [e for e in p.map(lambda x: cc(SRC / f'{x}.cpp', W / f'{x}.obj'), OTHERS) if e]
if bad or (bad := [e for e in [build(W / 'right')] if e]): sys.exit(bad[0])
code, out = run(W / 'right'); print(out)
if code or not mutants: sys.exit(code)
M = [('closing does not stop the threads', 'std::lock_guard l(work_lock); ending = true; } work_there.notify_all(); }', 'std::lock_guard l(work_lock); } work_there.notify_all(); }'), ('a draw still makes one', "p->exact == Pipe::IMPOSSIBLE || ending) return p;", "p->exact == Pipe::IMPOSSIBLE) return p;"), ('left out counts as impossible', 'enough ? Pipe::NOTHING : Pipe::IMPOSSIBLE', 'enough ? Pipe::IMPOSSIBLE : Pipe::IMPOSSIBLE'),
     ('closing before the start is forgotten', 'if (halted) ending = true;', ''), ('whoever waits for all is forgotten', 'return ending || (filled && jobs.empty() && !busy)', 'return filled && jobs.empty() && !busy'), ('nobody is told that it is off', 'p.exact.notify_all(); return true;', 'if (!ending) p.exact.notify_all(); return true;'), ('the next start is still closed', 'clears = VK_NULL_HANDLE; halted = false; }', 'clears = VK_NULL_HANDLE; }'),
     ('the end does not wait for the threads', 'for (auto& t : pool) t.join(); pool.clear();', 'for (auto& t : pool) t.detach(); pool.clear();'), ('whoever waits for the shaders waits for a search', 'const bool late = step_done;', 'const bool late = false;'), ('what the search finds is not kept', 'met_new = true; } save_met(); return false;', '} save_met(); return false;'), ('programs met in play are searched for', '&& !kept[0].count(r.vertex)', '')]
src = (SRC / 'pipes.cpp').read_text('utf8')
def one(i):
    what, was, now = M[i]
    if src.count(was) != 1: return what, f'its place is there {src.count(was)} times'
    if e := build(W / f'm{i}', src.replace(was, now)): return what, 'is not built: ' + e
    return what, None if any(run(W / f'm{i}')[0] for _ in range(20)) else 'was not noticed'      # some show only when closing falls between two steps of a thread
with ThreadPoolExecutor(3) as p: res = list(p.map(one, range(len(M))))
for w, r in res: print('noticed ' if not r else 'MISSED  ', w, r or '')
sys.exit(any(r for _, r in res))
