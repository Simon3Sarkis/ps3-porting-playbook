"""Does a speed run count, and what did it measure?   python speed.py FILE... [--pc | --deck] [--from S --to S] [--with NAME[=VALUE]]... [--goal LOWEST[,AVERAGE]] [--least S] [--self-test]
FILE: what the game wrote with TMX_MEASURE=FILE (runtime/src/measure.cpp). The same place several times: give all files, they are judged one by one and then together.
A run counts only if ALL of this is so; otherwise its numbers are not printed, so that nobody passes them on:
  the game's own clock ran as fast as the real one (whole stretch within 1.5 %, each second within 10 %); a game without a clock (game.clock) does not count at all
  every switch that game.txt gives a player was there with the same value, and no switch that a player does not have (--with NAME: that one is what the run is about, and is named in the result)
  somebody was in play all the time, nobody died, nothing was loaded (the game has to tell both: measure_note(); in_play false counts too), no picture was saved
  --pc: 3840x2160, scale 1, no upscaler, no limit, no vsync. --deck: no limit, no vsync; the rest is named
--from, --to: seconds after play began (else: all of it, without the first two). At least 20 s are needed (--least).
Exit: 0 all count (and the goal is reached, if one was given), 1 the goal is missed, 2 a run does not count."""
import bisect, os, sys
from pathlib import Path
# switches that only watch, name files, or press buttons: they change nothing a player would see or feel
FREE = set('TMX_MEASURE TMX_LOG TMX_USER TMX_CACHE TMX_DISC TMX_UPDATE TMX_CODE TMX_SHADER_STORE TMX_HIDDEN_WINDOW TMX_SECONDS TMX_GPU TMX_PRESS TMX_PRESS_PADS TMX_VIBRATION TMX_TIMES TMX_EACH_SECOND TMX_LEVEL TMX_SHOT TMX_SHOT_AT TMX_SHOT_WINDOW TMX_SHOT_ASK TMX_STATS TMX_GAME_LOG TMX_SKIP_INTRO TMX_SOUND TMX_VOLUME TMX_STARTED TMX_SMALL_ONE TMX_NO_NEWS TMX_WINDOW_AT TMX_PROGRAM TMX_PARAMETERS TMX_WHERE TMX_CURTAIN TMX_HANDOVER TMX_ROUND'.split())
SPOILS = ('died', 'picture taken', 'loading', 'level ')
class No(Exception): pass
def read(f):
    s, o, e, x, p, n, at = {}, {}, {}, '', [], [], None
    try: L = Path(f).read_text('utf8', 'replace').split('\n')
    except OSError as why: raise No(f'the file is not there ({why.strerror})')
    if L[0] != 'tmx speed 1': raise No('not a file of TMX_MEASURE')
    for l in L[1:-1]:                                                   # the last line may be cut off: it is not used
        k, _, r = l.partition(' ')
        if k in 'soe' and k: a, _, b = r.partition('='); {'s': s, 'o': o, 'e': e}[k][a] = b
        elif k == 'x': x = r
        elif k == 'n': a, _, b = r.partition(' '); n.append((int(a) / 1e6, b)); at = n[0][0] if at is None else at
        elif k == 'p': a, b, c = r.split(); at += int(a) / 1e6; p.append((at, int(a) / 1000, int(b), float(c)))
    if len(p) < 50: raise No(f'only {len(p)} pictures')
    return s, o, e, x, p, n
