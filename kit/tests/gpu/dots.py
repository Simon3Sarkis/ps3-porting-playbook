"""dots.py FOLDER [FOLDER ..]    motion blur at an internal resolution of 25 %: rows of dots, two small pixels apart, where fast things are blurred. FOLDER: pictures of 1920x1080 from a match at 25 % (shot_*.png, 30 or more, driving).
Counted: places where eight small pixels in a row go up and down in turn. Measured on 24 December 2026, 49 pictures each: a step every two pixels 64 a picture, a step every pixel 7. More than 20: wrong."""
import glob, sys, numpy as np
from PIL import Image
S = np.array([1, -1] * 4) / 8.
def dots(f):
    a = np.asarray(Image.open(f).convert('RGB').resize((480, 270), Image.BOX)).astype(float).mean(2); n = 0
    for b in (a, a.T):
        w = np.lib.stride_tricks.sliding_window_view(b, 8, axis=1); up = np.diff(w, axis=2) * np.array([1, -1, 1, -1, 1, -1, 1]); p = (np.abs((w * S).sum(2)) > 1.5) & ((up > 1).all(2) | (up < -1).all(2)); n += (p if b is a else p.T)[45:190, 75:-60].sum()          # without the signs at the edges
    return n
if __name__ == '__main__':
    bad = 0
    for d in sys.argv[1:]: F = sorted(glob.glob(d + '/shot_*.png')); F = [f for f in F if 80 <= float(f.split('shot_')[1].split('s')[0])]; n = np.mean([dots(f) for f in F]) if F else 99; bad += n > 20; print('WRONG' if n > 20 else 'right', d, f'{len(F)} pictures, {n:.1f} places with dots a picture')
    sys.exit(bad != 0)
