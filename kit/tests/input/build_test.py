"""Tests of the input layer and of the button pictures, with pretended devices and without the game: python ../kit/tests/input/build_test.py input|buttons [--mutate] [TEST ...]   (about 25 s; --mutate plants mistakes that the tests have to notice, 2 minutes)
Other places by the environment: TMX_SRC (changed sources), TMX_SDL (folder with include/ and SDL3-static.lib), TMX_MAPPINGS (gamecontrollerdb.txt), TMX_TEST_OUT (build/tests/input). "buttons" reads the player's game."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; K = where.KIT; R = where.need_game(); game_file.make(R); SRC = where.sources(K, R / 'src'); TESTS = where.Both(R / 'tests/input', H);      # "buttons" tests the words and pictures of the game: its test is the game's
O = Path(os.environ.get('TMX_TEST_OUT', R / 'build/tests/input')); O.mkdir(parents=True, exist_ok=True); GIVEN = [K / 'launcher/third_party/sdl3']
SDL = Path(os.environ.get('TMX_SDL') or next((p for p in GIVEN if (p / 'SDL3-static.lib').exists()), GIVEN[0])); known = [p for p in [p / 'gamecontrollerdb.txt' for p in GIVEN] + [R / 'build/runtime/gamecontrollerdb.txt'] if p.exists()]
if known: os.environ.setdefault('TMX_MAPPINGS', str(known[0]))
os.environ.update({k: '0' for k in ('SDL_JOYSTICK_HIDAPI', 'SDL_XINPUT_ENABLED', 'SDL_JOYSTICK_RAWINPUT', 'SDL_JOYSTICK_DIRECTINPUT', 'SDL_JOYSTICK_WGI', 'SDL_JOYSTICK_GAMEINPUT')})      # a real controller that is plugged in would take a place
CL = where.CLANG_CL
FLAGS = '-nologo -std:c++20 -O2 -Z7 -EHsc -W4 -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Wno-unused-function -Wno-missing-field-initializers -Wno-unused-label'.split(); LIBS = 'user32 gdi32 shell32 winmm imm32 setupapi version ole32 oleaut32 advapi32 cfgmgr32'.split()
PARTS = {'input': ['input', 'input_options', 'input_devices', 'input_haptics', 'felt'], 'felt': ['input', 'input_options', 'input_devices', 'input_haptics', 'felt'], 'buttons': ['input', 'input_options', 'input_devices', 'input_haptics', 'felt', 'button_pictures', 'game_file']}; what = sys.argv[1]
def cc(src, obj, first=None): r = subprocess.run([str(CL), *FLAGS, *([f'-I{first}'] if first else []), *SRC.includes, f'-I{SDL / "include"}', f'-I{K / "runtime/include"}', f'-I{K / "third_party"}', '-c', str(src), f'-Fo{obj}'], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr
def link(objs, exe): r = subprocess.run([str(CL), '-nologo', *map(str, objs), str(SDL / 'SDL3-static.lib'), f'-Fe{exe}', '-link', *[x + '.lib' for x in LIBS]], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr
def build():
    jobs = [(SRC / f'{p}.cpp', O / f'{p}.obj') for p in PARTS[what]] + [(TESTS / f'{what}_test.cpp', O / f'{what}_test.obj')] + ([(R / 'build/made/game_text.cpp', O / 'game_text.obj')] if what == 'buttons' else [])
    with ThreadPoolExecutor(int(os.environ.get("TMX_JOBS", "4"))) as ex: res = list(ex.map(lambda j: cc(*j), jobs))
    for c, o in res:
        if o.strip(): print(o[:6000])
        if c: sys.exit(1)
    c, o = link([o for _, o in jobs], O / f'{what}_test.exe')
    if c: sys.exit(o[:4000])
def command(exe, out, args):
    if what in ('input', 'felt'): return [str(exe), *args]
    for d in ('user', 'files'): shutil.rmtree(out / d, ignore_errors=True); (out / d).mkdir(parents=True)
    return [str(exe), 'game', str(out / 'user'), str(out / 'files'), *args]
def mutant(m):
    k, (f, a, b, test) = m; s = (SRC / f'{f}').read_text(encoding='utf8')
    if s.count(a) != 1: return k, f'text found {s.count(a)} times', False
    d = O / f'm_{what}{k}'; d.mkdir(exist_ok=True); (d / f).write_text(s.replace(a, b), encoding='utf8'); own = f if f.endswith('.cpp') else 'button_pictures.cpp'
    if what == 'input' and own != f:                                  # a header of the layer: everything that sees it is compiled with the changed one
        for x in [*SRC.glob('input*'), *SRC.glob('felt*')]:
            if x.name != f: shutil.copy2(x, d / x.name)
        objs = []
        for x in [d / f'{q}.cpp' for q in PARTS[what]] + [H / 'input_test.cpp']:
            objs.append(d / (x.stem + '.obj')); c, o = cc(x, objs[-1], d)
            if c: return k, 'does not compile: ' + o[:300], False
        c, o = link(objs, d / 't.exe')
        if c: return k, 'does not link', False
        try: r = subprocess.run(command(d / 't.exe', d, [test] if test else []), capture_output=True, text=True, timeout=90, cwd=R); return k, f'exit {r.returncode}', r.returncode != 0
        except subprocess.TimeoutExpired: return k, 'stands still', True
    if own != f: shutil.copy2(SRC / own, d / own)
    c, o = cc(d / own, d / 'm.obj', d)
    if c: return k, 'does not compile: ' + o[:300], False
    c, o = link([d / 'm.obj' if p + '.cpp' == own else O / f'{p}.obj' for p in PARTS[what]] + [O / f'{what}_test.obj'] + ([O / 'game_text.obj'] if what == 'buttons' else []), d / 't.exe')
    if c: return k, 'does not link', False
    try: r = subprocess.run(command(d / 't.exe', d, [test] if test else []), capture_output=True, text=True, timeout=90, cwd=R); return k, f'exit {r.returncode}', r.returncode != 0
    except subprocess.TimeoutExpired: return k, 'stands still', True
if __name__ == '__main__':
    build(); a = [x for x in sys.argv[2:] if x != '--mutate']
    if '--mutate' not in sys.argv:
        first = subprocess.call(command(O / f'{what}_test.exe', O, a), cwd=R); second = subprocess.call(command(O / f'{what}_test.exe', O, ['still']), cwd=R, env=dict(os.environ, TMX_SECONDS='1')) if what == 'input' and (not a or 'still' in a) else 0      # as a test run: nothing may shake
        sys.exit(first or second)
    M = [m for m in eval((TESTS / f'{what}_test.mutants.py').read_text(encoding='utf8')) if not a or m[3] in a]
    with ThreadPoolExecutor(int(os.environ.get("TMX_JOBS", "4"))) as ex: res = list(ex.map(mutant, enumerate(M)))
    for k, why, ok in res:
        if not ok: print('NOT NOTICED', M[k], why)
    print(f'{sum(r[2] for r in res)} of {len(res)} mistakes noticed')
