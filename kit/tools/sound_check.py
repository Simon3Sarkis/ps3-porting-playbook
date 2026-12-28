"""sound_check.py: is what a game plays whole? From a recording of the port itself (TMX_SOUND_PRETEND=1 TMX_SOUND_FILE=FILE: 8 channels, 48 kHz, 32 bit floats, no device is opened).
    python sound_check.py FILE.f32 [--from S] [--keep GOOD.json] [--against GOOD.json]      |      --self-test
It finds: silence, holes in the middle of sound, blocks played twice, clicks, a channel that is dead or stands off the middle, too loud (over full scale). With --against: louder, quieter or duller than the version that somebody has listened to (--keep writes that version's numbers).
It cannot say whether the right sound came at the right moment, or whether it is beautiful: for that somebody listens. The channels: left, right, centre, low, side left, side right, back left, back right (measured in a game by turning on the spot, 27 December 2026)."""
import json, sys; from pathlib import Path
import numpy as np
RATE, BLOCK = 48000, 256; NAMES = ('left', 'right', 'centre', 'low', 'side left', 'side right', 'back left', 'back right'); BANDS = (60, 250, 1000, 4000, 12000)
db = lambda x: float(20 * np.log10(max(float(x), 1e-7)))
def numbers(a):
    n = len(a) // RATE; rms = np.sqrt((a[:n * RATE].reshape(n, RATE, -1).astype(np.float64) ** 2).mean(1)); all_ = np.sqrt((rms ** 2).mean(0)); m = a[:, :6].mean(1).astype(np.float64); k = len(m) // 4096; S = np.abs(np.fft.rfft(m[:k * 4096].reshape(k, 4096) * np.hanning(4096), axis=1)) ** 2; f = np.fft.rfftfreq(4096, 1 / RATE); e = [0, *BANDS, 24000]
    return dict(seconds=n, channels=[round(db(x), 1) for x in all_], bands=[round(10 * np.log10(max(S[:, (f >= lo) & (f < hi)].sum(1).mean(), 1e-12)), 1) for lo, hi in zip(e, e[1:])])
def faults(a):
    F = []; loud = np.abs(a).max(1); n = len(a) // RATE; sec = loud[:n * RATE].reshape(n, RATE).max(1); quiet = sec < 1e-4; run = 0
    for i, q in enumerate([*quiet, False]):
        if q: run += 1
        else:
            if run >= 3: F.append(f'silence for {run} s from {i - run} s on')
            run = 0
    z = np.flatnonzero(np.diff(np.concatenate([[0], (loud == 0).astype(np.int8), [0]]))); holes = [(s, e) for s, e in zip(z[::2], z[1::2]) if 48 <= e - s < 3 * RATE and s > 2400 and e + 2400 < len(a) and loud[s - 240:s].max() > .01 and loud[e:e + 240].max() > .01]
    if holes: F.append(f'{len(holes)} holes in the middle of sound, the longest {max(e - s for s, e in holes) / 48:.1f} ms, the first at {holes[0][0] / RATE:.2f} s')
    k = len(a) // BLOCK; B = a[:k * BLOCK].reshape(k, -1); same = np.flatnonzero((B[1:] == B[:-1]).all(1) & (np.abs(B[1:]).max(1) > 1e-3))
    if len(same): F.append(f'{len(same)} blocks played twice, the first at {same[0] * BLOCK / RATE:.2f} s')
    for c in range(min(a.shape[1], 6)):                                # a click: one step far beyond all steps around it
        x = a[:, c]; d = np.abs(np.diff(x)); w = len(d) // 480
        if not w or np.abs(x).max() < 1e-3: continue
        D = d[:w * 480].reshape(w, 480); top = D.max(1); rest = np.partition(D, -4, axis=1)[:, -4]; near = np.maximum(np.concatenate([rest[:1], rest[:-1]]), np.concatenate([rest[1:], rest[-1:]])); hit = np.flatnonzero((top > .08) & (top > 6 * np.maximum(rest, near)))
        if len(hit): F.append(f'{len(hit)} clicks in {NAMES[c]}, the first at {hit[0] / 100:.2f} s')
        mid = float(x.mean())
        if abs(mid) > .02: F.append(f'{NAMES[c]} stands off the middle by {mid:.3f}')
    over = float((loud > 1).mean() * 100)
    if over > .1: F.append(f'{over:.2f} % of the time over full scale')
    L = np.sqrt((a[:, :2].astype(np.float64) ** 2).mean(0))
    if max(L) > 1e-3 and min(L) < max(L) / 30: F.append(f'{NAMES[int(np.argmin(L))]} is dead')
    if not np.isfinite(a).all(): F.append('numbers that are none')
    return F