def judge(f, a):
    s, o, e, x, p, n = read(f); why = []; told = []; told += [f'with {k}={e.get(k, "-")}' for k, v in a['with'].items()]
    for k, v in s.items():
        if k not in a['with'] and e.get(k) != v: why.append(f'{k} is {e.get(k, "missing")}, every player has {v}')
    for k, v in e.items():
        if k in s or k in o or k in FREE or k in a['with']: continue
        why.append(f'{k}={v}: no player has this switch')
    for k, v in a['with'].items():
        if v is not None and e.get(k) != v: why.append(f'{k} should be {v}, it was {e.get(k, "missing")}')
    now = {**o, **{k: v for k, v in e.items() if k in o}}; free = now.get('TMX_FPS', '').lower(); told += [f'{k[4:].lower()} {v}' for k, v in now.items() if v != o[k] and k not in FREE and k not in ('TMX_FPS', 'TMX_VSYNC')]
    if (a['pc'] or a['deck']) and free not in ('unlimited', '0'): why.append(f'a limit of {free} pictures a second')
    if (a['pc'] or a['deck']) and now.get('TMX_VSYNC', '0') != '0': why.append('vsync was on')
    if a['pc']:
        r = now.get('TMX_RESOLUTION', '').lower(); u = now.get('TMX_UPSCALING', 'off').lower()
        if r not in ('3840x2160', '2160', '2160p', '4k'): why.append(f'the picture was {r or "?"}, not 3840x2160')
        if u not in ('off', 'none', '0', ''): why.append(f'an upscaler was on ({u})')
        try: z = float(now.get('TMX_SCALE', '1'))
        except ValueError: z = 0
        if z != 1: why.append(f'the scale was {now.get("TMX_SCALE")}, not 1')
    if any(q[2] & 4 for q in p): raise No('; '.join(why + ['the game does not say whether somebody plays (game.in_play)']))
    first = next((q[0] for q in p if q[2] & 1), None)
    if first is None: raise No('; '.join(why + ['nobody was ever in play']))
    lo = first + (a['from'] if a['from'] is not None else 2); last = max(q[0] for q in p if q[2] & 1); hi = first + a['to'] if a['to'] is not None else last
    if a['to'] is not None and p[-1][0] < hi - 1: why.append(f'the run ended {hi - p[-1][0]:.0f} s too early')
    w = [q for q in p if lo < q[0] <= hi]
    if not w or w[-1][0] - lo < a['least']: raise No('; '.join(why + [f'only {(w[-1][0] - lo) if w else 0:.0f} s of play, {a["least"]:g} are needed']))
    out = sum(q[1] for q in w if q[2] & 3 != 1) / 1000
    if out > 0: why.append(f'{out:.1f} s of it were not play (a menu, a film, a pause, loading)')
    for t, text in n:
        if lo - 1 < t <= hi and text.startswith(SPOILS): why.append(f'{text}, {t - first:.0f} s after play began')
    if any(q[3] < 0 for q in w): why.append('the game does not tell its own clock (game.clock), so nobody knows whether it ran too fast')
    else:
        real, game = w[-1][0] - w[0][0], (w[-1][3] - w[0][3]) / 1000
        if abs(game / real - 1) > .015: why.append(f'THE GAME RAN AT {100 * game / real:.0f} % OF ITS SPEED')
        else:
            i, worst = 0, 0
            for j in range(len(w)):
                while w[j][0] - w[i][0] >= 1:
                    g = (w[j][3] - w[i][3]) / 1000 / (w[j][0] - w[i][0]); worst = g if abs(g - 1) > abs(worst - 1 if worst else 0) else worst; i += 1
            if worst and abs(worst - 1) > .1: why.append(f'in one second the game ran at {100 * worst:.0f} % of its speed')
    if why: raise No('; '.join(dict.fromkeys(why)))
    q = [b for _, b, _, _ in w]; t = [0.0]
    for b in q: t.append(t[-1] + b / 1000)
    def at(v): i = min(max(bisect.bisect_left(t, v), 1), len(t) - 1); return i - 1 + (v - t[i - 1]) / (t[i] - t[i - 1])
    z = sorted(q, reverse=True); k = max(1, len(q) // 100)              # rule 5.13: the slowest second wherever it begins or ends
    return dict(average=1000 * len(q) / sum(q), second=min(at(v + 1) - at(v) for v in t + [v - 1 for v in t] if 0 <= v <= t[-1] - 1), low=1000 * k / sum(z[:k]), longest=z[0], hitches=sum(b > 33.4 for b in q), seconds=t[-1], told=told)
def main(v):
    a = {'pc': False, 'deck': False, 'from': None, 'to': None, 'with': {}, 'goal': None, 'least': 20.0}; F = []; i = iter(v)
    for x in i:
        if x in ('--pc', '--deck'): a[x[2:]] = True
        elif x in ('--from', '--to', '--least'): a[x[2:]] = float(next(i))
        elif x == '--with': k, eq, b = next(i).partition('='); a['with'][k] = b if eq else None
        elif x == '--goal': a['goal'] = [float(y) for y in next(i).split(',')]
        elif x.startswith('--'): sys.exit(f'{x} is not known\n\n{__doc__}')
        else: F.append(x)
    if not F: sys.exit(__doc__)
    good = []; bad = 0
    for f in F:
        n = os.path.basename(f) if os.path.basename(f) != 'speed.txt' else os.path.basename(os.path.dirname(os.path.abspath(f)))
        try: r = judge(f, a)
        except No as why: bad += 1; print(f'{n:26} DOES NOT COUNT: {why}'); continue
        good.append(r); print(f'{n:26} average {r["average"]:6.1f} FPS  slowest second {r["second"]:6.1f}  slowest 1 % {r["low"]:6.1f}  longest {r["longest"]:5.1f} ms, over 33 ms: {r["hitches"]}  ({r["seconds"]:.0f} s){"  [" + ", ".join(r["told"]) + "]" if r["told"] else ""}')
    if len(good) > 1:
        A = [r['average'] for r in good]; S = [r['second'] for r in good]; print(f'{len(good)} runs: average {min(A):.1f} to {max(A):.1f}, slowest second {min(S):.1f} to {max(S):.1f}. Runs of the same program differ by that much: a smaller gain is none')
    if bad: print(f'{bad} of {len(F)} do not count'); return 2
    if a['goal']:
        g = a['goal']; ok = min(r['second'] for r in good) >= g[0] and (len(g) < 2 or min(r['average'] for r in good) >= g[1]); print('the goal is ' + (('reached' if len(good) > 1 else 'reached in one run; one run is no proof') if ok else 'missed')); return 0 if ok else 1
    return 0
def self_test():
    import contextlib, io, tempfile
    d = Path(tempfile.mkdtemp()); base = dict(s=['TMX_RELAY=1'], o=['TMX_FPS=30', 'TMX_VSYNC=1', 'TMX_RESOLUTION=1280x720', 'TMX_UPSCALING=off', 'TMX_SCALE=1'], e=['TMX_RELAY=1', 'TMX_FPS=unlimited', 'TMX_VSYNC=0', 'TMX_RESOLUTION=3840x2160', 'TMX_LOG=x']); bad = []
    def make(speed=1.0, notes=(), step=5000, seconds=40, flags=1, clock=True, slow=None, **c):
        h = {**base, **c}; L = ['tmx speed 1'] + [f'{k} {x}' for k in 'soe' for x in h[k]] + ['x tmx.exe', 'n 1000000 begins']; t = 1000000; g = 0.0; N = sorted(notes)
        while t < 1000000 + seconds * 1e6:
            u = slow[2] if slow and slow[0] <= (t - 1e6) / 1e6 < slow[1] else step; t += u; g += u / 1000 * speed; L.append(f'p {u} {flags} {g if clock else -1:.3f}')
            while N and N[0][0] * 1e6 + 1e6 <= t: L.append(f'n {t} {N.pop(0)[1]}')
        f = d / 'speed_x.txt'; f.write_text('\n'.join(L) + '\np 1'); return str(f)
    def want(name, code, text, f, *v):
        b = io.StringIO()
        with contextlib.redirect_stdout(b): r = main([f, *v])
        if r != code or text not in b.getvalue(): bad.append(f'{name}: {r}, {b.getvalue().strip()}')
        if code == 2 and 'FPS' in b.getvalue(): bad.append(f'{name}: a number was told although the run does not count')
    want('good', 0, 'average  200.0', make(), '--pc'); want('goal', 0, 'reached', make(), '--pc', '--goal', '120'); want('goal missed', 1, 'missed', make(slow=(20, 22, 10000)), '--pc', '--goal', '120'); want('the slowest second', 0, 'slowest second  100.0', make(slow=(20, 22, 10000)), '--pc')
    want('too fast', 2, '200 % OF ITS SPEED', make(speed=2), '--pc'); want('a little too fast', 2, '103 %', make(speed=1.03), '--pc'); want('no clock', 2, 'own clock', make(clock=False), '--pc'); want('died', 2, 'died', make(notes=[(20, 'died')]), '--pc'); want('died before', 0, 'average', make(notes=[(3, 'died')]), '--pc', '--from', '10')
    want('picture', 2, 'picture taken', make(notes=[(39, 'picture taken')]), '--pc'); want('switch missing', 2, 'every player has 1', make(e=base['e'][1:]), '--pc'); want('switch otherwise', 2, 'TMX_RELAY is 0', make(e=['TMX_RELAY=0'] + base['e'][1:]), '--pc'); want('that is the question', 0, 'with TMX_RELAY=0', make(e=['TMX_RELAY=0'] + base['e'][1:]), '--pc', '--with', 'TMX_RELAY=0')
    want('foreign switch', 2, 'no player has', make(e=base['e'] + ['TMX_MAGIC=1']), '--pc'); want('limit', 2, 'limit of 60', make(e=[x.replace('unlimited', '60') for x in base['e']]), '--pc'); want('size', 2, 'not 3840x2160', make(e=[x for x in base['e'] if 'RESOL' not in x]), '--pc'); want('upscaler', 2, 'upscaler', make(e=base['e'] + ['TMX_UPSCALING=dlss']), '--pc')
    want('menu', 2, 'nobody', make(flags=0), '--pc'); want('pause', 2, 'not play', make(flags=3), '--pc'); want('no play told', 2, 'in_play', make(flags=4), '--pc'); want('short', 2, 'needed', make(seconds=12), '--pc'); want('ended early', 2, 'too early', make(), '--pc', '--to', '60'); want('no file', 2, 'not there', str(d / 'none.txt'))
    import shutil; shutil.rmtree(d); print('\n'.join(bad) if bad else 'all 23 cases right'); return 1 if bad else 0
if __name__ == '__main__': sys.exit(self_test() if '--self-test' in sys.argv else main(sys.argv[1:]))
