"""Test of tools/program_places.py with a made-up archive, made-up programs and nothing of any game:   python ../kit/tests/small/places_test.py
The list has to name a place for each program, in few files, whatever numbers the game has written behind instructions with a constant; what the list has already stays."""
import random, re, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
K = Path(__file__).resolve().parents[2]; bad = 0; done = 0; r = random.Random(5)
def right(x, what):
    global bad, done; done += 1
    if not x: bad += 1; print('BAD', what)
def vertex(n): return bytes(r.randrange(256) for _ in range(16 * n))
def fragment(n):                                                       # returns the text and the places of its constants
    o = b''; c = []
    for _ in range(n):
        w = bytearray(r.randrange(256) for _ in range(16)); w[5] = w[5] & 0xFC | 1; w[9] = w[9] & 0xFC | 1; w[13] = w[13] & 0xFC; k = r.random() < .4
        if k: w[4 * r.randrange(1, 4) + 1] |= 2; w[5] = w[5] & 0xFC | (2 if w[5] & 3 == 3 else w[5] & 3); w[9] = w[9] & 0xFC | (2 if w[9] & 3 == 3 else w[9] & 3); w[13] = w[13] & 0xFE
        o += bytes(w); 
        if k: c.append(len(o)); o += bytes(16)
    return o, c
def archive(path, files, block=4096):
    names = '\n'.join(n for n, _ in files).encode(); all_ = [names] + [d for _, d in files]; rows = []; sizes = []; body = b''; toc = 32 + 30 * len(all_)
    for d in all_:
        k = len(sizes); at = len(body)
        for i in range(0, len(d), block): p = d[i:i + block]; z = zlib.compress(p); z = p if len(z) >= len(p) else z; sizes.append(0 if len(z) == block else len(z)); body += z
        rows.append((k, len(d), at))
    toc += 2 * len(sizes); path.write_bytes(struct.pack('>4sI4sIIIII', b'PSAR', 0x10004, b'zlib', toc, 30, len(all_), block, 0) + b''.join(bytes(16) + k.to_bytes(4, 'big') + n.to_bytes(5, 'big') + (toc + at).to_bytes(5, 'big') for k, n, at in rows) + b''.join(s.to_bytes(2, 'big') for s in sizes) + body)
def met(path, P): path.write_bytes(bytes(40) + struct.pack('<I', len(P)) + b''.join(struct.pack('<I', len(t)) + bytes(10) + bytes([f]) + bytes(21) + t for f, t in P))
with tempfile.TemporaryDirectory(dir=K.parent if '--here' in sys.argv else None) as t:
    t = Path(t); (t / 'disc/deep').mkdir(parents=True); V = [vertex(r.randrange(4, 30)) for _ in range(12)]; F = [fragment(r.randrange(4, 30)) for _ in range(12)]; noise = lambda n: bytes(r.randrange(256) for _ in range(n)); at = {}
    def file(name, parts):
        d = noise(8)
        for k, p in parts: at.setdefault(name, {})[k] = len(d); d += p + noise(16 * r.randrange(1, 300))
        return name, d
    texts = [('v', i, v) for i, v in enumerate(V)] + [('f', i, f) for i, (f, _) in enumerate(F)]; some = lambda a, b: [((k, i), x) for k, i, x in texts if a <= i < b]
    A = [file('a.core', some(0, 6)), file('b.core', some(0, 9)), file('c.core', some(9, 12)), file('d.core', some(0, 2)), ('x.snz', noise(9000))]; archive(t / 'disc/one.psarc', A[:3]); archive(t / 'disc/deep/two.psarc', A[3:])
    def used(f, c): b = bytearray(f); [b.__setitem__(slice(i, i + 16), noise(16)) for i in c]; return bytes(b)
    P = [(0, v) for v in V] + [(1, used(f, c)) for f, c in F] + [(1, used(*F[0])), (0, vertex(9))]; met(t / 'met', P); right(sum(len(c) for _, c in F) > 20, 'constants to look past')
    (t / 'game').mkdir(); g = (K / 'template/game.txt').read_text('utf8'); (t / 'game/game.txt').write_text(re.sub(r'(?m)^; \[pictures\]$', '[pictures]', g).replace('; places =', 'places ='), 'utf8'); (t / 'game/kit.txt').write_text((K / 'template/kit.txt').read_text('utf8'), 'utf8')
    import os
    def run(*more): return subprocess.run([sys.executable, '-B', str(K / 'tools/program_places.py'), str(t / 'disc'), str(t / 'met'), '--jobs', '2', *more], cwd=t / 'game', env={**os.environ, 'PORT_GAME': str(t / 'game')}, capture_output=True, text=True)
    def rows(): return {(n, int(x)) for n, x in re.findall(r'\{ "([^"]+)", (\d+) \}', next((t / 'game').rglob('places.inc')).read_text('utf8'))}
    q = run('--names', '.core'); right(not q.returncode, q.stderr[-600:])
    if not q.returncode:
        have = rows(); right(' 1 programs not found' in q.stdout, q.stdout); right({n for n, _ in have} == {'b.core', 'c.core'}, f'the two files that have everything: {sorted({n for n, _ in have})}'); right(have == {(n, x) for n in ('b.core', 'c.core') for x in at[n].values()}, 'the places')
        one = next((t / 'game').rglob('places.inc')); keep = f'{{ "d.core", {at["d.core"][("v", 0)]} }},\n'; one.write_text('constexpr ProgramPlace kPlaces[] = {\n' + keep + '};\n'); q = run(); have2 = rows(); right(not q.returncode and ('d.core', at['d.core'][('v', 0)]) in have2 and len(have2) == 24, f'what was there stays, the rest is added: {len(have2)} {q.stdout} {q.stderr[-300:]}')
print(f'{done} checks, {bad} wrong'); sys.exit(bad != 0)
