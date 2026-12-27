"""pictures.py: does a place of the game still look as it did? Fixed places, photographed for every test version.
    python pictures.py learn STORE PLACE PICTURE [PICTURE ..]        what is right, looked at by somebody: 3 or more from different starts, so that it knows what moves by itself
    python pictures.py compare STORE NEW_FOLDER [--sheet OUT.jpg]    NEW_FOLDER/PLACE.png (or PLACE_1.png, PLACE_2.png ..) against it; places without a new picture count as failed
    python pictures.py --self-test
A picture is cut into 32 x 18 fields. Of each field: its colour, how light it is, and how much fine drawing is in it. What lies outside of all that the good pictures showed there, and a margin, is different.
A place fails when more than 3 % of the fields are different, or when a block of 6 or more lies together (a missing sign, a black shadow). The sheet shows: as it was, as it is, where.
A different picture is no fault yet: somebody looks at the sheet. A change that was wanted: learn again. The pictures of a game never leave this PC (STORE lies outside of the kit)."""
import json, re, sys; from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
X, Y, S = 32, 18, 20
def fields(p):
    a = np.asarray(Image.open(p).convert('RGB').resize((X * S, Y * S), Image.BOX)).astype(np.float32); b = a.reshape(Y, S, X, S, 3); c = b.mean((1, 3)); g = a.mean(2); e = np.zeros_like(g); e[:, 1:] += np.abs(np.diff(g, axis=1)); e[1:] += np.abs(np.diff(g, axis=0)); return np.concatenate([c, e.reshape(Y, S, X, S).mean((1, 3))[..., None] * 2], 2)      # red, green, blue, drawing
def learn(store, place, pics):
    d = Path(store) / place; d.mkdir(parents=True, exist_ok=True); F = np.stack([fields(p) for p in pics]); np.savez_compressed(d / 'fields.npz', low=F.min(0), high=F.max(0), n=len(pics)); im = Image.open(pics[0]).convert('RGB'); im.thumbnail((960, 540)); im.save(d / 'good.jpg', quality=88); print(f'{place}: {len(pics)} pictures' + ('' if len(pics) > 2 else ', FEW: what moves by itself is not known'))
def blocks(bad):                                                       # the largest number of different fields that touch each other
    seen = np.zeros_like(bad); most = 0
    for y, x in zip(*np.nonzero(bad)):
        if seen[y, x]: continue
        q = [(y, x)]; seen[y, x] = True; n = 0
        while q:
            a, b = q.pop(); n += 1
            for c, d in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                if 0 <= c < Y and 0 <= d < X and bad[c, d] and not seen[c, d]: seen[c, d] = True; q.append((c, d))
        most = max(most, n)
    return most
def judge(d, p):
    r = np.load(Path(d) / 'fields.npz'); f = fields(p); room = 10 + .5 * (r['high'] - r['low']); bad = ((f < r['low'] - room) | (f > r['high'] + room)).any(2); share, block = float(bad.mean()), blocks(bad); return share > .03 or block >= 6, share, block, bad
def compare(store, new, sheet=None):
    R = []; places = sorted(p.name for p in Path(store).iterdir() if (p / 'fields.npz').exists())
    for n in places:
        N = [p for p in sorted(Path(new).iterdir()) if re.fullmatch(re.escape(n) + r'(?:_\d+)?\.(?:png|jpg)', p.name)]
        if not N: print(f'  {n}: NO PICTURE'); R.append((n, None, None)); continue
        J = [(judge(Path(store) / n, p), p) for p in N]; (no, share, block, bad), p = min(J, key=lambda j: j[0][1]); print(f'  {n}: {"DIFFERENT" if no else "as before"}, {share * 100:.1f} % of the fields, the largest block {block}'); R.append((n, (no, bad), p))      # of several new pictures the best counts
    wrong = [r for r in R if r[1] is None or r[1][0]]
    if sheet and (W := [r for r in wrong if r[1]]):
        im = Image.new('RGB', (3 * 480, 290 * len(W)), (20, 20, 20)); q = ImageDraw.Draw(im)
        for i, (n, (no, bad), p) in enumerate(W):
            a = Image.open(Path(store) / n / 'good.jpg').resize((480, 270)); b = Image.open(p).convert('RGB').resize((480, 270)); c = Image.blend(b, Image.new('RGB', b.size), .5); m = ImageDraw.Draw(c); [m.rectangle((x * 15, y * 15, x * 15 + 14, y * 15 + 14), outline=(255, 90, 40)) for y, x in zip(*np.nonzero(bad))]; [im.paste(z, (k * 480, i * 290 + 20)) for k, z in enumerate((a, b, c))]; q.text((6, i * 290 + 4), f'{n}: as it was | as it is | where', fill=(230, 230, 230))
        im.save(sheet, quality=88); print('sheet:', sheet)
    print(f'{len(R) - len(wrong)} of {len(R)} places look as before'); return 2 if not R else bool(wrong)
def self_test():
    import tempfile; d = Path(tempfile.mkdtemp()); g = np.random.default_rng(1); base = np.kron(g.integers(40, 200, (18, 32, 3)), np.ones((40, 40, 1))).astype(np.int32)
    def pic(n, f=lambda a: a, k=0): a = base.copy(); a[100:140, 200 + k * 9:260 + k * 9] = 255; a = np.clip(f(a) + g.integers(-6, 7, a.shape), 0, 255).astype(np.uint8); p = d / n; p.parent.mkdir(exist_ok=True); Image.fromarray(a).save(p); return p
    def black(a): a[400:560, 800:1000] = 0; return a
    learn(d / 's', 'yard', [pic(f'g/{i}.png', k=i) for i in range(4)]); learn(d / 's', 'hall', [pic(f'g/{i}.png', k=i) for i in range(4)]); run = lambda n: compare(d / 's', d / n, d / f'{n}.jpg')
    pic('ok/yard.png', k=2); pic('ok/hall_1.png', k=1); pic('hole/yard.png', black); pic('hole/hall.png'); pic('tint/yard.png', lambda a: a * np.array([1, .7, 1])); pic('tint/hall.png'); pic('less/yard.png')
    ok = [not run('ok'), run('hole') == 1, (d / 'hole.jpg').exists(), run('tint') == 1, run('less') == 1, not (d / 'ok.jpg').exists(), compare(d / 'g', d / 'ok') == 2]; print(f'{sum(map(bool, ok))} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; opt = lambda n, d: a[a.index(n) + 1] if n in a else d
    if '--self-test' in a: sys.exit(self_test())
    if a[:1] == ['learn'] and len(a) > 3: learn(a[1], a[2], a[3:]); sys.exit(0)
    if a[:1] == ['compare'] and len(a) > 2: sys.exit(compare(a[1], a[2], opt('--sheet', None)))
    print(__doc__); sys.exit(2)
