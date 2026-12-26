"""The internal resolution, 25 to 200 %:  python tests/gpu/scale.py [size] [quality] [small] [turns] [split] [shapes] [--check] [--mutants] [--out FOLDER]          without a choice: size quality small turns shapes, and split when its material is there
size: the arithmetic (size_test.cpp), without a card; --mutants plants mistakes in picture_size.h, each must be found. quality: the same recorded picture of a match at every step in a window of 2560x1440, against one drawn at 400 % and reduced here.
small: 25, 50 and 75 %: the signs of the picture stay as they are at 100 %, a menu without a scene (build/capture/frame00100.tmxf, TMX_MENU names another) is the same bytes, each step is nearer to 100 %, and how much changes when the picture moves by one pixel.
turns: ten rounds through all steps, nothing may be left behind. split: two and four players. shapes: 21:9 and 32:9. time: how long each step takes at 4K (only with the card for itself; --steps 1,2,3). Material as in effects_a.py (TMX_MATCH, TMX_SPLIT). Pictures stay in --out to be looked at."""
import os, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None; H = Path(__file__).resolve().parent; sys.path.insert(0, str(H)); import effects_a as E
STEPS = ['1', '1.25', '1.5', '1.75', '2']; SMALL = ['0.25', '0.5', '0.75']
SIGNS = dict(map=(95, 80, 290, 275), clock=(102, 875, 215, 910))      # places in the recorded picture at 1920x1080 where a sign hides the scene completely
MUTANTS = [('std::clamp(x, kScaleLeast, kScaleMost)', 'std::max(x, kScaleLeast)'), ('std::clamp(x, kScaleLeast, kScaleMost)', 'std::min(x, kScaleMost)'), ('return x > 0 ?', 'return x >= 0 ?'), ('std::min(scale_kept(a.scale), 1.);', '1.;'), ('std::max(scale_kept(a.scale), 1.);', 'scale_kept(a.scale);'), ('lround(s.w * share)', 'lround(s.w * 1.)'), ('lround(s.h * share)', 'lround(s.h * 1.)'), ('s.scale *= share;', ''), ('std::max(part, (double)a.least / s.h)', 'part'), ('kScaleMost = 2', 'kScaleMost = 3'), ('* scale, 1.), shape', ', 1.), shape'), ('a.shape > 0 && a.across', 'a.shape > 0'), ('std::max(h * shape, 1280.)', 'h * shape'), ('<= 2 * scale)', '<= -1)'), ('std::max(1280., a.shown_w * scale); return', 'std::max(1280., a.shown_w * 1.); return'), ('(uint64_t)s.w * widest <= (uint64_t)l.across * 1280 &&', ''), ('(uint64_t)s.w * s.h * l.each <= l.room', 'true'),
    ('!l.room ||', ''), ('kWidestMade = 1472', 'kWidestMade = 1280'), ('x / kScaleStep - 1.001', 'x / kScaleStep - 2.001'), ('while (!size_fits(s, must) && s.h > 720)', 'while (false)'), ('if (!l.less) must.room = must.most = 0;', ''), ('if (!l.less) must.room = must.most = 0;', 'must.room = must.most = 0;'), ('must.room = must.most = 0', 'must.room = 0'), ('8640ull * 4860', '8640ull * 4850'), ('(uint64_t)s.w * s.h <= l.most', 'true'), ('while (x > 1 &&', 'while (false &&'), ('x -= 0.05', 'x -= 0.5'), ('a.lines ? a.lines : a.shown_h ?', 'a.lines ? a.lines : false ?')]
def size(out, mutants):
    def make(folder, text):
        folder.mkdir(parents=True, exist_ok=True); (folder / 'picture_size.h').write_text(text, encoding='utf8'); x = folder / 'size_test.exe'; r = subprocess.run([E.CL, *E.FLAGS, f'-I{folder}', H / 'size_test.cpp', f'-Fe{x}', f'-Fo{folder}/'], capture_output=True, text=True); return x if not r.returncode else sys.exit(r.stdout + r.stderr)
    text = (E.R / 'picture_size.h').read_text(encoding='utf8'); r = subprocess.run([make(out / 'size', text)], capture_output=True, text=True); print('size:', r.stdout.strip()); bad = r.returncode != 0
    if mutants and not bad:
        missed = 0
        for k, (a, b) in enumerate(MUTANTS):
            if text.count(a) != 1: missed += 1; print('NOT PLANTED:', a); continue
            try: c = subprocess.run([make(out / f'size_m{k}', text.replace(a, b))], capture_output=True, timeout=5).returncode
            except subprocess.TimeoutExpired: c = 99
            if not c: missed += 1; print('NOT FOUND:', a, '->', b)
        print(f'{len(MUTANTS) - missed} of {len(MUTANTS)} planted mistakes were found'); bad |= missed > 0
    return bad
