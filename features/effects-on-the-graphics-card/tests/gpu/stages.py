"""Puts the recorded SPU jobs of a picture together to whole images, one file a picture, for effects_test.cpp:  python stages.py JOBS OUT PICTURE
File: "TMXS", number of entries, then each: name[24], width, height, bytes of a pixel, bytes; the data (the console's byte order). Parameters are entries named by their address in the game's memory."""
import struct, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).parent)); from recorded import jobs
C0, C1, HALF, AO_A, AO_B, DEPTH, G0 = 0x40472A80, 0x40026A80, 0x40396A80, 0x401DEA80, 0x402BAA80, 0x40B52A80, 0x407E2A80
SMALL = {0x408BEA80: ('S1', 320, 176), 0x408F5A80: ('G1', 320, 176), 0x4092CA80: ('S2', 160, 88), 0x4093A680: ('G2', 160, 88), 0x40948280: ('S3', 80, 44), 0x4094B980: ('G3', 80, 44)}
LO, HI = 0x401DE000 - 0x1C0000, 0x40ED0000                                   # the memory of the pictures (a border before it)
class Seen:                                                                     # part of the console's memory with what is known of it
    def __init__(s): s.b = np.zeros(HI - LO, np.uint8); s.k = np.zeros(HI - LO, bool)
    def put(s, ea, d, again=True):
        if ea < LO or ea + len(d) > HI: return
        a = np.frombuffer(d, np.uint8); i = slice(ea - LO, ea - LO + len(d)); n = np.ones(len(d), bool) if again else ~s.k[i]; s.b[i][n] = a[n]; s.k[i] = True
    def image(s, ea, w, h, pitch=0):
        p = pitch or w*4; i = (ea - LO) + np.arange(h)[:, None] * p + np.arange(w*4)[None]; return s.b[i].tobytes(), s.k[i].all()
