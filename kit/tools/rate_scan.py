"""rate_scan.py: finds what a game moves by pictures instead of by time, without knowing where to look (rule 5.2).
    python rate_scan.py sample PID OUT.npz [--seconds 7] [--every 0.35]      reads the console's memory of a running port again and again (only reads) and keeps every word that changes
    python rate_scan.py compare SLOW.npz FPS FAST.npz FPS [--all] [--known FILE]      the same place at two picture rates, for instance 30 and 120
    python rate_scan.py --self-test
How: a fog that moves by time covers the same way in a second at 30 and at 120; one that moves by pictures covers four times as much. The two runs stand at the same place, nothing is pressed, and each is sampled twice as long as the slowest thing needs.
What it says: the words whose steady change in a second grows with the picture rate, neighbours together, with the step in one picture (0.0333 = somebody adds 1/30 each time). Plain counters of pictures are counted and left out (--all shows them; a counter can be wrong too, when the game waits for "every 30th"). What is right for another reason: its address into --known, one a line with a word why.
What it cannot see: things that move only while something is pressed or happens (sample while the automatic player does the same), what lies at another address in the second run (--shift finds blocks that moved as a whole is not built yet), and what is worked out on the SPUs without being stored.
Where it is written: TMX_WATCH, or the writes to that address in the translated code."""
import re, sys, time; from pathlib import Path
import numpy as np
LOW, HIGH = 0x10000, 0xC0000000
def sample(pid, out, seconds, every):
    sys.path.insert(0, str(Path(__file__).resolve().parent)); from guest import Guest
    g = Guest(int(pid)); R = []
    for a, n in g.regions:
        if a >= LOW and a < HIGH:
            for o in range(0, n, 1 << 22): R.append((a + o, min(1 << 22, n - o)))
    def take(): return [(time.perf_counter(), g.o.read(a, n)) for a, n in R]
    first = take(); time.sleep(every); masks = []; second = take(); time.sleep(every); third = take()
    for (t, x), (u, y), (v, z), (a, n) in zip(first, second, third, R):
        if not len(x) == len(y) == len(z) == n: masks.append(np.zeros(0, np.int64)); continue
        p, q, r = (np.frombuffer(b[:n // 4 * 4], '>u4') for b in (x, y, z)); masks.append(np.nonzero((p != q) & (q != r))[0])      # changed twice: steady things do, a value that was set once does not
    S = [first, second, third]; end = time.perf_counter() + seconds - 2 * every
    def few(s): return [(t, np.frombuffer(b[:n // 4 * 4], '>u4')[m].astype(np.uint32) if len(b) == n else np.zeros(len(m), np.uint32)) for (t, b), m, (a, n) in zip(s, masks, R)]
    S = [few(s) for s in S]; del first, second, third
    live = [i for i, m in enumerate(masks) if len(m)]
    while time.perf_counter() < end:
        time.sleep(every); s = [(0.0, np.zeros(len(m), np.uint32)) for m in masks]
        for i in live: a, n = R[i]; t = time.perf_counter(); b = g.o.read(a, n); s[i] = (t, np.frombuffer(b[:n // 4 * 4], '>u4')[masks[i]].astype(np.uint32) if len(b) == n else np.zeros(len(masks[i]), np.uint32))
        S.append(s)
    at = np.concatenate([a + 4 * m for (a, n), m in zip(R, masks)]).astype(np.uint32); v = np.stack([np.concatenate([x for t, x in s]) for s in S]); t = np.stack([np.concatenate([np.full(len(m), t) for (t, x), m in zip(s, masks)]) for s in S]).astype(np.float64)
    np.savez_compressed(out, at=at, v=v, t=(t - t.min()).astype(np.float32)); print(f'{len(S)} samples of {sum(n for a, n in R) >> 20} MB, {len(at)} words change all the time'); return 0
def steady(v, t):                                                      # the change in a second and how even it is; both readings of a word: a number with a point and a whole one
    out = {}; dt = np.diff(t.astype(np.float64), axis=0); dt[dt <= 0] = np.nan
    import warnings; warnings.simplefilter('ignore', RuntimeWarning)
    with np.errstate(all='ignore'):
        f = v.view(np.float32).astype(np.float64); f[~np.isfinite(f) | (np.abs(f) > 1e9) | ((np.abs(f) < 1e-12) & (f != 0))] = np.nan
        for name, x in (('float', f), ('int', v.astype(np.int64).astype(np.float64))):
            d = np.diff(x, axis=0)
            if name == 'int': d = np.where(np.abs(d) > 1 << 24, np.nan, d)
            r = d / dt; m = np.nanmedian(r, axis=0); w = np.nanmedian(np.abs(r - m), axis=0); some = np.mean(np.isfinite(r) & (d != 0), axis=0)      # the middle: a value that runs round and begins again does not disturb
            out[name] = (m, np.where((m != 0) & (some > .7), w / np.abs(m), 9.))
    return out
def compare(a, fa, b, fb, all_=False, known=()):
    A, B = np.load(a), np.load(b); both, i, j = np.intersect1d(A['at'], B['at'], return_indices=True); x, y = steady(A['v'][:, i], A['t'][:, i]), steady(B['v'][:, j], B['t'][:, j]); want = fb / fa; F = []; by_time = 0; taken = np.zeros(len(both), bool)
    for kind in ('float', 'int'):
        (ma, ea), (mb, eb) = x[kind], y[kind]
        with np.errstate(all='ignore'): ratio = mb / ma
        good = (ea < .25) & (eb < .25) & ~taken; by_time += int((good & (np.abs(ratio - 1) < .15)).sum()); hit = good & (np.abs(ratio / want - 1) < .15); taken |= good
        F += [(int(both[k]), kind, ma[k] / fa, ratio[k]) for k in np.nonzero(hit)[0]]
    F.sort(); G = []; ones = [h for h in F if h[1] == 'int' and abs(abs(h[2]) - round(abs(h[2]))) < .06 and round(abs(h[2])) in (1, 2)]      # plus or minus one or two in each picture: somebody counts pictures or half pictures
    for h in F:
        if h[0] in known or not all_ and h in ones: continue
        if G and h[0] - G[-1][-1][0] <= 64 and h[1] == G[-1][0][1]: G[-1].append(h)
        else: G.append([h])
    print(f'{len(both)} words change in both runs; steady and by time: {by_time}; grow with the picture rate (x{want:.2f}): {len(F)}; {len(ones)} of them only count pictures' + ('' if all_ else ' (shown with --all)') + f'; TO LOOK AT: {sum(len(g) for g in G)} in {len(G)} places')
    G.sort(key=lambda g: (g[0][1] != 'float', -len(g)))
    for g in G[:None if all_ else 40]: s = sorted({f'{h[2]:.6g}' for h in g}); print(f'  {g[0][0]:08X}{f"..{g[-1][0]:08X}" if len(g) > 1 else "":10s} {g[0][1]:5s} {len(g):4d} words, in one picture {", ".join(s[:4])}{" .." if len(s) > 4 else ""}')
    return F
def self_test():
    import tempfile; d = Path(tempfile.mkdtemp()); T = np.arange(20) * .35
    def run(fps, f): t = T + np.random.default_rng(fps).uniform(0, .02, 20); n = np.floor(t * fps); c = [(t * 2.5) % 1, (n * .01) % 1, n, t * 90 // 1, np.sin(t * 3), 5 + n * -.002, t * .5 + 100]; ints = (2, 3); v = np.stack([x.astype(np.uint32) if k in ints else x.astype(np.float32).view(np.uint32) for k, x in enumerate(c)], 1); np.savez(d / f, at=np.arange(7, dtype=np.uint32) * 256 + 0x20000, v=v, t=np.repeat(t[:, None], 7, 1).astype(np.float32))
    run(30, 'a.npz'); run(120, 'b.npz'); F = compare(d / 'a.npz', 30, d / 'b.npz', 120); got = [(h[0] - 0x20000) // 256 for h in F]; ok = [sorted(got) == [1, 2, 5], abs(dict((h[0], h[2]) for h in F)[0x20100] - .01) < 1e-3, compare(d / 'a.npz', 30, d / 'a.npz', 120) == []]; print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
def main(a):
    sys.stdout.reconfigure(encoding='utf-8'); opt = lambda n, d: float(a[a.index(n) + 1]) if n in a else d
    if '--self-test' in a: return self_test()
    if a[:1] == ['sample'] and len(a) > 2: return sample(a[1], a[2], opt('--seconds', 7), opt('--every', .35))
    if a[:1] == ['compare'] and len(a) > 4:
        known = {int(l.split()[0], 16) for l in Path(a[a.index('--known') + 1]).read_text('utf8').split('\n') if re.match(r'[0-9A-Fa-f]{5,8}\b', l)} if '--known' in a else set(); compare(a[1], float(a[2]), a[3], float(a[4]), '--all' in a, known); return 0
    print(__doc__); return 2
if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
