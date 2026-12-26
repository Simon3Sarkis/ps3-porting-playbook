"""python run.py --scenes MOVIE.exe CLIPS OUT [BEFORE.exe]: recorded moving scenes on the card. BEFORE: the player made from the sources without this part; then its pictures have to be the same, byte for byte, with HDR off and the colours in the middle.
1 off and in the middle: the old pictures (console's size, a larger one, our own edges, an upscaler)   2 HDR: what is dark is as bright as in SDR   3 lights go above white, no more than the display's peak   4 after a hit, when the game draws the picture through a filter of its own: the same
5 other brightness for signs: only signs change; other brightness for the scene: signs stay   6 three looks, each brighter   7 each colour does what its name says, signs stay as they are   8 HDR off again while running: the old pictures"""
import os, subprocess, sys
from pathlib import Path
import numpy as np
bad = 0
def say(ok, text): global bad; bad += not ok; print('  right ' if ok else '  WRONG ', text, flush=True)
def raw(p): d = np.fromfile(p, np.uint8); w, h = d[:8].view(np.uint32); return d[8:].reshape(h, w, 3)
INV = np.linalg.inv(np.array([[0.627404, 0.329283, 0.043313], [0.069097, 0.919540, 0.011362], [0.016391, 0.088013, 0.895595]]))
def nits(p):                                                           # what goes to the window, as light: BT.709, nits
    d = np.fromfile(p, np.uint32); w, h = d[:2]; x = d[2:].reshape(h, w); m = (np.stack([x & 1023, x >> 10 & 1023, x >> 20 & 1023], -1) / 1023.0) ** (1 / 78.84375); return (10000 * (np.maximum(m - 0.8359375, 0) / (18.8515625 - 18.6875 * m)) ** (1 / 0.1593017578125)) @ INV.T
