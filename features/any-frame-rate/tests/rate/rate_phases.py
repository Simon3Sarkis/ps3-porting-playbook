"""rate_phases.py RUN [RUN...]: one run of the game holds the same drive several times, each at another frame rate (TMX_PLAN, plan.py); the first two are the original at 30, so they show how well the drive repeats.
Compared with them: 1 the drive (way, braking, jump, turn); 2 every number in the vehicle, the camera and the weapons in flight over the whole drive: a number that is off by much more than the two originals are from each
other is named; 3 the numbers that go a fixed share or step per picture. RUN: folder with objects.bin, log.txt, args.txt, watch.bin."""
import re, struct, sys
from pathlib import Path
import numpy as np
KIND = ('vehicle', 'camera', 'weapon'); POS, HEIGHT, SPEED = 0xA514 // 4, 0x3978 // 4, 0x8520 // 4   # +A514 is held while the car is in the air: the height comes from the car's own place at +3970, which is live at every rate
L = 14.5
class Phase: pass
def load(d):
    r = np.memmap(Path(d) / 'objects.bin', np.uint8, 'r'); o = 0; rows = {}; pic = []
    while o + 12 <= len(r):
        t, n = struct.unpack('<QI', r[o:o+12].tobytes()); o += 12; k0 = o
        for i in range(n):
            if o + 12 > len(r): return rows, np.array(pic)
            k, a, s = struct.unpack('<III', r[o:o+12].tobytes()); o += 12
            if o + s > len(r): return rows, np.array(pic)
            rows.setdefault((k, a), []).append((t / 1e6, o, s)); o += s
        pic.append(t / 1e6)
    return rows, np.array(pic)
def phases(d):
    d = Path(d); rows, pic = load(d); r = np.memmap(d / 'objects.bin', np.uint8, 'r'); plan = re.search(r'TMX_PLAN=(\S+)', (d / 'args.txt').read_text())[1].split(','); out = []
    log = (d / 'log.txt').read_text(errors='replace'); at = [float(x) for x in re.findall(r'^ *([\d.]+) \S+ +test: rate ', log, re.M)]      # seconds of the log; objects.bin counts since the start of the PC
    start = pic[0] - next(a for a in at)                               # the first picture of the recording is the first of the plan, to a picture
    for i, p in enumerate(plan[:-1]):
        t0 = float(p.split(':')[0]); q = Phase(); q.name = p.split(':')[1]; q.run = d.name; lo, hi = start + t0, start + t0 + L; q.pic = pic[(pic >= lo) & (pic < hi)] - lo
        if len(q.pic) < 20: continue
        q.obj = {}
        for (k, a), l in rows.items():
            l = [x for x in l if lo <= x[0] < hi]
            if len(l) > 5: q.obj[k, a] = (np.array([x[0] for x in l]) - lo, np.stack([r[x[1]:x[1]+x[2]].view('>u4').astype('u4') for x in l]))
        q.car = min(a for k, a in q.obj if k == 0); out.append(q)
    return out
def f(w): return w.view('f4').astype('f8')
GRID = np.arange(1.0, 14.3, 1 / 60)
def track(q, k, a):                                                    # every word as a float over the same moments
    t, w = q.obj[k, a]; x = np.nan_to_num(f(w), nan=0, posinf=0, neginf=0); x[np.abs(x) > 1e7] = 0; i = np.clip(np.searchsorted(t, GRID), 1, len(t) - 1); u = np.clip((GRID - t[i-1]) / np.maximum(t[i] - t[i-1], 1e-6), 0, 1)[:, None]; return x[i-1] * (1 - u) + x[i] * u
