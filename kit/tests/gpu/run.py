"""Every test of the renderer: python ../kit/tests/gpu/run.py [TEST ...]            builds (8 jobs at most) and runs them side by side, under a minute when nothing has to be built
python ../kit/tests/gpu/run.py --mutate [decode|surfaces|shaders|rsx|even] [FIRST LAST]    plants the mistakes of *.mutants.py one at a time in a copy; the tests have to notice every one
Tests: even decode mirror surfaces holes window present refuse steps edges keys check rsx shader replay lost gone bare. Needs MSYS2's libshaderc and validation layer; no window is ever shown. A test needs no game files except keys, check, replay, shader and decode's frames (build/capture)."""
import ast, os, re, shutil, struct, subprocess, sys, time, zlib
MAY_HANG = os.environ.get('TMX_MAY_HANG') == '1'   # planted mistakes that run on the real card have reset it (22 December 2026): surfaces, shaders, speed and shader --mutations only if a frozen PC does not matter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where; K = where.enter(); SRC = where.sources(K); T = Path(os.environ.get('TMX_TESTS', K / 'tests/gpu')); O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/gpu')); CAP = 'build/capture'; FRAMES = [100, 600, 1000, 1300, 1600, 2200, 2900]
CL = where.CLANG_CL; MSYS = str(where.SHADER_TOOLS)
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -w'.split() + [f'-I{K}/runtime/include', f'-I{K}/third_party', '-Ibuild/made', '-I.']
PDB = os.environ.get('TMX_TEST_PDB') == '1'; FLAGS += ['-Z7'] if PDB else []      # names for a profiler
ENV = dict(os.environ, VK_ADD_LAYER_PATH=MSYS, TMX_SHADERC=MSYS + '/libshaderc_shared.dll', TMX_HIDDEN_WINDOW='1')
GAME = ['game_file', 'game_text', 'upscale', 'moves']                                      # what stands in game.txt; surfaces.cpp asks for the title
PROGRAMS = {  # its own files, files of the runtime. window_test and keys take surfaces.cpp and shaders.cpp in with #include
    'decode': (['decode_test'], ['decode', 'state']), 'surfaces': (['surfaces_test', 'decode_stub', 'without_pipes'], [*GAME, 'surfaces', 'shaders', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state']), 'window': (['window_test', 'without_pipes'], [*GAME, 'decode', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state', 'shaders']),
    'refuse': (['refuse_test', 'without_pipes'], [*GAME, 'decode', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state', 'shaders']), 'present': (['present_test', 'without_pipes'], [*GAME, 'decode', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state', 'shaders']), 'even': (['even_test', 'even_rate', 'without_pipes'], [*GAME, 'decode', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state', 'shaders']), 'speed': (['speed_test'], ['decode', 'shaders', 'state']), 'lost': (['lost_test'], []), 'gone': (['gone_test', 'without_pipes'], [*GAME, 'decode', 'direct', 'shelf', 'mirror', 'relay', 'vk', 'state', 'shaders']), 'direct': (['direct_test'], [*GAME, 'rsx', 'pipes', 'programs', 'surfaces', 'direct', 'shelf', 'mirror', 'relay', 'shaders', 'decode', 'vk', 'state']), 'edges': (['edges_test'], [*GAME, 'rsx', 'pipes', 'programs', 'surfaces', 'direct', 'shelf', 'mirror', 'relay', 'shaders', 'decode', 'vk', 'state']), 'holes': (['holes_test'], [*GAME, 'rsx', 'pipes', 'programs', 'surfaces', 'direct', 'shelf', 'mirror', 'relay', 'shaders', 'decode', 'vk', 'state']),
    'steps': (['steps'], ['shaders', 'vk', 'state']), 'mirror': (['mirror_test'], ['mirror']), 'relay': (['relay_test'], ['relay', 'vk']), 'bare': (['bare_test'], ['shaders', 'programs', 'state']), 'keys': (['keys'], ['state']), 'check': (['check'], ['shaders', 'state']), 'rsx': (['rsx_test', 'without_effects'], ['rsx', 'pipes', 'programs', 'shelf', 'mirror', 'vk', 'state', 'upscale', 'moves']),
    'shader': (['shader_test', 'reference'], ['shaders', 'vk', 'state']), 'replay': (['replay'], [*GAME, 'rsx', 'pipes', 'programs', 'surfaces', 'direct', 'shelf', 'mirror', 'relay', 'shaders', 'decode', 'vk', 'state'])}
TAKES_IN = {'window_test': 'surfaces', 'present_test': 'surfaces', 'even_test': 'surfaces', 'even_rate': 'rate', 'refuse_test': 'surfaces', 'gone_test': 'surfaces', 'keys': 'shaders'}
def cc(source, obj, first=None):
    r = subprocess.run([CL, *FLAGS, *([f'-I{first}'] if first else []), *SRC.includes, f'-I{T}', '-c', str(source), f'-Fo{obj}'], capture_output=True, text=True, errors='replace'); return r.returncode and r.stdout + r.stderr
def link(exe, objs): r = subprocess.run([CL, '-nologo', *map(str, objs), f'-Fe{exe}', '-link', '-STACK:16777216', *(['-debug'] if PDB else []), 'user32.lib', 'gdi32.lib', 'shell32.lib'], capture_output=True, text=True, errors='replace'); return r.returncode and r.stdout + r.stderr
def build(names):
    O.mkdir(parents=True, exist_ok=True); heads = max(p.stat().st_mtime for p in [*SRC.glob('*.h'), *SRC.glob('*.inc'), *T.glob('*.h')]); jobs = {}
    for n in names: jobs.update({O / f't_{t}.obj': T / f'{t}.cpp' for t in PROGRAMS[n][0]}); jobs.update({O / f'{s}.obj': Path('build/made/game_text.cpp') if s == 'game_text' else SRC / f'{s}.cpp' for s in PROGRAMS[n][1]})
    def old(o, s): return not o.exists() or o.stat().st_mtime < max(heads, s.stat().st_mtime, (SRC / f'{TAKES_IN[s.stem]}.cpp').stat().st_mtime if s.stem in TAKES_IN else 0)
    todo = sorted(((o, s) for o, s in jobs.items() if old(o, s)), key=lambda j: -j[1].stat().st_size)
    with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS') or 8)) as p: bad = [e for e in p.map(lambda j: cc(j[1], j[0]), todo) if e]
    if bad: sys.exit(bad[0][:4000])
    with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS') or 8)) as p: bad = [e for e in p.map(lambda n: link(O / f'{n}.exe', objects(n)), names) if e]
    if bad: sys.exit(bad[0][:4000])
def objects(n): return [O / f't_{t}.obj' for t in PROGRAMS[n][0]] + [O / f'{s}.obj' for s in PROGRAMS[n][1]]
def run(exe, args, more={}, limit=170):
    try: r = subprocess.run([str(Path(exe).resolve()), *map(str, args)], capture_output=True, env={**ENV, **more}, timeout=limit); return r.returncode, (r.stdout + r.stderr).decode('latin1')
    except subprocess.TimeoutExpired: return 77, f'not done after {limit} s'

# ---- the seven recorded frames: the counts are taken from the recordings here, by other code
def expected(n):
    d = open(f'{CAP}/frame{n:05d}.tmxf', 'rb').read(); count = struct.unpack_from('<4I', d)[2]; r = {i * 4: x for i, x in enumerate(struct.unpack_from('<16384I', d, 16))}; cmd = struct.iter_unpack('<2I', d[16 + 0x10000 + 512 * 32:][:8 * count])
    e = dict.fromkeys('draws clears blits copies inlines reports unknown lost bad_shaders by_cpu'.split(), 0); parts = pixels = False; back = []
    for m, x in cmd:
        r[m] = x; now = 0xA400 <= m < 0xC000; e['inlines'] += now and not pixels; pixels = now
        if m == 0x1808: e['draws'] += x == 0 and parts; parts = False
        elif m in (0x1814, 0x1824, 0x1818, 0x180C, 0x1810): parts = True
        elif m == 0x1D94: e['clears'] += x & 0xF3 != 0
        elif m == 0x1800: e['reports'] += 1
        elif m == 0x2328: e['copies'] += 1
        elif m == 0xC40C:
            e['blits'] += 1
            if r[0x6188] == 0xFEED0001: o, z, p = r[0xC310], r[0xC314], r[0x6304] >> 16; back += [(a := r[0x630C] + ((o >> 16) + y) * p + (o & 0xFFFF) * 4, a + (z & 0xFFFF) * 4) for y in range(z >> 16)]
    total = end = 0
    for a, b in sorted(back): total += max(0, b - max(a, end)); end = max(end, b)
    e['written_back'] = total; return e
def replay(n, scale):
    code, t = run(O / 'replay.exe', ['--check', '--quiet', '--scale', scale, '--shaders', O / 'store', f'{CAP}/frame{n:05d}.tmxf']); got = {k: float(v) for k, v in re.findall(r'(\w+) (\d+(?:\.\d+)?)', ' '.join(l for l in t.split('\n') if l.startswith('frame')))}
    wrong = [f'{k} {got.get(k)} instead of {v}' for k, v in expected(n).items() if got.get(k) != v] + [l[:300] for l in t.split('\n') if re.search('VALIDATION|does not compile|unknown method', l)]
    return code or bool(wrong), '; '.join(wrong[:3]) or ' '.join(f'{k} {got.get(k, -1):.0f}' for k in ('draws', 'clears', 'passes', 'pipelines', 'binds', 'waits', 'written_back')) + (' ' + t[-300:] if code else '')
def png(name):                                                        # what the renderer wrote, read with python's own zlib
    d = open(f'{name}.png', 'rb').read(); i = 8; z = b''; w = h = 0
    while i < len(d):
        size, = struct.unpack_from('>I', d, i); kind = d[i + 4:i + 8]; b = d[i + 8:i + 8 + size]; crc, = struct.unpack_from('>I', d, i + 8 + size); i += 12 + size
        if zlib.crc32(kind + b) != crc: return 1, 'a wrong checksum'
        if kind == b'IHDR': w, h = struct.unpack_from('>II', b)
        if kind == b'IDAT': z += b
    r = zlib.decompress(z); k = w * 3 + 1; same = b''.join(r[y * k + 1:(y + 1) * k] for y in range(h)) == open(f'{name}.raw', 'rb').read(); return not same, f'{w}x{h} ' + ('right' if same else 'other pixels')
def fixed(exe, scale, name): r = run(exe, ['fixed', scale], {'TEST_PNG': str(name).replace('\\', '/')}); return r if r[0] else (lambda p: (p[0], r[1].strip() + ', png ' + p[1]))(png(name))

def jobs(names):
    x = lambda n, *a, **k: (n, ' '.join(map(str, a)), lambda: run(O / f'{n}.exe', a, k)); s = Path(CAP); shaders = f'{CAP}/shaders'
    frames = sorted(s.glob('frame*.tmxf')); all_ = {
        'shader': [x('shader', '.', '--all'), *([x('shader', '.', '--mutations')] if MAY_HANG else []), x('shader', '.', '--all', '--seed', 3), x('shader', '.', '--general')],
        'replay': [('replay', f'frame {n} scale {z}', lambda n=n, z=z: replay(n, z)) for n in FRAMES for z in ((1, 2) if n in (1300, 2200) else (1,))],
        'surfaces': [x('surfaces', 'random', seed, 1200, scale) for seed, scale in ((201, 1), (211, 1.5), (221, 2), (231, 3), (203, 1), (222, 2), (251, '2.6875x2'), (252, '4x2'), (253, '1.3x1.1'), (254, '3x2.2222223'))] + [x('surfaces', 'random', seed, 2500, 1, RESIZE='1') for seed in (261, 262, 263)] + [x('surfaces', 'random', seed, n, scale, TMX_MIRROR='1', **e) for seed, n, scale, e in ((202, 1200, 1, {}), (206, 1200, 1, {}), (210, 1200, 1.5, {}), (211, 1200, 1.5, {}), (222, 1200, 2, {}), (231, 1200, 3, {}), (254, 1200, '3x2.2222223', {}), (263, 2500, 1, dict(RESIZE='1')), (270, 2500, 1, dict(RESIZE='1')))] + [('surfaces', f'fixed {z}', lambda z=z: fixed(O / 'surfaces.exe', z, O / f'png{z}')) for z in (1, 1.5, 2)] + [x('surfaces', 'unwatched', 1)] + [x('surfaces', 'scene', z) for z in (0.25, 0.5, 0.75, 1)] + [x('surfaces', 'sync'), x('surfaces', 'random', 241, 1200, 1, TMX_DEPTH32='1')],
        'holes': [x('holes')], 'edges': [x('edges'), x('edges', 2)], 'mirror': [x('mirror', i) for i in (1, 2, 3)], 'relay': [x('relay')], 'bare': [x('bare')], 'speed': [x('speed', shaders)], 'direct': [x('direct')], 'lost': [x('lost')], 'gone': [x('gone', n) for n in range(1, 12)],
        'window': [x('window', 1), x('window', 2)], 'present': [x('present')], 'even': [x('even'), x('even', TMX_RELAY='1', TMX_RELAY_SHOW='1'), x('even', TMX_RELAY='1', TMX_RELAY_SHOW='1', TMX_SHOW_QUEUE='0'), x('even', TMX_SYNC_APART='0')], 'refuse': [x('refuse')], 'steps': [x('steps')], 'keys': [x('keys', shaders, O / 'keys_store')], 'check': [x('check', shaders, O / 'glsl', *frames)], 'rsx': [x('rsx')],
        'decode': [x('decode', 'hand')] + [x('decode', k, i, c) for i in (1, 2) for k, c in (('random', 2000), ('fuzz', 1500))] + [x('decode', 'frame', f) for f in frames]}
    return [j for n in all_ if n in names for j in all_[n]]
def main(names):
    at = time.time(); names = names or list(PROGRAMS); build(names); built = time.time(); shutil.rmtree(O / 'keys_store', ignore_errors=True)
    def one(j): t = time.time(); code, text = j[2](); return j, code, text, time.time() - t
    bad = 0
    with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS') or 6)) as p:
        for (n, what, _), code, text, took in p.map(one, jobs(names)):
            lines = [l for l in text.strip().split('\n') if l.strip()] or ['']; bad += bool(code); print(f"{'FAILED' if code else 'ok    '} {n:8} {what.strip()[:46]:46} {took:5.1f} s  {lines[-1][:170]}" + (f'\n         exit {code}: ' + '\n         '.join(l[:300] for l in ([l for l in lines if 'WRONG' in l] or lines)[:6]) if code else ''), flush=True)
    print(f'{bad} failed; built in {built - at:.0f} s, ran {time.time() - built:.0f} s'); return bad

# ---- planted mistakes
def mutate(which, first=0, last=10 ** 9):
    todo = []; missed = 0
    for w in which: todo += [(w, i, *m) for i, m in enumerate(ast.literal_eval((T / f'{w}.mutants.py').read_text(encoding='utf8')))][first:last]
    build([n for n in ('even', 'decode', 'surfaces', 'window', 'present', 'refuse', 'holes', 'steps', 'keys', 'rsx', 'mirror', 'relay', 'speed', 'direct', 'replay') if n in which or n in ('mirror', 'relay') and 'rsx' in which or 'speed' in which and n in ('speed', 'direct', 'rsx', 'surfaces', 'holes', 'replay') or n in ('window', 'present', 'refuse', 'holes') and 'surfaces' in which or n in ('steps', 'keys') and 'shaders' in which])
    for n in {t.split()[0] for m in todo for t in m[5].split(' | ')} & ({'rsx', 'direct', 'speed'} if 'speed' in which else {'rsx'}):
        code, text = run(O / f'{n}.exe', [f'{CAP}/shaders'] if n == 'speed' else [], limit=100)
        if code: print(f'{n} fails without any mistake, so nothing can be said: {text[-300:]}'); return 1
    def one(m):
        w, i, file, a, b, tests = m; d = (O / 'm' / f'{w}{i}').resolve(); shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); text = (SRC / file).read_text(encoding='utf8')
        if a not in text: return m, 'NOT PLANTED: the text is not there'
        if file.startswith('shaders/'): shutil.copytree(K / 'runtime/src/shaders', d / 'shaders'); (d / file).write_text(text.replace(a, b, 1), encoding='utf8'); subprocess.run([sys.executable, '-I', str(SRC / 'shaders/make.py'), str(d / 'shaders'), str(d / 'surfaces_shaders.h')], check=True, stdout=subprocess.DEVNULL); shutil.copy(SRC / 'surfaces.cpp', d); file = 'surfaces.cpp'
        else: (d / file).write_text(text.replace(a, b) if w in ('shaders', 'rsx') else text.replace(a, b, 1), encoding='utf8')
        stem = Path(file).stem; done = {}; got = None
        for t in tests.split(' | '):
            n, *args = t.split(); n = 'surfaces' if n == 'png' else n
            if n not in done:                                        # only what the mistake is in is compiled again
                if n in ('window', 'present', 'refuse', 'keys', 'even'): own = 'even_rate' if file == 'rate.cpp' else f'{PROGRAMS[n][0][0]}'; e = cc(T / f'{own}.cpp', d / f'{own}.obj', d); objs = [d / f'{own}.obj' if o.name == f't_{own}.obj' else o for o in objects(n)]
                else: e = 0 if (d / f'{stem}.obj').exists() else cc(d / file, d / f'{stem}.obj'); objs = [d / f'{stem}.obj' if o.name == f'{stem}.obj' else o for o in objects(n)]
                e = e or link(d / f'{n}.exe', objs)
                if e: return m, 'DOES NOT BUILD ' + e[:300]
                done[n] = 1
            exe = d / f'{n}.exe'; runs = {'decode': [['hand'], ['random', 1, 1500], ['random', 2, 1500], ['fuzz', 1, 600], ['frame', f'{CAP}/frame01600.tmxf']], 'surfaces': [args] if args else [['random', 4, 1500, 1], ['random', 9, 1500, 1], ['fixed', 1], ['random', 21, 1500, 2], ['random', 32, 1500, 1.5], ['fixed', 2], ['random', 6, 1500, 1], ['random', 23, 1500, 2]], 'holes': [[]], 'speed': [[f'{CAP}/shaders']], 'window': [[1]], 'keys': [[f'{CAP}/shaders', d / 'store']]}.get(n, [[]])
            for r in runs:
                code, text = fixed(exe, r[1], d / 'png') if r[0:1] == ['fixed'] else run(exe, r, limit=100)
                if code: got = f'{n} ' + ' '.join(map(str, r[:3])) + ': ' + next((l.strip() for l in text.split('\n') if re.search('WRONG|FAILED|VALID|wrong|instead', l)), text.strip()[:100] or f'stopped with {code & 0xFFFFFFFF:X}')[:120]; break
            if got: break
        shutil.rmtree(d, ignore_errors=True); return m, got
    with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS') or 6)) as p:
        for m, got in p.map(one, todo):
            ok = got is not None and not got.startswith(('NOT PLANTED', 'DOES NOT BUILD')); missed += not ok
            if not ok or '-v' in sys.argv: print(m[0], m[1], m[3][:80].replace('\n', ' '), '=>', m[4][:60].replace('\n', ' '), '|', got or 'NOT NOTICED', flush=True)
    print(f'{len(todo) - missed} of {len(todo)} planted mistakes noticed'); return missed
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '-v']
    if a[:1] == ['--mutate']: names = [x for x in a[1:] if not x.isdigit()] or ['decode', 'rsx']
    if a[:1] == ['--mutate'] and not MAY_HANG and {'surfaces', 'shaders', 'speed'} & set(names): sys.exit('surfaces, shaders and speed: planted mistakes run on the real graphics card, which can reset it; TMX_MAY_HANG=1 allows it, only if a frozen PC does not matter')
    if a[:1] == ['--mutate']: sys.exit(mutate(names, *[int(x) for x in a[1:] if x.isdigit()]) != 0)
    if [x for x in a if x not in PROGRAMS]: sys.exit(__doc__)
    need = {'rsx': SRC / 'post_game.h', 'surfaces': SRC / 'post_game.h', **{n: Path(CAP) / 'shaders' for n in ('shader', 'keys', 'check', 'speed')}, 'replay': Path(CAP) / f'frame{FRAMES[0]:05d}.tmxf'}      # what only a real game has: its picture effects, recorded pictures
    if not a and (out := [n for n in PROGRAMS if n in need and not need[n].exists()]): print('not tried, they need the picture effects or the recorded pictures of a real game:', *out); a = [n for n in PROGRAMS if n not in out]
    sys.exit(main(a) != 0)
