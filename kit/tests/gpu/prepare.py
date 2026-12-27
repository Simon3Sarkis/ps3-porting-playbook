"""Tests of the shader step (programs.cpp, pipes.cpp, the list of pipelines and the general form in shaders.cpp): python ../kit/tests/gpu/prepare.py [NAME ...]      builds (6 jobs) and runs; needs game/, exe/ and build/capture. No window
   python ../kit/tests/gpu/prepare.py --mutate [FIRST LAST]     plants the mistakes at the end of this file, one at a time, in a copy; every one has to be noticed
unpack: inflate against Python's zlib, also damaged pieces    archives: made up archives (programs across blocks, stored blocks, damage)    older: programs with the head of the first years (no graphics card)    programs: the game's own files against a second reader    list: a store with the list's pipelines leaves nothing to a draw
general: the recorded frames out of general parts look like the exact ones    learn: without the list nothing waits either, and the second time nothing is new
states: any registers, written as a state of the list, lead back to the same shaders    clean: general shaders do not depend on what a thread did before    step: the step as a program: killed, stopped with Ctrl+C, repeated (no new file), in a folder that cannot be written    forms: shader_test with the general form of all programs"""
import os, re, shutil, struct, subprocess, sys, tempfile, time, zlib, random
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where; K = where.enter(); SRC = where.sources(K); T = Path(os.environ.get('TMX_TESTS', K / 'tests/gpu')); HERE = Path(__file__).resolve().parent; O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/prepare')).resolve()
GAME = ' game_file game_text upscale moves mirror relay'                                          # what stands in game.txt; surfaces.cpp asks for the title
CL = where.CLANG_CL; MSYS = str(where.SHADER_TOOLS); CAP = Path('build/capture')
ENV = dict(os.environ, TMX_SHADERC=MSYS + '/libshaderc_shared.dll', TMX_GPU='RTX', __GL_SHADER_DISK_CACHE_PATH=str(O / 'driver'))      # never the driver's own store
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -w'.split() + [f'-I{K}/runtime/include', f'-I{K}/third_party', '-Ibuild/made']
EXES = {'programs_test': (HERE / 'programs_test.cpp', 'programs shaders vk state pipes rsx surfaces direct shelf decode' + GAME), 'replay': (T / 'replay.cpp', 'rsx surfaces direct shelf shaders decode vk state pipes programs' + GAME), 'shader_test': (T / 'shader_test.cpp', 'shaders vk state'), 'step_test': (HERE / 'step_test.cpp', 'prepare programs shaders vk state pipes rsx surfaces direct shelf decode' + GAME)}
def build(src=SRC, out=O):
    out.mkdir(parents=True, exist_ok=True); (O / 'driver').mkdir(parents=True, exist_ok=True); heads = max(p.stat().st_mtime for p in [*src.glob('*.h'), *src.glob('*.inc'), *T.glob('*.h')]); jobs = {out / f't_{n}.obj': m for n, (m, _) in EXES.items()}; jobs[out / 't_reference.obj'] = T / 'reference.cpp'; jobs.update({out / f'{s}.obj': Path('build/made/game_text.cpp') if s == 'game_text' else src / f'{s}.cpp' for _, l in EXES.values() for s in l.split()})
    def cc(j): r = subprocess.run([CL, *FLAGS, *src.includes, *([] if src is SRC else SRC.includes), '-I.', f'-I{T}', '-c', str(j[1]), f'-Fo{j[0]}'], capture_output=True, text=True, errors='replace'); return r.returncode and r.stdout + r.stderr
    todo = [(o, s) for o, s in jobs.items() if not o.exists() or o.stat().st_mtime < max(heads, s.stat().st_mtime)]
    with ThreadPoolExecutor(6) as p: bad = [e for e in p.map(cc, todo) if e]
    if bad: return bad[0][:3000]
    for n, (m, l) in EXES.items():
        r = subprocess.run([CL, '-nologo', *[str(out / f'{o}.obj') for o in ['t_' + n, *l.split(), *(['t_reference'] if n == 'shader_test' else [])]], f'-Fe{out / n}.exe', '-link', '-STACK:16777216', 'user32.lib', 'gdi32.lib', 'shell32.lib'], capture_output=True, text=True, errors='replace')
        if r.returncode: return (r.stdout + r.stderr)[-3000:]
def run(out, exe, *args, limit=150, **env):
    try: r = subprocess.run([str(out / f'{exe}.exe'), *map(str, args)], capture_output=True, env={**ENV, **env}, timeout=limit); return r.returncode, (r.stdout + r.stderr).decode('latin1')
    except subprocess.TimeoutExpired: return 77, 'not done in time'