def against(now, good):
    F = []
    for i, (x, y) in enumerate(zip(now['channels'], good['channels'])):
        if y > -60 and x < y - 15: F.append(f'{NAMES[i]} is much quieter than before: {x} dB, {y} then')
        elif x > -60 and x > y + 12: F.append(f'{NAMES[i]} is much louder than before: {x} dB, {y} then')
    a, b = np.array(now['bands']), np.array(good['bands']); d = (a - a.mean()) - (b - b.mean()); e = [0, *BANDS, 24000]; F += [f'{"more" if v > 0 else "less"} between {e[i]} and {e[i + 1]} Hz than before: {v:+.0f} dB' for i, v in enumerate(d) if abs(v) > 12]; return F
def check(path, start=0., good=None):
    a = np.fromfile(path, np.float32); a = a[:len(a) // 8 * 8].reshape(-1, 8)[int(start * RATE):]
    if len(a) < 5 * RATE: return None, [f'only {len(a) / RATE:.1f} s of sound: nothing can be said']
    n = numbers(a); return n, faults(a) + (against(n, good) if good else [])
def self_test():
    g = np.random.default_rng(2); t = np.arange(20 * RATE) / RATE; music = sum(np.sin(2 * np.pi * f * t + p) * .06 for f, p in ((110, 0), (330, 1), (1250, 2), (5200, 3))) * (1 + .5 * np.sin(t * 3)); base = np.zeros((len(t), 8), np.float32); [base.__setitem__((slice(None), c), (music * (1 - .1 * c) + g.normal(0, .01, len(t))).astype(np.float32)) for c in range(6)]
    for s in (3, 7.5, 11): i = int(s * RATE); base[i:i + 9600, :2] += (g.normal(0, .25, (9600, 2)) * np.exp(-np.arange(9600) / 1500)[:, None]).astype(np.float32)      # shots are loud and sudden, and no clicks
    def w(f): a = base.copy(); f(a); return faults(a)
    def twice(a): a[480000 // 256 * 256 + 256:480000 // 256 * 256 + 512] = a[480000 // 256 * 256:480000 // 256 * 256 + 256]
    good = numbers(base); dull = base.copy(); dull[:, :6] = np.stack([np.convolve(base[:, c], np.ones(24) / 24, 'same') for c in range(6)], 1); q = base.copy(); q[:, 4] *= .05
    ok = [w(lambda a: None) == [], any('silence for 4' in x for x in w(lambda a: a.__setitem__(slice(5 * RATE, 9 * RATE), 0))), any('1 holes' in x for x in w(lambda a: a.__setitem__(slice(300000, 300256), 0))), any('played twice' in x for x in w(twice)), any('clicks in left' in x for x in w(lambda a: a.__setitem__((400100, 0), .9))), any('right is dead' in x for x in w(lambda a: a.__setitem__((slice(None), 1), 0))), any('off the middle' in x for x in w(lambda a: a.__setitem__((slice(None), 2), a[:, 2] + .1))), any('over full' in x for x in w(lambda a: a.__imul__(9))), against(good, good) == [], any('less between' in x for x in against(numbers(dull), good)), any('side left is much quieter' in x for x in against(numbers(q), good))]
    print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    a = sys.argv[1:]; sys.stdout.reconfigure(encoding='utf-8'); opt = lambda n, d: a[a.index(n) + 1] if n in a else d
    if '--self-test' in a: sys.exit(self_test())
    if not a or not Path(a[0]).is_file(): print(__doc__); sys.exit(2)
    n, F = check(a[0], float(opt('--from', 0)), json.loads(Path(opt('--against', '')).read_text('utf8')) if '--against' in a else None); print(n); [print('LOOK:', x) for x in F]; print(f'{len(F)} to look at')
    if n and '--keep' in a: Path(opt('--keep', '')).write_text(json.dumps(n), 'utf8')
    sys.exit(bool(F))