def light(p): d = np.fromfile(p, np.uint32, 2); return np.fromfile(p, np.float16, offset=16).reshape(d[1], d[0], 4)[..., :3].astype(np.float32)
def main(a):
    exe, clips, out = a[0], Path(a[1]), Path(a[2]); before = a[3] if len(a) > 3 else None; out.mkdir(parents=True, exist_ok=True); lines = 1080; W = (1920, 1080)
    def movie(name, *more, clip='clip0.tmxm', first=18, last=20, program=exe, size=lines):
        o = out / name; r = subprocess.run([program, str(clips / clip), '--shaders', str(out / 'store'), '--lines', str(size), '--from', str(first), '--to', str(last), '--signs', *map(str, more), '--out', str(o)], capture_output=True, text=True, errors='replace', timeout=240, env=dict(os.environ, TMX_PIPES='plain', TMX_SHADERC=os.environ.get('TMX_SHADERC', 'C:/msys64/ucrt64/bin/libshaderc_shared.dll')))
        if r.returncode: sys.exit(f'{name}: the player ended with {r.returncode}\n{r.stdout[-1500:]}')
        return o
    def same(x, y): f = sorted(x.glob('*.raw')); return bool(f) and all(p.read_bytes() == (y / p.name).read_bytes() for p in f)
    if before:
        for n, more, size in (('console', (), 720), ('large', (), lines), ('edges', ('--edges', 2), lines), ('none', ('--edges', 0), 720), ('half', ('--scale', .5), lines), ('up', ('--up', 'fsr3', 'quality'), lines)): x, y = movie('a_' + n, *more, size=size, program=before), movie('b_' + n, *more, size=size); say(same(x, y), f'HDR off, colours in the middle, {n}: the old pictures, byte for byte')
    def hdr(name, *more, **k): o = movie(name, '--hdr', '--window', *W, '--light', out / (name + '_l'), *more, **k); return {int(p.stem): (nits(p), raw(o / f'{p.stem}.raw')) for p in sorted(o.glob('*.hdr'))}, {int(p.stem): light(p) for p in sorted((out / (name + '_l')).glob('*.pic'))}
    sdr = movie('sdr'); main_, l = hdr('hdr'); K = sorted(main_); full = lambda c: (c / 255.0) ** 2.2 * 200
    say(all(np.array_equal(raw(sdr / f'{k:03d}.raw'), main_[k][1]) or np.percentile(np.abs(raw(sdr / f'{k:03d}.raw').astype(int) - main_[k][1]), 99.95) <= 1 for k in K), 'the SDR picture beside it is the same (signs may round another way)')
    d, m, top = [], [], []
    for k in K:
        n, s = main_[k]; e = np.abs(n - full(s)).max(-1); dark = s.max(-1) < 190; d.append(np.percentile(e[dark] / (full(s).max(-1)[dark] + .5), 99)); m.append(n.max()); x = l[k]; h = min(x.shape[0], s.shape[0]); top.append((x.max(-1) > 1.02).mean())
    say(max(d) < .06, f'what is dark is as bright as in SDR: 99 % of it within {max(d) * 100:.1f} %'); say(all(np.isfinite(x).all() for x in l.values()), 'no numbers that are none'); say(max(m) < 1040, f'nothing above the peak: {max(m):.0f} nits'); print(f'         above white: {max(top) * 100:.3f} % of a picture at most')
    a1, _ = hdr('menus', '--set', 'hdr_menus', 400); a2, _ = hdr('scene', '--set', 'hdr_scene', 100); k = K[-1]; n, s = main_[k]
    more = np.abs(a1[k][0] - n).max(-1) > .05 * n.max(-1) + .3; say(.001 < more.mean() < .2, f'brighter signs: {more.mean() * 100:.2f} % of the picture changes'); same_ = ~more; say(np.percentile((np.abs(a1[k][0] - n).max(-1) / (n.max(-1) + 1))[same_], 99) < .02, 'and the scene does not')
    r = (a2[k][0].sum(-1) + .1) / (n.sum(-1) + .1); say(abs(np.median(r[same_]) - .5) < .03, f'half as bright a scene: {np.median(r[same_]):.2f}'); sure = more & (s.max(-1) > 200); say(sure.sum() > 50 and np.median(r[sure]) > .9, f'and the signs stay: {np.median(r[sure]):.2f}')
    say(all(np.array_equal(a1[k][1], s) for k in [K[-1]]), 'the SDR picture knows nothing of it'); looks = [hdr(x, '--set', 'hdr_look', x)[1] for x in ('faithful', 'middle', 'strong')]; v = [float(np.mean([np.sort(x[k].max(-1).ravel())[-200:].mean() for k in K])) for x in looks]; say(v[0] < v[1] < v[2] or v[2] < 1.02, f'three looks: {v[0]:.2f} {v[1]:.2f} {v[2]:.2f}')
    say(all(np.percentile(np.abs(looks[0][k] - looks[2][k]).max(-1)[looks[0][k].max(-1) < .85], 99.5) < .01 for k in K), 'and what is not bright, and no fire, is the same in all three')
    base = raw(sdr / f'{K[-1]:03d}.raw').astype(float); scene = ~more[:base.shape[0], :base.shape[1]] if base.shape[:2] == more.shape else np.ones(base.shape[:2], bool); y = lambda x: x @ np.array([.2126, .7152, .0722]); sat = lambda x: (x.max(-1) - x.min(-1)).mean(); lum = y(base); lo, hi = scene & (lum < 40) & (lum > 8), scene & (lum > 130)
    def colour(n, v): return raw(movie('c_' + n, '--set', 'colour_' + n, v) / f'{K[-1]:03d}.raw').astype(float)
    for n, v, f, text in (('exposure', 1, lambda x: y(x)[scene].mean() > lum[scene].mean() * 1.25, 'brighter'), ('contrast', 50, lambda x: y(x)[lo].mean() < lum[lo].mean() and y(x)[hi].mean() > lum[hi].mean(), 'dark darker, bright brighter'), ('highlights', -80, lambda x: y(x)[hi].mean() < lum[hi].mean() - 5 and abs(y(x)[lo].mean() - lum[lo].mean()) < 1, 'only what is bright'), ('shadows', 80, lambda x: y(x)[lo].mean() > lum[lo].mean() + 4 and abs(y(x)[hi].mean() - lum[hi].mean()) < 6, 'only what is dark'),
        ('saturation', -100, lambda x: sat(x[scene]) < 2, 'no colours'), ('temperature', 100, lambda x: (x[scene][:, 0] - x[scene][:, 2]).mean() > (base[scene][:, 0] - base[scene][:, 2]).mean() + 2, 'warmer'), ('gamma', 60, lambda x: y(x)[lo].mean() > lum[lo].mean() + 5, 'middle tones up'), ('black', -100, lambda x: y(x)[lo].mean() < lum[lo].mean() - 4, 'darkness sinks')): x = colour(n, v); say(f(x), f'colour_{n} {v}: {text}')
    one = [raw(movie('o_' + str(s), '--set', 'colour_saturation', 40, size=s) / f'{K[-1]:03d}.raw') for s in (720,)]; say(one[0].std() > 5, 'the console\'s size on its short way has the colours too')
    # the game's own filter over the finished picture (after a hit): the light goes through it too, and what the game reads of the picture is what it would read without HDR, also some pictures later
    if (clips / 'clip2.tmxm').exists():
        q = movie('hit_sdr', clip='clip2.tmxm', first=8, last=14); h, hl = hdr('hit', clip='clip2.tmxm', first=8, last=14); d = [np.abs(raw(q / f'{k:03d}.raw').astype(int) - h[k][1]).max(-1) for k in h]; say(max((x > 4).mean() for x in d) < .001 and max((x > 1).mean() for x in d) < .002, f'after a hit the SDR picture beside it stays as it was: {max((x > 1).mean() for x in d) * 100:.2f} % of it more than a step off')
        say(all(h[k][0].max() > 400 and (h[k][0].max(-1) > 210).mean() > .01 for k in h), f'and fire and sparks shine behind the filter: {min((h[k][0].max(-1) > 210).mean() for k in h) * 100:.1f} % of the picture above white'); f, _ = hdr('hit_faithful', '--set', 'hdr_look', 'faithful', clip='clip2.tmxm', first=8, last=14); say(all((f[k][0].max(-1) > 210).mean() < .02 for k in f), 'faithful: fire as the game paints it')
        say(min(np.percentile((h[k][0] - full(h[k][1])).min(-1), .1) for k in h) > -4, 'nowhere darker than SDR')
    print('all right' if not bad else f'{bad} WRONG'); return bool(bad)