def load(f): return np.asarray(Image.open(f).convert('RGB')).astype(np.float64)
def mean(x, k): h, w = x.shape[0] // k, x.shape[1] // k; return x[:h * k, :w * k].reshape(h, k, w, k, 3).mean((1, 3))
def far(a, b): return float(np.sqrt(((a - b) ** 2).mean()))
def main(a):
    out = Path(a[a.index('--out') + 1]) if '--out' in a else E.P / 'build/tests/scale'; out.mkdir(parents=True, exist_ok=True); check = ['--check'] * ('--check' in a); what = [x for x in a if x in ('size', 'quality', 'small', 'turns', 'split', 'shapes', 'time')] or ['size', 'quality', 'small', 'turns', 'shapes', *['split'] * E.V.exists()]; bad = 0
    if 'size' in what: bad += size(out, '--mutants' in a)
    if set(what) == {'size'}: print('all right' if not bad else 'WRONG'); return bad
    (E.O / 'store').mkdir(exist_ok=True); x = E.build('scale_test', [E.T / 'scale_test.cpp', *[E.R / f'{n}.cpp' for n in 'rsx pipes programs surfaces direct shelf shaders decode vk state passes passes_a passes_b passes_up post_game upscale'.split()]]); match = [E.M / 'frames/frame01651.tmxf', E.stages('picture0.jobs', '#2', 'm02')]
    if 'quality' in what:
        bad += E.run(x, *match, out / 'q', 1440, '2560x1440', 0, 'x1', *STEPS[1:3], '1.75', 'x2', *check) != 0; bad += E.run(x, *match, out / 'ref', 5760, '0x0', 0, 'x1', *check) != 0
        ref = mean(load(out / 'ref_raw_1.png'), 4); e = {}
        for s in STEPS: e[s] = far(load(out / f'q_window_{s}.png'), ref); print(f'  {float(s) * 100:.0f} %: {e[s]:.3f} of 255 away from the picture drawn at 400 %')
        two = far(load(out / 'q_window_2.png'), mean(load(out / 'q_raw_2.png'), 2)); print(f'  the filter against the mean worked out here: 200 % {two:.3f}'); one = far(load(out / 'q_window_1.png'), load(out / 'q_raw_1.png'))
        for ok, t in ((all(e[q] < e[p] for p, q in zip(STEPS, STEPS[1:])), 'every step is nearer to it than the one before'), (two < .35, 'the filter is the mean of what a pixel covers'), (one == 0, '100 % goes into the window as it is')): print('right' if ok else 'WRONG', t); bad += not ok
    if 'small' in what:
        X = [f'x{s}' for s in ('1', *SMALL)]; bad += E.run(x, *match, out / 'k', 1080, '0x0', 0, *X, *check) != 0; bad += E.run(x, *match, out / 'k_moved', 1080, '0x0', 0, *X, f'shift={720 / 1080}', *check) != 0; p = {s: load(out / f'k_raw_{s}.png') for s in ('1', *SMALL)}; e = {s: far(p[s], p['1']) for s in SMALL}; inner = np.s_[60:1020, 70:1850]
        def flicker(s): a, b = p[s][inner], load(out / f'k_moved_raw_{s}.png')[inner]; return far(b[:, 1:], a[:, :-1])
        f = {s: flicker(s) for s in p}
        for s in SMALL: print(f'  {float(s) * 100:.0f} %: {e[s]:.2f} of 255 away from 100 %, brightness {p[s].mean() / p["1"].mean():.3f} of it, changes by {f[s]:.2f} when the picture moves by one pixel (100 %: {f["1"]:.2f})')
        same = {n: min(float((abs(p[s][t:b, l:r] - p['1'][t:b, l:r]).max(2) <= 1).mean()) for s in SMALL) for n, (l, t, r, b) in SIGNS.items()}; print('  the signs, pixels as at 100 %: ' + ', '.join(f'{n} {v * 100:.1f} %' for n, v in same.items()))
        menu = Path(os.environ.get('TMX_MENU', E.P / 'build/capture/frame00100.tmxf')); X = [f'x{s}' for s in ('1', '0.25', '0.75')]
        for ok, t in ((e['0.75'] < e['0.5'] < e['0.25'], 'every step is nearer to 100 % than the one below it'), (min(same.values()) > .97, 'the signs are not touched'), (all(.97 < p[s].mean() / p['1'].mean() < 1.03 for s in SMALL), 'as bright as at 100 %'), (all(f[s] < k * f['1'] for s, k in zip(SMALL, (4, 3.5, 2.4))), 'it flickers no more than measured on 24 December (3.7, 3.1 and 2.0 times 100 %)')): print('right' if ok else 'WRONG', t); bad += not ok
        if menu.exists(): bad += E.run(x, menu, match[1], out / 'menu', 1080, '0x0', 0, *X, 'plain', *check) != 0; a, b, c = ((out / f'menu_raw_{s[1:]}.png').read_bytes() for s in X); print('right' if a == b == c else 'WRONG', 'a menu without a scene is the same bytes at 25, 75 and 100 %'); bad += not a == b == c
        else: print(f'the menu is left out: {menu} is not there')
    if 'shapes' in what:
        for n, w, shape in (('21', 3440, 3440 / 1440), ('32', 5120, 32 / 9)): bad += E.run(x, *match, out / f's{n}', 1440, f'{w}x1440', shape, '0.25', '0.5', '1', '1.25', '2', *check) != 0
    if 'turns' in what: bad += E.run(x, *match, out / 't', 1080, '0x0', 0, *STEPS, *SMALL, 'turns', *check) != 0
    if 'split' in what:
        for p in (2, 4): bad += E.run(x, E.V / f'p{p}.tmxf', E.V / f'p{p}.stages', out / f'p{p}', 1440, '2560x1440', 0, '1', '0.25', '0.5', '1.25', '1.75', *check) != 0
    if 'time' in what: os.environ['TMX_STATS'] = '1'; bad += E.run(x, *match, out / 'z', 2160, '0x0', 0, *(a[a.index('--steps') + 1].split(',') if '--steps' in a else [*SMALL, *STEPS]), 'time') != 0
    print('all right' if not bad else 'WRONG'); return bad
if __name__ == '__main__': sys.exit(main(sys.argv[1:]) != 0)
