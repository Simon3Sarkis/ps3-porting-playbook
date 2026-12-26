"""Do the kit's sources and those of a game fit together? python ../kit/tests/syntax.py [--template] [--part K/N] [NAME ...]        in the folder of the game; nothing is built, nothing starts
Every C++ file of the runtime, the setup, the menu over the game and the player's half, and src/*.cpp and launcher/src/*.cpp of the game, is read by the compiler with the flags that the build scripts use (-fsyntax-only -Wall),
two at a time at idle priority. --template: with a copy of the kit's own template, the game that has nothing. NAME: only files with this in their path. Linking can still fail: this finds what does not fit, not what is missing."""
import os, re, shutil, subprocess, sys, tempfile; from concurrent.futures import ThreadPoolExecutor; from pathlib import Path
K = Path(__file__).resolve().parents[1]; a = sys.argv[1:]; part = (0, 1); keep = None; sys.path.insert(0, str(K / 'tools'))
if '--part' in a: i = a.index('--part'); part = tuple(map(int, a[i + 1].split('/'))); del a[i:i + 2]
if '--template' in a: a.remove('--template'); keep = tempfile.TemporaryDirectory(prefix='kit_template_'); G = Path(keep.name) / 'game'; shutil.copytree(K / 'template', G); os.environ['PORT_GAME'] = str(G)
import game_file, where; G = where.need_game(); game_file.make(G); L = K / 'launcher'; SRC = where.sources(K, G / 'src'); inc = lambda *d: [f'-I{x}' for x in d]
own = re.search(r"flags = '([^']*)'", (K / 'tools/build_runtime.py').read_text('utf8'))[1].split(); rt = [x for x in own if x not in ('-O2', '-Z7')] + ['-clang:-Wall', *inc(K / 'runtime/include', K / 'third_party', K / 'third_party/fsr3/made', G / 'build/made', G, *SRC.folders)]
split = [*rt, '-DTMX_SPLIT', *inc(L / 'third_party/sdl3/include')]; join = [*split, '-DTMX_INPUT_LAYER=1', '-DTMX_OVERLAY=1', *inc(L, L / 'shared', L / 'src', L / 'third_party/imgui')]; module = ['-nologo', '-std:c++20', '-DTMX_MODULE', '-w', '-arch:AVX2', *inc(G / 'build/made', K / 'runtime/include', L / 'code')]
ui = ['-nologo', '-std:c++20', '-EHsc', '-D_CRT_SECURE_NO_WARNINGS', '-W3', '-clang:-Wall', '-DUNICODE', '-D_UNICODE', '-DNOMINMAX', '-DTMX_INPUT_LAYER=1', '-DTMX_OVERLAY=1', '-Wno-unused-function', '-Wno-macro-redefined', '-Wno-nontrivial-memaccess', '-Wno-deprecated-declarations', *inc(G / 'build/made', L, L / 'shared', L / 'src', G / 'launcher/src', L / 'third_party/imgui', L / 'third_party/sdl3/include', K / 'third_party', K / 'runtime/include', *SRC.folders)]
jobs = [(p, split) for p in SRC.glob('*.cpp')] + [(L / 'code/parts.cpp', split), (L / 'code/parts.cpp', rt), (K / 'runtime/src/main.cpp', rt), (L / 'code/module.cpp', module), (G / 'build/made/game_text.cpp', rt)] + [(L / f'overlay/{n}.cpp', join) for n in ('connect', 'program')]
jobs += [(p, ui) for p in [*where.Both(G / 'launcher', L).glob('src/*.cpp'), L / 'overlay/overlay.cpp', *sorted((L / 'shared/ui').rglob('*.cpp'))]]
if a: jobs = [j for j in jobs if any(x in j[0].as_posix() for x in a)]
jobs = jobs[part[0]::part[1]]; low = getattr(subprocess, 'IDLE_PRIORITY_CLASS', 0)
def one(j): r = subprocess.run([str(where.CLANG_CL), *j[1], '-clang:-fsyntax-only', '-c', str(j[0])], capture_output=True, text=True, errors='replace', creationflags=low); o = [l for l in (r.stdout + r.stderr).splitlines() if re.search(r': (?:fatal )?(?:error|warning)', l)]; return j[0], o or ([(r.stdout + r.stderr)[-400:] or 'ended with an error'] if r.returncode else [])
bad = 0
with ThreadPoolExecutor(2) as x:
    for p, o in x.map(one, jobs): bad += bool(o); [print('BAD', p.name, l[-330:], flush=True) for l in o[:3]]
print(f'{len(jobs)} files with {G.name if not keep else "the template"}, {bad} with an error or a warning' if bad or not jobs else f'all right: {len(jobs)} files with {G.name if not keep else "the template"}'); sys.exit(bool(bad or not jobs))
