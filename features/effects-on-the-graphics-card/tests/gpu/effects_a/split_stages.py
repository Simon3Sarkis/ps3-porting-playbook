"""A picture of split screen before and after the game's SPU programs, put together from recorded jobs, for split_test.cpp:  python split_stages.py JOBS PARAMS OUT PICTURE
JOBS: a recording in form 2 (recorded.py). PARAMS: the game's numbers at the same picture: pieces of memory: address, size, bytes. PICTURE: 0 the first complete one of the file, 1 the second
The file has the form of stages.py. All pictures hold all views, 1024 pixels wide for two players, 1280 for three and four; the numbers are the whole pieces of memory, so read_block finds every view's."""
import struct, sys
from pathlib import Path
import numpy as np
H = Path(__file__).resolve().parents[1]; sys.path.insert(0, str(H)); from recorded import jobs; from stages import Seen, C0, C1, HALF, AO_A, DEPTH, G0
def pictures(all_):                                                              # from the first 22 behind a 34 to the picture's last 34, and the edge task 00 after it
    r = []; now = []; done = False
    for j in all_:
        if done and j.program == '22': r.append(now); now = []; done = False
        now.append(j); done |= j.program == '34'
    r.append(now); need = {'22': 16, '33': 32, '32': 64, '14': 64, '23': 32, '13': 64, '34': 32}; return [x for x in r if all(sum(j.program == p for j in x) == n for p, n in need.items())]
def numbers(file):
    m = Path(file).read_bytes(); at = 0; r = []
    while at < len(m): a, z = struct.unpack_from('<2I', m, at); r.append((a, m[at + 8:at + 8 + z])); at += 8 + z
    return r
def main(file, params, out, picture):
    mine = pictures(sorted(jobs(file), key=lambda j: j.at))[int(picture)]; by = lambda p: [j for j in mine if j.program == p]; entries = []; missing = []; mem = numbers(params)
    def word(a): return next(struct.unpack_from('>I', d, a - b)[0] for b, d in mem if b <= a < b + len(d))
    views = word(word(0x00F5A620) + 4); w = 1024 if views == 2 else 1280; h = 704; half = w // 2, h // 2; print(views, 'views,', w, 'wide')
    def add(name, w, h, size, d): entries.append((name, w, h, size, d[0])) if d[1] else missing.append(name)
    def seen(js, wanted, again=False, s=None):
        s = s or Seen()
        for j in js:
            for o, _, ea, d in j.pieces():
                if (o != 0) == wanted: s.put(ea, d, again or wanted)
        return s
    last = lambda js, at, n: seen([j for j in js if any(o and at <= ea < at + n for o, _, ea, d in j.pieces())], 1)
    a = seen(by('22'), 0); add('half', *half, 4, seen(by('22'), 1).image(HALF, *half)); add('occlusion', *half, 4, seen(by('33'), 1).image(AO_A, *half)); add('soft', *half, 4, seen(by('32'), 1).image(AO_A, *half))
    a, b = seen(by('14'), 0), seen(by('14'), 1); full = (w, h, 4)
    for n, e in (('colour', C0), ('sun', G0), ('depth', DEPTH)): add('14 ' + n, *full, a.image(e, w, h))
    add('14 shade', *half, 4, a.image(AO_A, *half)); add('14 smoke', *half, 8, a.image(C1, w, h // 2)); add('14 lit', *full, b.image(C0, w, h)); add('14 haze', *full, b.image(G0, w, h))
    q, ok = b.image(HALF, w // 2, h // 2, w * 2); x = np.frombuffer(q, np.uint8).reshape(h // 2, w // 8, 2, 8).transpose(0, 2, 1, 3).reshape(h, w); add('14 alpha', w, h, 1, (x.tobytes(), ok))
    add('velocity', *full, seen(by('23'), 1).image(DEPTH, w, h)); b = seen(by('24'), 0); s = seen(by('24'), 1); add('speed', *full, b.image(DEPTH, w, h)); add('17 soft', *full, b.image(C1, w, h)); add('24 moved', *full, s.image(C0, w, h))
    b = seen(by('13'), 1); add('13 toned', *full, b.image(C0, w, h)); add('13 bright', *half, 4, b.image(C1, *half, w * 2)); logs = np.zeros(64, '>f4'); there = np.zeros(64, bool)
    for j in by('13'):
        u = struct.unpack('>6I', j.user(24))
        for o, _, ea, d in j.pieces():
            if o and ea <= u[5] < ea + len(d): k = (u[5] - 0xF5A640) // 4; logs[k] = struct.unpack_from('>f', d, u[5] - ea)[0]; there[k] = True
    add('13 logs', 64, 1, 4, (logs.tobytes(), there.all()))
    # the glow after its last step is what 34 reads; the reflections are what 20 wrote, a quarter of the glow's size
    a = seen(by('34'), 0); add('glow', *half, 4, a.image(G0, *half)); at = G0 + sum(4 * (w // 2 >> k) * (h // 2 >> k) * n for k, n in ((0, 1), (1, 2))); add('lens', w // 8, h // 8, 4, seen(by('20'), 1).image(at, w // 8, h // 8))
    s = seen(by('34'), 1); add('final', *full, s.image(C0, w, h)); t = by('00')
    if t:                                                                        # as in stages_a.py: the whole rows come last
        for rows in (0, 1):
            for j in t:
                for o, _, ea, d in j.pieces():
                    if o and (len(d) == 4 * w) == rows: s.put(ea, d, True)
        add('00 after', *full, s.image(C0, w, h))
    for a, d in mem: add(f'{a:08X}', 0, 0, 1, (d, 1))
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sI', b'TMXS', len(entries)))
        for n, x, y, z, d in entries: f.write(struct.pack('<24s4I', n.encode(), x, y, z, len(d)) + d)
    print(out, len(entries), 'entries, not complete:', *missing or ['none'])
if __name__ == '__main__': main(*sys.argv[1:])