class Wrong(Exception): pass
def need(ok, why):
    if not ok: raise Wrong(why)
# ---- archives, by other code
def names_of(blob): return blob.decode('latin1').split('\n')
def read(path, want):                                                 # PSARC with Python's zlib
    f = open(path, 'rb'); h = f.read(32); toc, row, n, block = struct.unpack_from('>4I', h, 12); t = f.read(toc - 32); sizes = struct.unpack(f'>{(len(t) - n * row) // 2}H', t[n * row:]); rows = [(int.from_bytes(t[i * row + 16:i * row + 20], 'big'), int.from_bytes(t[i * row + 20:i * row + 25], 'big'), int.from_bytes(t[i * row + 25:i * row + 30], 'big')) for i in range(n)]
    def one(k, size, at):
        f.seek(at); r = b''
        while len(r) < size: full = min(block, size - len(r)); z = sizes[k] or block; d = f.read(z if z != block or full == block else full); r += d if len(d) == full else zlib.decompress(d); k += 1
        return r
    names = names_of(one(*rows[0])); return [(names[i - 1], one(*rows[i])) for i in range(1, n) if want(names[i - 1])]
def write(path, files, stored=(), harm=None):                         # a made up archive
    names = '\n'.join(n for n, _ in files).encode(); blobs = [names] + [d for _, d in files]; sizes = []; rows = []; body = b''; toc = 32 + 30 * len(blobs) + 2 * sum((len(b) + 0xFFFF) // 0x10000 for b in blobs)
    for i, b in enumerate(blobs):
        rows.append(hashlib(names if not i else files[i - 1][0].encode()) + struct.pack('>I', len(sizes)) + len(b).to_bytes(5, 'big') + (toc + len(body)).to_bytes(5, 'big'))
        for k in range(0, len(b), 0x10000):
            p = b[k:k + 0x10000]; z = zlib.compress(p, 9)
            if i in stored or len(z) >= len(p): z = p
            if harm == (i, k // 0x10000): z = z[:len(z) // 2] + bytes([z[len(z) // 2] ^ 0x55]) + z[len(z) // 2 + 1:]
            sizes.append(len(z) & 0xFFFF); body += z
    Path(path).write_bytes(b'PSAR' + struct.pack('>HH4s5I', 1, 4, b'zlib', toc, 30, len(blobs), 0x10000, 0) + b''.join(rows) + struct.pack(f'>{len(sizes)}H', *sizes) + body)
def hashlib(b): import hashlib as h; return h.md5(b).digest()
def programs(d):                                                      # those in a piece of memory
    r = []; at = d.find(b'CGB\0')
    while at >= 0:
        n = int.from_bytes(d[at + 8:at + 10], 'big')
        if d[at + 4:at + 8] == bytes(4) and d[at + 10:at + 11] in (b'\0', b'\1') and d[at + 11:at + 12] == b'\3' and n and n % 16 == 0 and at + 32 + n <= len(d): r.append((d[at + 10], d[at:at + 32], d[at + 32:at + 32 + n]))
        at = d.find(b'CGB\0', at + 4)
    for m in re.finditer(rb'\x00\x00\x1b[\x5b\x5c]', d):                    # the head of the first years, as the kit keeps it
        at = m.start(); k = d[at + 3] - 0x5B; w = struct.unpack_from('>8I', d, at) if at + 32 <= len(d) else (0,) * 8; part, n, text = w[5:]
        if w[2] > 1 << 18 or not n or n % 16 or n > (8192, 16384)[k] or not 32 <= part <= w[2] - 24 or not 32 <= text <= w[2] - n or at + max(text + n, part + 24) > len(d) or struct.unpack_from('>I', d, at + part)[0] * 16 != n: continue
        t = d[at + text:at + text + n]; q = d[at + part:at + part + 24]
        if k or [i for i in range(0, n, 16) if t[i + 15] & 1] == [n - 16]: r.append((k, b'CGB\0' + bytes(4) + struct.pack('>HBB', n, k, 0) + (q[4:8] + bytes(8) + bytes([q[18], 0, 4, (0 if q[19] else 0x40) | (0xE if q[20] else 0) | (0x80 if q[21] else 0)]) if k else bytes(16)) + bytes(4), t))
    return r
def fnv(b):
    h = 1469598103934665603
    for x in b: h = (h ^ x) * 1099511628211 & (1 << 64) - 1
    return h
def cgb(kind, n, seed):
    x = random.Random(seed); t = bytearray(x.randbytes(n))
    if kind == 0:
        for i in range(15, n, 16): t[i] = t[i] & 0xFE | (i + 1 == n)
    return b'CGB\0' + bytes(4) + struct.pack('>HBB', n, kind, 3) + x.randbytes(20) + bytes(t)
def older(kind, n, seed, parameters=3, registers=5, half=0, depth=0, drops=0, inputs=0xC02F, part_first=True, count_at=None, **wrong):       # the head of the first years. wrong: one number of the head
    t = cgb(kind, n, seed)[32:]; rest = bytes(48 * parameters); below = struct.pack('>IIIHHHBBBB', n // 16 if count_at is None else count_at, inputs, 0, 1, 1, 0, registers, half, depth, drops) + bytes(6) if kind else struct.pack('>6I', n // 16, 0, registers, 9, inputs, 0)
    below += bytes(-len(below) % 16); at = 32 + len(rest); part, text = (at, at + len(below)) if part_first else (at + n, at); h = dict(profile=0x1B5B + kind, revision=6, all=at + len(below) + n, count=parameters, rows=32, part=part, size=n, text=text); h.update(wrong)
    return struct.pack('>8I', *h.values()) + rest + (below + t if part_first else t + below)
# ---- the tests
def t_unpack(out):
    x = random.Random(5); f = open(out / 'pieces.bin', 'wb')
    for i in range(700):
        n = x.choice([1, 2, 7, 100, 5000, 65536, 65536, x.randrange(1, 65537)]); kind = i % 5; d = x.randbytes(n) if kind == 0 else bytes(x.choices(b'abcdefgh \n', k=n)) if kind == 1 else (x.randbytes(x.randrange(1, 300)) * (n // 1 + 1))[:n] if kind == 2 else bytes(n) if kind == 3 else b''.join(struct.pack('>f', x.random()) for _ in range(n // 4 + 1))[:n]
        z = zlib.compressobj(x.choice([0, 1, 6, 9]), zlib.DEFLATED, 15, 9, x.choice([zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE])); d1 = z.compress(d) + z.flush(); good = 1
        if i % 7 == 6: d1 = bytearray(d1); d1[x.randrange(len(d1))] ^= 1 << x.randrange(8); d1 = bytes(d1); good = 0
        elif i % 7 == 5: d1 = d1[:x.randrange(len(d1))]; good = 0
        f.write(struct.pack('<3I', len(d1), n, good) + d1 + d)
    f.close(); code, t = run(out, 'programs_test', '--inflate', out / 'pieces.bin'); need(not code, t[-600:]); return t.strip()
def t_archives(out):
    d = out / 'made_up'; shutil.rmtree(d, ignore_errors=True); (d / 'inside').mkdir(parents=True); x = random.Random(9); want = set(); blob = b''; seed = 0
    for at in range(65536, 600000, 65536):                            # programs across every border between blocks, at all distances
        seed += 1; c = cgb(seed & 1, 16 * x.randrange(2, 400), seed); blob += x.randbytes(at - x.randrange(1, len(c)) - len(blob)) if at > len(blob) + len(c) else b''; blob += c
    want |= {('vertex fragment'.split()[k], len(b), fnv(b)) for k, _, b in programs(blob)}; need(len(want) >= 8, 'the test itself'); other = b'xx' + cgb(1, 160, 77) + b'CGB\0' + bytes(40) + cgb(0, 320, 78); hidden = cgb(1, 480, 79); own = cgb(0, 640, 80); last = cgb(1, 16 * 1000, 81)
    write(d / 'a.psarc', [('one.ngp', blob), ('two.vram', hidden)]); write(d / 'inside/b.PSARC', [('levels/x.NGP', other), ('empty.ngp', b''), ('three.ngp', last)], stored=(1,)); write(d / 'c.psarc', [('bad.ngp', bytes(x.choices(b'abc', k=70000)) + cgb(1, 96, 90) + bytes(x.choices(b'abc', k=70000)))], harm=(1, 0)); (d / 'd.psarc').write_bytes(b'nonsense' * 20); (d / 'own.elf').write_bytes(b'\x7fELF' + own)
    for k in (cgb(1, 160, 77), cgb(0, 320, 78), last, own, cgb(1, 96, 90)): want.add(('vertex fragment'.split()[k[10]], len(k) - 32, fnv(k[32:])))
    code, t = run(out, 'programs_test', '--folder', d / 'own.elf', d); got = {(a, int(b), int(c, 16)) for a, b, c in re.findall(r'^(vertex|fragment) (\d+) (\w+)', t, re.M)}; trouble = re.findall(r'^trouble (.*)', t, re.M)
    need(not code and got == want, f'{len(got)} found, {len(want)} are there, {len(got ^ want)} differ'); need(len(trouble) == 2 and 'bad.ngp' in ' '.join(trouble) and 'd.psarc' in ' '.join(trouble), f'troubles: {trouble}'); return f'{len(got)} programs, 2 damaged archives told'
def t_older(out):                                                     # heads that begin with a profile, among newer ones and things that only look like one
    d = out / 'older'; shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); x = random.Random(4); junk = lambda n: bytes(x.choices(b'\x00\x1b\x5b\x5cCGB', k=n)); want = set(); blob = b'\x1b\x5b\x1b'
    rows = [(older(0, 320, 1), 'vertex', 0, 0), (older(1, 480, 2), 'fragment', 0xC02F, 0x05000440), (older(1, 16 * 1024, 3, 90, 48, 1), 'fragment', 0xC02F, 0x30000400), (older(1, 160, 4, 0, 2, 0, 1, inputs=0x4010), 'fragment', 0x4010, 0x0200044E), (older(1, 176, 5, 1, 2, 0, 0, 1), 'fragment', 0xC02F, 0x020004C0), (older(1, 192, 6, 2, 3, 1, 1, 1, part_first=False), 'fragment', 0xC02F, 0x0300048E), (older(0, 16 * 512, 7, 200), 'vertex', 0, 0)]
    b = bytearray(rows[1][0]); k = len(b) - 400; b[k:k + 128] = cgb(1, 96, 30); rows[1] = (bytes(b), *rows[1][1:])                     # its text holds what looks like a program of its own
    for i, (b, kind, inputs, control) in enumerate(rows): t = struct.unpack_from('>I', b, 28)[0]; n = struct.unpack_from('>I', b, 24)[0]; want.add((kind, n, fnv(b[t:t + n]), inputs, control)); blob += b + (junk(300) if i % 2 else b'')
    c = cgb(0, 640, 8); blob += c; want.add(('vertex', 640, fnv(c[32:]), int.from_bytes(c[12:16], 'big'), int.from_bytes(c[24:28], 'big')))
    for w in (dict(all=1 << 20), dict(all=100), dict(all=300), dict(part=16), dict(part=1 << 30), dict(size=64), dict(text=0), dict(text=0xFFFFFFF0), dict(text=1 << 20)): blob += older(1, 256, 20, **w) + bytes(64)
    for b in (older(0, 256, 23, profile=0x1B5A), older(1, 16 * 1025, 24), older(0, 16 * 513, 25), older(1, 256, 26, count_at=0, size=0), older(1, 256, 27, count_at=1, size=24)): blob += b + bytes(64)      # each has one thing wrong only
    b = bytearray(older(0, 256, 21)); b[-1] &= 0xFE; blob += bytes(b) + bytes(64)      # no last instruction
    got = []
    for tail in (older(1, 256, 22)[:-1], older(1, 256, 28, part_first=False)[:-20], b'\0\0\x1b'):      # what the file ends with: a text without its last byte; half of the part below; the beginning of a head
        (d / 'own.elf').write_bytes(blob + tail); code, t = run(out, 'programs_test', '--folder', d / 'own.elf', d); need(not code, t[-300:]); got += [(a, int(b), int(c, 16), int(e, 16), int(f, 16)) for a, b, c, e, f in re.findall(r'^(vertex|fragment) (\d+) (\w+) (\w+) (\w+)', t, re.M)]
    need(set(got) == want and len(got) == 3 * len(want), f'{len(got)} found, three times {len(want)} are there; not found {[w for w in want if w not in got]}, wrong {[g for g in got if g not in want]}'); return f'{len(want)} programs, 15 that only look like one, 3 ends of the file'
def second_look(p): return [(k, h, b) for n, d in read(p, lambda n: n.lower().endswith('.ngp')) for k, h, b in programs(d)]
def t_programs(out):
    store = out / 'store_list'; code, t = run(out, 'programs_test', 'exe/game/EBOOT.elf', 'game', out / 'found.bin', store); need(not code, t[-900:]); d = (out / 'found.bin').read_bytes(); got = set(); at = 0
    while at < len(d): n, = struct.unpack_from('<I', d, at); got.add((d[at + 4 + 10], d[at + 4:at + 36], d[at + 36:at + 36 + n])); at += 36 + n
    with ThreadPoolExecutor(6) as p: want = {x for l in p.map(second_look, Path('game').rglob('*.psarc')) for x in l}
    want |= set(programs(Path('exe/game/EBOOT.elf').read_bytes())); need(got == want, f'{len(got)} programs, the second reader has {len(want)}, {len(got ^ want)} differ'); return t.split('\n')[0] + '; the second reader agrees'
def numbers(t): m = re.search(r'(\d+) pipelines were made while a draw waited, (\d+) joined .*? (\d+) of them replaced; (\d+) programs translated for draws, (\d+) states learned', t); return m and tuple(map(int, m.groups()))
def frame(out, n, name, store, **env):
    p = out / name; p.mkdir(exist_ok=True); code, t = run(out, 'replay', '--passes', '--out', p, '--shaders', store, CAP / f'frame{n:05d}.tmxf', **env); need(not code and numbers(t), f'frame {n} {name}: ' + t[-700:]); need(re.search(r' lost 0 .* bad_shaders 0', t), 'draws are lost: ' + t[-500:]); return numbers(t), t
def alike(out, n, a, b, most):
    worst = 0; count = 0
    for p in sorted((out / a).glob(f'frame{n:05d}*.png')):
        q = out / b / p.name; need(q.exists(), f'{q} is not there'); d = np.abs(np.asarray(Image.open(p)).astype(int) - np.asarray(Image.open(q)).astype(int)).max(axis=2); worst = max(worst, int((d > 0).sum())); count += 1; need((d > 0).sum() <= most, f'{p.name}: {int((d > 0).sum())} pixels differ between {a} and {b}, the largest by {int(d.max())}')
    need(count, 'no pictures'); return worst
FRAMES = (600, 2900)
def t_list(out):
    store = out / 'store_list'; r = []
    for n in FRAMES: x, t = frame(out, n, 'list', store, TMX_PIPES_WAIT='1'); need(x == (0, 0, 0, 0, 0), f'frame {n}: made at a draw, joined, replaced, translated, learned: {x}'); r.append(re.search(r'(\d+ of \d+) pipelines and general', t)[1])
    look = lambda s: run(out, 'programs_test', '--ready', s)[1].strip().split('\n')[-1].strip(); need(look(store) == 'the step is done', 'done, but not known: ' + look(store)); other = out / 'store_other'
    for name, at in (('ready', 40 + 12), ('ready', 40 + 36), ('programs', 60), ('ready', None), ('pipelines', None)):                 # another driver, another translator, damage, not there
        shutil.rmtree(other, ignore_errors=True); other.mkdir(); [shutil.copy2(store / x, other / x) for x in ('ready', 'programs', 'pipelines')]; b = bytearray((other / name).read_bytes()); (other / name).unlink() if at is None else (b.__setitem__(at, b[at] ^ 1), (other / name).write_bytes(b)); need(look(other) == 'the step is needed', f'{name} changed at {at}, and nobody noticed')
    for n in FRAMES: x, t = frame(out, n, 'plain', out / 'store_plain', TMX_PIPES='plain'); need(x[0] > 20 and x[1] == 0, f'plain: {x}'); alike(out, n, 'plain', 'list', 0)
    return f'{r[-1]} ready, nothing left to the draws, the same pictures as without the step'
def t_general(out):
    worst = 0
    for n in FRAMES: frame(out, n, 'plain', out / 'store_plain', TMX_PIPES='plain'); x, t = frame(out, n, 'general', out / 'store_list', TMX_PIPES='general'); need(x[0] < 3 and x[1] > 20 and x[2] == 0, f'{x}'); worst = max(worst, alike(out, n, 'plain', 'general', 250))
    return f'at most {worst} of 901,120 pixels differ from the exact shaders'
def t_learn(out):
    store = out / 'store_learn'; shutil.rmtree(store, ignore_errors=True); shutil.copytree(out / 'store_list', store); (store / 'learned').unlink(missing_ok=True); x, t = frame(out, 2900, 'learn', store, TMX_PIPES='unlisted', TMX_PIPES_WAIT='1'); need(x[0] < 3 and x[1] > 30 and x[2] > 0 and x[4] >= x[1], f'the first time: {x}'); y, t = frame(out, 2900, 'learnt', store, TMX_PIPES='unlisted', TMX_PIPES_WAIT='1'); need(y == (0, 0, 0, 0, 0), f'the second time: {y}'); return f'{x[1]} pipelines out of general parts, {x[4]} states learned, the second time nothing new'
def t_states(out): code, t = run(out, 'programs_test', '--states', out / 'store_list'); need(not code, t[-500:]); return t.strip()
def t_clean(out): code, t = run(out, 'programs_test', '--clean', out / 'store_list'); need(not code, t[-500:]); return t.strip()
def step(out, store, *more, sign=None, after=0.0, limit=120):         # the step as its own program, in a console nobody sees. sign: what is done to it `after` seconds behind the first saved pipelines; returns exit code, text
    e = {**ENV, 'TMX_SHADER_STORE': str(store), 'TMX_SOUND': '0', 'TMX_WINDOW': '0'}; e.pop('TMX_SHADER_PROGRESS', None); a = [str(out / 'step_test.exe'), *(more or ['--build_shaders=true'])]
    if sign != 'ctrl+c':
        p = subprocess.Popen(a, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=e, creationflags=subprocess.CREATE_NO_WINDOW)
        if sign:
            t = time.time()
            while not (Path(store) / 'pipelines').exists() and p.poll() is None and time.time() - t < 60: time.sleep(0.02)
            time.sleep(after); sign(p)
        o = p.communicate(timeout=limit)[0].decode('latin1'); return p.returncode, o
    # Ctrl+C goes to everybody in a console: one of its own, with a small program that does not listen to it
    code = 'import ctypes, subprocess, sys, time; k = ctypes.windll.kernel32; k.SetConsoleCtrlHandler(None, False); p = subprocess.Popen(sys.argv[2:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT); k.SetConsoleCtrlHandler(None, True); l = p.stdout.readline()\nwhile l and b" compiled" not in l: l = p.stdout.readline()\ntime.sleep(float(sys.argv[1])); t = time.time(); k.GenerateConsoleCtrlEvent(0, 0); o = p.communicate(timeout=60)[0]; print(p.returncode, round(time.time() - t, 2)); print(o.decode("latin1"))'
    r = subprocess.run([sys.executable, '-c', code, str(after), *a], capture_output=True, text=True, env=e, creationflags=subprocess.CREATE_NO_WINDOW, timeout=limit); need(r.stdout, r.stderr[-500:]); head, o = r.stdout.split('\n', 1); return int(head.split()[0]), f'after {head.split()[1]} s\n' + o
def driver(name):                                                     # an empty driver store for every one of them, else nothing takes any time
    d = O / 'drivers' / name; shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); return str(d)
def t_step(out):
    keep = ENV['__GL_SHADER_DISK_CACHE_PATH']; told = []; files = lambda s: {p.name for p in Path(s).iterdir()}
    try:
        s = out / 'store_step'; shutil.rmtree(s, ignore_errors=True); ENV['__GL_SHADER_DISK_CACHE_PATH'] = driver('a'); need(step(out, s, '--check_shaders=true')[0] == 3, 'an empty store is not noticed')
        code, t = step(out, s, sign=lambda p: p.kill(), after=0.05); had = (s / 'pipelines').stat().st_size; need(had > 100000 and not (s / 'ready').exists(), f'killed: {had} bytes of pipelines, ready {(s / "ready").exists()}'); told.append(f'killed right after the first file: {had / 1048576:.1f} MB of pipelines kept')
        (s / 'left.1_1.part').write_bytes(b'x' * 100); ENV['__GL_SHADER_DISK_CACHE_PATH'] = driver('b'); code, t = step(out, s, sign='ctrl+c', after=0.3); need(code == 2 and 'Stopped' in t and not (s / 'ready').exists(), f'Ctrl+C: {code}, {t[-300:]}'); more = (s / 'pipelines').stat().st_size; need(more > had, f'Ctrl+C lost pipelines: {had} -> {more}'); told.append(f'Ctrl+C: 2 {t.splitlines()[0]}, {more / 1048576:.1f} MB')
        code, t = step(out, s); need(code == 0 and 'Ready' in t, f'the step: {code}, {t[-300:]}'); need(step(out, s, '--check_shaders=true')[0] == 0, 'done, but not known'); a = files(s); need(not [x for x in a if x.endswith('.part')], 'halves of files are left')
        for i in range(2): code, t = step(out, s); b = files(s); need(code == 0 and a == b, f'again: {code}, {len(b - a)} new files')
        told.append(f'done and twice again: the same {len(a)} files'); f = out / 'store_file'; f.write_bytes(b'x'); code, t = step(out, f); need(code == 1 and 'Ready' not in t and str(f) in t.strip().split('\n')[-1], f'a store that is a file: {code}, {t[-300:]}')
        w = out / 'store_late'; shutil.rmtree(w, ignore_errors=True); w.mkdir(); (w / 'pipelines').mkdir(); code, t = step(out, w); need(code == 1 and 'Ready' not in t, f'pipelines cannot be written: {code}, {t[-300:]}'); need(step(out, w, '--check_shaders=true')[0] == 3, 'nothing written, but known as done'); told.append('nothing can be written: 1, with the folder')
    finally: ENV['__GL_SHADER_DISK_CACHE_PATH'] = keep
    return '; '.join(told)
def t_forms(out): code, t = run(out, 'shader_test', '.', '--general', '--jobs', '6', limit=110, VK_ADD_LAYER_PATH=MSYS); need(not code, t[-1500:]); return t.strip().split('\n')[-1]
TESTS = {'unpack': t_unpack, 'archives': t_archives, 'older': t_older, 'programs': t_programs, 'list': t_list, 'general': t_general, 'learn': t_learn, 'states': t_states, 'clean': t_clean, 'step': t_step, 'forms': t_forms}
def go(names, out, quiet=False):
    bad = 0
    for n in names:
        try: s = TESTS[n](out); quiet or print(f'{n:9} ok      {s}', flush=True)
        except Wrong as e: bad += 1; quiet or print(f'{n:9} WRONG   {e}', flush=True)
        if bad and quiet: return n
    return bad
MISTAKES = [
    ('pipes.cpp', '0x1FECu, 0x1FF4u, 0x220u', '0x1FECu, 0x220u', 'clean step'), ('pipes.cpp', '0x142Cu, 0x368u,', '0x142Cu,', 'clean'), ('prepare.cpp', 'bool kept = !ok || gpu::pipes_ready();', 'bool kept = true;', 'step'), ('prepare.cpp', 'if (!gpu::store_works())', 'if (false)', 'step'), ('pipes.cpp', 'std::chrono::milliseconds(700)', 'std::chrono::milliseconds(60000)', 'step'), ('pipes.cpp', 'return store_has("pipelines") && ', 'return ', 'list step'), ('prepare.cpp', 'SetConsoleCtrlHandler(stop_it, TRUE);', '', 'step'),  # file, there once, instead, the tests that should notice (in this order). Not here: the bits of 0xB40.. in modes, because what a program reads of a missing third part is undefined on the PS3 too
    ('programs.cpp', "bool last = false; !last;", "bool last = true; last; last = false", 'unpack'), ('programs.cpp', 'b.take(d < 2 ? 0 : (u32)d / 2 - 1)', 'b.take(d < 6 ? 0 : (u32)d / 2 - 1)', 'unpack'), ('programs.cpp', 'return sum == (y << 16 | x);', 'return true;', 'unpack'), ('programs.cpp', 'if (back >= n) {', 'if (back + 3 >= n) {', 'unpack'),
    ('programs.cpp', 'whole && d.size() - at < kMost) break;', 'false) break;', 'archives'), ('programs.cpp', 'if (packed != full) {', 'if (packed != full || in[0] == 0x78) {', 'archives'), ('programs.cpp', '    return all || bad(what);' if False else 'return all || bad(what);', 'return true;', 'archives'), ('programs.cpp', '!_stricmp(n.c_str() + n.size() - 4, ".ngp")', '!strcmp(n.c_str() + n.size() - 4, ".ngp")', 'archives'), ('programs.cpp', 'p[10] > 1 || p[11] != 3', 'p[10] != 1 || p[11] != 3', 'archives programs'),
    ('programs.cpp', 'if (older_head(p)) return older_program_at(p, bytes, whole, to);', '', 'older'), ('programs.cpp', 'end - o < 2 || ', '', 'older'), ('programs.cpp', '!n || n & 15 || n > (fragment ? 1024u : 512u) * 16 || part', 'part', 'older'), ('programs.cpp', '(fragment ? 1024u : 512u) * 16 || part', '1024u * 16 || part', 'older'), ('programs.cpp', 'std::max<size_t>(whole, part + 24)', 'whole', 'older'), ('programs.cpp', 'to->head[10] = fragment; ', '', 'older'), ('programs.cpp', '(p[3] == 0x5B || p[3] == 0x5C)', '(p[3] >= 0x5A && p[3] <= 0x5C)', 'older'), ('programs.cpp', '(q[19] ? 0 : 0x40)', '0x40', 'older'), ('programs.cpp', '(q[20] ? 0xE : 0)', '0', 'older'), ('programs.cpp', '(q[21] ? 0x80 : 0)', '0', 'older'), ('programs.cpp', 'if (big(q, 4) * 16 != n) return whole = 0, false;', '', 'older'), ('programs.cpp', 'n > all - text) return false;', 'false) return false;', 'older'), ('programs.cpp', 'memcpy(to->head + 12, q + 4, 4);', '', 'older'), ('programs.cpp', 'p = q + whole;', 'p = q + 32;', 'older'),
    ('pipes.cpp', 'r.kind[u] = (u8)(0x80 | ', 'r.kind[u] = (u8)(', 'learn'), ('pipes.cpp', 'set(0x1FF4, r.outputs);', '', 'learn list'), ('pipes.cpp', 'r.curve = curve_of(s);', '', 'learn'), ('pipes.cpp', '| (f >> 16 ? 0x100 : 0)', '| 0x100', 'learn'), ('pipes.cpp', '(c >> 4 & 1) << (a + 12)', '0', 'states'), ('pipes.cpp', 'set(0x142C, r.two_sided);', '', 'states'), ('pipes.cpp', 'set(0x8CC, r.fog);', '', 'states'), ('pipes.cpp', 'attributes >> i & 1) { u32 f', 'attributes >> i & 1 && i < 12) { u32 f', 'states'), ('pipes.cpp', 'set(0x304, r.alpha != 0);', '', 'learn list'),
    ('pipes.cpp', 'p->exact == Pipe::NOTHING) {', 'false) {', 'learn'), ('pipes.cpp', 'learned.push_back(r); pipe_stats', 'pipe_stats', 'learn'), ('pipes.cpp', 'set_clamp(b, p.key.clamp);', 'set_clamp(b, !p.key.clamp);', 'general'), ('pipes.cpp', 'set_polygon(b, (VkPolygonMode)p.key.polygon);', 'set_polygon(b, VK_POLYGON_MODE_LINE);', 'general'), ('pipes.cpp', 'k.topology = k.polygon = k.clamp = 0; auto', 'k.topology = k.polygon = k.clamp = 0; k.mask[0] = 15; k.blend[0] = 0; auto', 'general'),
    ('pipes.cpp', 'if (!clears) look();', '', 'list'), ('shaders.cpp', 'f.alpha_function = s(0x304) ? s(0x308) & 7 : 7;', 'f.alpha_function = 7;', 'general'), ('shaders.cpp', 'f.modes = stores_curve(s);', 'f.modes = 0;', 'general'), ('shaders.cpp', 'std::max(0, general_kind(k[i])) << 2', '0', 'general'), ('shaders.cpp', 'v.outputs_on = s(0x1FF4);', 'v.outputs_on = 0;', 'general'),
    ('shaders.cpp', 'type == 4 ? one_byte(at + j) / 255.0', 'type == 4 ? one_byte(at + j) / 128.0', 'general'), ('shaders.cpp', 'type == 3 ? short_real(at + j * 2)', 'type == 3 ? fraction(at + j * 2)', 'general'),
]
def mutate(first, last):
    missed = 0
    for i, (name, a, b, tests) in enumerate(MISTAKES[first:last], first):
        out = O / 'mutant'; src = out / 'src'; shutil.rmtree(src, ignore_errors=True); SRC.copy(src); t = (src / name).read_text(encoding='utf8')
        if t.count(a) != 1: print(f'{i:3} {name}: "{a[:60]}" is there {t.count(a)} times'); missed += 1; continue
        (src / name).write_text(t.replace(a, b), encoding='utf8', newline='\n')
        for o in O.glob('*.obj'): shutil.copy2(o, out / o.name)       # only what the mistake is in is compiled again
        (out / f'{Path(name).stem}.obj').unlink(missing_ok=True); far = max(o.stat().st_mtime for o in O.glob('*.obj')) + 5
        for o in out.glob('*.obj'): os.utime(o, (far + 1e6, far + 1e6))
        e = build(where.Both(src), out); shutil.rmtree(out / 'store_list', ignore_errors=True); shutil.copytree(O / 'store_list', out / 'store_list'); hit = 'the compiler' if e else go(tests.split(), out, True); missed += not hit; print(f'{i:3} {"noticed by " + str(hit) if hit else "MISSED":22} {name}: {a[:70]}', flush=True)
    print(f'{len(MISTAKES[first:last])} mistakes, {missed} missed'); return missed
if __name__ == '__main__':
    a = sys.argv[1:]; e = build()
    if e: sys.exit(e)
    if a[:1] == ['--mutate'] and os.environ.get('TMX_MAY_HANG') != '1': sys.exit('planted mistakes run on the real graphics card, which can reset it; TMX_MAY_HANG=1 allows it, only if a frozen PC does not matter')
    if a[:1] == ['--mutate']: sys.exit(mutate(int(a[1]) if len(a) > 1 else 0, int(a[2]) if len(a) > 2 else len(MISTAKES)) and 1)
    sys.exit(go(a or list(TESTS), O) and 1)