def drive(q):
    t, w = q.obj[0, q.car]; p = np.nan_to_num(f(w[:, POS:POS+3].copy())); way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]); g = lambda s: np.interp(s, t, way); speed = np.linalg.norm(np.nan_to_num(f(w[:, SPEED:SPEED+3].copy())), axis=1); v = lambda s: np.interp(s, t, speed); o = {}   # the game's own speed: way through time would be off where the pictures are uneven
    for s in (1, 2, 3): o[f'way after {s} s'] = (g(1.5 + s) - g(1.5), .02, 4)
    o['acceleration, 0.5 to 1.5 s'] = (v(3) - v(2), .03, 1); o['speed at 2.8 s'] = (v(4.3), .02, 1); o['braking way, 1.2 s'] = (g(5.7) - g(4.5), .04, 4)
    y = np.nan_to_num(f(w[:, HEIGHT].copy())); b = np.interp(6.9, t, y); k = (t > 6.9) & (t < 9); o['jump, height'] = (float(y[k].max() - b), .04, .1); up = t[k][y[k] > b + 1]; o['jump, seconds in the air'] = (float(up[-1] - up[0]) if len(up) else 0., .04, .04)
    dx = np.gradient(p[:, [0, 2]], t, axis=0); h = np.unwrap(np.arctan2(dx[:, 0], dx[:, 1])); o['turning, 9.7 to 10.7 s, degrees'] = (float(np.degrees(np.interp(10.7, t, h) - np.interp(9.7, t, h))), .05, 3); o['way of the turn'] = (g(10.8) - g(9), .03, 3)
    return o
def fields(a, b, c):                                                   # c against the originals a and b
    out = []
    for k, x, y, z in ((0, a.car, b.car, c.car), (1, *[next((q for kk, q in p.obj if kk == 1), None) for p in (a, b, c)])):
        if None in (x, y, z) or (k, x) not in a.obj: continue
        A, B, C = track(a, k, x), track(b, k, y), track(c, k, z); n = min(A.shape[1], C.shape[1]); size = np.maximum(A.std(0), B.std(0)); r = np.sqrt(((A - B) ** 2).mean(0)); m = (A + B) / 2; e = np.sqrt(((C - m) ** 2).mean(0))
        ok = size > 1e-4 * np.maximum(1, np.abs(m).max(0)); z = e / np.maximum(size, 1e-9); q = ok & (z > .12) & (e > 5 * r)
        for j in np.flatnonzero(q): out.append((float(z[j]), KIND[k], int(j) * 4, float(r[j] / size[j]), float((C[:, j] - m[:, j]).mean()), float(size[j])))
    return sorted(out, reverse=True)
def compare(ref, q, show=30):
    bad = 0; x = [drive(p) for p in ref]; y = drive(q); print(f'== {q.run} {q.name}: {len(q.pic) / L:.1f} pictures a second, shortest {np.diff(q.pic).min() * 1000:.1f} ms, longest {np.diff(q.pic).max() * 1000:.1f} ms')
    for n in y:
        u = [p[n][0] for p in x]; m = sum(u) / len(u); v, rel, ab = y[n]; ok = abs(v - m) <= max(abs(m) * rel, ab, 2 * (max(u) - min(u))); bad += not ok; print('   ' + ('ok  ' if ok else 'BAD '), f'{n}: {" / ".join(f"{a:.2f}" for a in u)} and {v:.2f} ({(v / m - 1) * 100 if m else 0:+.1f} %)')
    l = fields(*ref, q); print(f'   {len(l)} numbers move differently', *[f'      {k} +{a:X}: off by {z:.2f} of its movement (originals {r:.3f}), mean {e:+.4g}, movement {s:.3g}' for z, k, a, r, e, s in l[:show]], sep='\n'); return bad, l
if __name__ == '__main__':
    bad = 0; P = [phases(d) for d in sys.argv[1:]]; ref = [q for l in P for q in l if q.name == 'o'][:2]
    if len(ref) < 2: sys.exit('two phases of the original are needed')
    for l in P:
        for q in l:
            if q is not ref[0] and q is not ref[1]: bad += compare(ref, q)[0]
    print('all right' if not bad else f'{bad} BAD'); sys.exit(bad != 0)
