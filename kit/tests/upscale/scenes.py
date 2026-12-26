"""python scenes.py MOVIE.exe CLIPS_FOLDER OUT [--mutant]: recorded moving scenes on the card (movie.cpp). Needs recordings made on this PC (they are the game's data and are never delivered) and the card: start it through slot.py.
1 upscaling off again after use: the pictures are those that a run without it makes, byte for byte   2 no coloured dots: pixels of a colour that the same scene without an upscaler does not have (leaves cut out differently in two passes, 25 December)
3 every step is nearer to the full-size picture than our own enlarging from half the size; Performance, which starts from the same number of pixels, may be a little worse: this scene is a fast drive, and there FSR 3 has little of the past to use   4 the picture is not shifted by more than 0.06 of a pixel   5 a change of maker, step or size waits for the card before anything is taken away   6 a maker that refuses a picture: FSR 3 goes on"""
import os, subprocess, sys
from pathlib import Path
import numpy as np
a = [x for x in sys.argv[1:] if x[:2] != '--']; exe, clips, out = a[0], Path(a[1]), Path(a[2]); out.mkdir(parents=True, exist_ok=True); H = Path(__file__).resolve().parent; bad = 0; said = {}
def load(p): d = np.fromfile(p, np.uint8); w, h = d[:8].view(np.uint32); return d[8:].reshape(h, w, 3)
def movie(name, *more, clip='clip0.tmxm', lines=1440, first=26, last=33):
    o = out / name; r = subprocess.run([exe, str(clips / clip), '--shaders', str(out / 'store'), '--lines', str(lines), '--from', str(first), '--to', str(last), '--set', 'motion_blur', '0', '--set', 'distance_blur', '0', *map(str, more), '--out', str(o)], capture_output=True, text=True, errors='replace', timeout=240, env=dict(os.environ, TMX_PIPES='plain', TMX_SHADERC=os.environ.get('TMX_SHADERC', 'C:/msys64/ucrt64/bin/libshaderc_shared.dll')))      # plain: every draw waits for its shaders, else things are missing in the first pictures
    if r.returncode: sys.exit(f'{name}: the player ended with {r.returncode}\n{r.stdout[-1500:]}')
    if 'does not compile' in r.stdout: sys.exit(f'{name}: shaders do not compile, so things are missing in the pictures: nothing can be compared\n' + next(l for l in r.stdout.splitlines() if 'does not compile' in l))
    said[name] = r.stdout; return {int(p.stem): load(p) for p in sorted(o.glob('*.raw'))}
def say(ok, text): global bad; bad += not ok; print('  right ' if ok else '  WRONG ', text, flush=True)
def dots(x): x = x.astype(np.int16); r, g, b = x[..., 0], x[..., 1], x[..., 2]; return int(((g > r + 25) | (r > g * 2.2 + 40)).sum())
def shift(a, b):
    k = np.array([.299, .587, .114]); a, b = a @ k, b @ k; gx, gy = (np.roll(a, -1, 1) - np.roll(a, 1, 1)) / 2, (np.roll(a, -1, 0) - np.roll(a, 1, 0)) / 2; m = np.zeros(a.shape, bool); m[20:600, 100:-100] = 1; m &= (np.abs(a - b) < 40) & (np.hypot(gx, gy) < 40); return -np.linalg.lstsq(np.stack([gx[m], gy[m]], 1), (b - a)[m], rcond=None)[0]
plain = movie('plain'); half = movie('half', '--scale', .5); K = sorted(plain); err = lambda x: float(np.mean([np.abs(x[k].astype(np.int16) - plain[k]).mean() for k in K])); worst = err(half); tree = np.s_[420:680, 1180:1660]      # in a picture of 2160 lines
back = movie('back', '--at', 10, 'upscaling', 'fsr3', '--at', 16, 'upscaling_quality', 'performance', '--at', 20, 'upscaling', 'off'); say(all(np.array_equal(back[k], plain[k]) for k in K[-5:]) and all((back[k] != plain[k]).mean() < .001 for k in K), 'off again: soon the same pictures')      # after any change of size what the game draws only now and then is coarser for some pictures: a few pixels
turns = movie('turns', '--up', 'fsr3', 'quality', *[y for i, q in enumerate(('performance', 'native', 'balanced', 'ultra_performance', 'quality')) for y in ('--at', 9 + 3 * i, 'upscaling_quality', q)], '--at', 24, 'lines', 720, '--at', 25, 'lines', 1440); say('MID-PICTURE' not in said['turns'] and said['turns'].count('upscaling: fsr3,') >= 6, 'steps and sizes changed while running: the card was waited for')
fails = movie('fails', '--broken', '--at', 14, 'upscaling', 'fsr4'); same = movie('same', '--at', 14, 'upscaling', 'fsr3'); say('fsr4 is off until the next start' in said['fails'] and err(fails) < err(same) * 1.02, f'a maker that fails: FSR 3 goes on, {err(fails):.2f} from the full size, {err(same):.2f} without the failure')
for m in os.environ.get('MAKERS', 'fsr3').split():
    for q in ('native', 'quality', 'performance'):
        x = movie(f'{m}_{q}', '--up', m, q); s = np.mean([shift(plain[k], x[k]) for k in K], 0); e = err(x)
        say(np.abs(s).max() < .06, f'{m} {q}: shifted by {s[0]:+.3f} {s[1]:+.3f}'); say(e < worst * (1.12 if q == 'performance' else 1.02), f'{m} {q}: {e:.2f} from the full size, our own enlarging {worst:.2f}')
for m in os.environ.get('MAKERS', 'fsr3').split(): big = movie(f'{m}_big', '--up', m, 'performance', lines=2160); d = sum(dots(big[k][tree]) for k in big); say(d < 20, f'{m} performance, 4K: {d} coloured dots in the tree')
print('all right' if not bad else f'{bad} WRONG'); sys.exit(bool(bad))