def main(file, out, picture):
    all_ = sorted((j for j in jobs(file)), key=lambda j: j.at); entries = []; missing = []
    if picture < 0:                                                             # -1, -2 ..: the first, second .. picture of a recording where pictures follow each other closely: program 20 runs once a picture, the others a fixed number of times around it
        by = lambda p, a, b: [j for j in all_ if j.program == p and a < j.at <= b]; lens = [j.at for j in all_ if j.program == '20'][-picture - 1]; last = by('34', lens, 1e300)[:32]; mine = last
        for p, n in {'22': 16, '33': 32, '32': 64, '23': 32, '11': 100, '18': 88, '35': 104, '20': 1}.items():
            q = by(p, 0, lens if p[0] in '23' and p not in ('35', '20') else last[-1].at if last else 0)[-n:]; mine = mine + q
            if len(q) < n: sys.exit(f'picture {picture} is not complete in {file}: {len(q)} of {n} jobs {p}')
        mine.sort(key=lambda j: j.at)
        if len(last) < 32: sys.exit(f'picture {picture} is not complete in {file}')
    else:
        starts = [j.at for j in all_ if j.program == '14' and j.flip == picture]; ends = [j.at for j in all_ if j.program == '34' and j.flip == picture]
        if not starts or not ends: sys.exit(f'picture {picture} is not complete in {file}')
        first = max([j.at for j in all_ if j.program == '34' and j.at < starts[0]], default=0); mine = [j for j in all_ if first < j.at <= max(ends) and j.program in '11 18 20 22 23 32 33 34 35 13'.split()]
    def add(name, w, h, size, data, whole=True):
        if whole: entries.append((name, w, h, size, data))
        else: missing.append(name)
    def seen(js, out, again=True, own=False):                                   # own: a job that works in place also reads beside its part, where a neighbour may have written already: only what it writes itself
        s = Seen()
        for j in js:
            if own:
                mine_ = np.zeros(HI - LO, bool)
                for o, _, ea, d in j.pieces():
                    if o and LO <= ea < HI: mine_[ea - LO:ea - LO + len(d)] = True
                for o, _, ea, d in j.pieces():
                    if not o and LO <= ea and ea + len(d) <= HI: i = slice(ea - LO, ea - LO + len(d)); n = mine_[i] & ~s.k[i]; s.b[i][n] = np.frombuffer(d, np.uint8)[n]; s.k[i] |= n
                continue
            for o, _, ea, d in j.pieces():
                if (o != 0) == out: s.put(ea, d, again)
        return s
    by = lambda p: [j for j in mine if j.program == p]
    a, b = seen(by('23'), 0, own=True), seen(by('23'), 1); add('depth', 1280, 704, 4, *a.image(DEPTH, 1280, 704)); add('velocity', 1280, 704, 4, *b.image(DEPTH, 1280, 704)); j = by('23')[0]; add('0195C0B0', 0, 0, 1, j.cache(1, 0x80)); add('0195C2B0', 0, 0, 1, j.cache(2, 0x2000))
    if by('22'): add('half', 640, 352, 4, *seen(by('22'), 1).image(HALF, 640, 352)); j = by('22')[0]; q = j.cache(0, 20); add('01964430', 0, 0, 1, q)
    if by('33'): s = seen(by('33'), 0); s = s.image(HALF, 640, 352); [add('half', 640, 352, 4, *s)] if not any(e[0] == 'half' for e in entries) else None; add('occlusion', 640, 352, 4, *seen(by('33'), 1).image(AO_A, 640, 352)); j = by('33')[0]; add('01964380', 0, 0, 1, j.cache(0, 0x20)); add('00F5A770', 0, 0, 1, j.cache(1, 0x1000))
    rounds = {}; 
    for j in by('32'): rounds.setdefault(struct.unpack('>I', j.user(4))[0] >= AO_B, []).append(j)
    j = by('32')[0]; add('01964400', 0, 0, 1, j.cache(0, 20)); add('soft1', 640, 352, 4, *seen(rounds[True], 1).image(AO_B, 640, 352)); add('soft2', 640, 352, 4, *seen(rounds[False], 1).image(AO_A, 640, 352))
    for name, js, base in (('before1', rounds[True], AO_B), ('before2', rounds[False], AO_A)):    # what the blur read: out of its buffer, (w + 8) x (h + 4) pictures of occlusion and depth
        im = np.zeros((2, 352, 640), '>f4'); ok = np.zeros((352, 640), bool)
        for j in js:
            w, h, p = struct.unpack('>3I', j.cache(0, 12)); to, = struct.unpack('>I', j.user(4)); y, x = divmod((to - base) // 4, 640); d = np.frombuffer(j.io(8 * (w + 8) * (h + 4)), '>f4').reshape(2, h + 4, w + 8); im[:, y:y+h, x:x+w] = d[:, 2:h+2, 4:w+4]; ok[y:y+h, x:x+w] = True
        add(name, 640, 352, 4, im[0].tobytes(), ok.all()); add(name + 'z', 640, 352, 4, im[1].tobytes(), ok.all())
    # the glow: groups of jobs of one program and one size, in the order of time
    groups = []
    for j in mine:
        if j.program not in ('11', '18', '20', '35'): continue
        u = struct.unpack('>6I', j.user(24)); at = {'11': lambda: (u[0], u[1], u[2]*4), '18': lambda: (u[2], u[3], u[4]), '35': lambda: (u[3], u[2], u[4]), '20': lambda: (u[2], u[3], u[4])}[j.program](); base = lambda e: max(k for k in [C1, G0, *SMALL] if k <= e); k = (j.program, base(at[0]), base(at[1]), at[2])
        if groups and groups[-1][0] == k: groups[-1][1].append(j)
        else: groups.append((k, [j]))
    size = {C1: ('H', 640, 352), G0: ('G0', 640, 352), **SMALL}
    for n, ((p, a, b, pitch), js) in enumerate(groups):
        g, o = seen(js, 0, False), seen(js, 1); _, w, h = size[a]
        if p != '35' and n == 0: add('bright', w, h, 4, *g.image(a, w, h))
        name, w, h = size[b]; add(f'glow{n:02d} {p} {size[a][0]}>{name}', w, h, 4, *o.image(b, w, h))
        if p == '20': add('0194B410', 0, 0, 1, js[0].cache(0, 128)); add('lens strength', 0, 0, 1, js[0].user(24)[20:])
    a, b, c = seen(by('34'), 0, own=True), seen(by('34'), 1), seen(by('34'), 0); add('colour', 1280, 704, 4, *a.image(C0, 1280, 704)); add('glow', 640, 352, 4, *c.image(G0, 640, 352)); add('final', 1280, 704, 4, *b.image(C0, 1280, 704)); j = by('34')[0]; add('0194CA00', 0, 0, 1, j.cache(0, 4096)); add('0195BDF0', 0, 0, 1, j.cache(1, 0x40)); add('0195BE40', 0, 0, 1, j.cache(2, 16))
    c = sorted((struct.unpack('>7I', j.user(28))[0], struct.unpack('>4f', j.user(28)[12:])) for j in by('34')); add('corners', 0, 0, 1, struct.pack('<4f', *c[0][1][:2], *c[-1][1][2:]))
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sI', b'TMXS', len(entries)))
        for n, w, h, s, d in entries: f.write(struct.pack('<24s4I', n.encode(), w, h, s, len(d)) + d)
    print(out, len(entries), 'entries,', 'not complete:', *missing or ['none'])
if __name__ == '__main__': main(sys.argv[1], sys.argv[2], int(sys.argv[3]))
