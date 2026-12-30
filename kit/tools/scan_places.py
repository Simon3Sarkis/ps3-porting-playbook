"""scan_places.py: visits every place of a list by itself, looks all around, measures, and says which are the heaviest. It sees places, not fights.
    python scan_places.py GAME.py OUT [--places 20/0,20/1 | all] [--sizes small,4k] [--minutes 9] [--steps 8] [--worst 5:dlss] [--stay PLACE:SECONDS] [--pictures N] [--with OLD.json]
    python scan_places.py --table OUT [--top 15] [--with OLD.json]        the ranking of what is there; with OLD.json also what became slower or faster since that scan
    python scan_places.py --self-test
GAME.py is what a game brings (docs/SCAN_PLACES.md): its places, how it is started, how the view is turned, how to know that somebody plays.
Ends by itself after --minutes and goes on where it stopped when it is called again with the same OUT: exit 3 there is more to do, 0 all done, 2 nothing could be measured. Put it behind the PC's queue, one call for each turn.
--sizes: names from the game's SIZES. A small picture shows what the processor needs, a large one what the card needs. --worst N:SIZE,..: afterwards the N heaviest places of the first size once more in other ways, above all with an upscaler (some work of the drawing thread exists only then).
--calm N: a place that was measured while other programs kept more than N processors busy (8) is measured again, at most three times, and the calmest counts; what stays above is marked with !. --stay: remains at one place, in slices of 10 s: does it get slower with time? --pictures N: at the end small pictures (jpg) of the N worst places, for which they are started once more.
A new scan: a new OUT. OUT/scan.json holds everything (keep it for a later --with), OUT/ranking.txt the table. The folders of the runs are deleted, except their log when a place failed.
How a place is measured: the first 4 s of play do not count; then --steps directions, each 1 s level, 0.5 s up and 0.5 s down (0.3 s after each turn do not count); then back to the slowest direction for 3 s and more, until a whole line of statistics of the log lies inside: its numbers (draws, card, threads) are those of the table. "round" is what the first look there gave: much less than "again" means something passed by.
These are numbers for finding places. The number that is told to somebody comes from speed.py, alone on the PC (this tool turns the view, helps the player to live and may run beside others: "beside" says how many processors others had busy)."""
import argparse, bisect, ctypes as C, importlib.util, json, os, re, shutil, sys, time; from pathlib import Path
UP, FIRST, SETTLE = 20, 4.0, .3
class Watch:
    """What the running game writes: pictures (TMX_MEASURE) and statistics (TMX_STATS=1), both brought to this script's clock"""
    def __init__(s, run): s.run = run; s.sp = s.lp = 0; s.sr = s.lr = b''; s.end = []; s.out = []; s.sum = 0.; s.lag = 9e9; s.flips = {}; s.stat = []; s.shift = None; s.upscaler = ''; s.t0 = time.time()
    @staticmethod
    def more(path, at, rest):
        try:
            with open(path, 'rb') as f: f.seek(at); d = f.read()
        except OSError: return at, rest, []
        l = (rest + d).split(b'\n'); return at + len(d), l[-1], [x.decode('utf8', 'replace') for x in l[:-1]]
    def log(s):
        s.lp, s.lr, L = s.more(s.run.log, s.lp, s.lr); now = time.time()
        for l in L:
            m = re.match(r'\s*(\d+\.\d+) \S+\s+(.*)', l)
            if not m: continue
            t, x = float(m[1]), m[2]; s.lag = min(s.lag, now - t)
            if x.startswith('upscaling: ') and 'chosen' not in x: s.upscaler = x[11:]      # what really runs: a chosen DLSS without its files becomes FSR 3
            if n := re.match(r'flip (\d+), screen', x): s.flips[int(n[1])] = t
            elif n := re.match(r"a flip takes ([\d.]+) ms: the queue's thread waits ([\d.]+) for labels, ([\d.]+) for commands, ([\d.]+) for the screen, works ([\d.]+); draws (\d+), passes (\d+), new pipelines (\d+)", x): s.stat.append(dict(t=t, ms=float(n[1]), labels=float(n[2]), commands=float(n[3]), screen=float(n[4]), works=float(n[5]), draws=int(n[6]), passes=int(n[7]), new=int(n[8])))
            elif s.stat and (n := re.match(r'the graphics card works ([\d.]+) ms', x)): s.stat[-1]['card'] = float(n[1])
            elif s.stat and x.startswith('threads at work'): s.stat[-1] |= {k: float(v) for k, v in re.findall(r'\b(main|graphics) ([\d.]+)', x)}
    def rough(s):
        """a program older than TMX_MEASURE: only the 300 pictures of each line of statistics, spread evenly. The average is right, the longest picture is not known, and whether it was play neither"""
        s.log(); s.shift = s.lag; s.end = [x['t'] - x['ms'] * (299 - i) / 1000 for x in s.stat for i in range(300)]
    def pictures(s):
        if not s.run.speed.exists(): return s.rough()
        s.sp, s.sr, L = s.more(s.run.speed, s.sp, s.sr)
        for l in L:
            if l.startswith('p '): _, us, flags, _ = l.split(); s.sum += int(us) / 1e6; s.end.append(s.sum); int(flags) & 7 not in (1, 4, 5) and s.out.append(s.sum)
        s.log(); k = [t - s.end[n - 1] for n, t in s.flips.items() if n <= len(s.end)]
        if k: s.shift = sorted(k[-9:])[len(k[-9:]) // 2] + s.lag       # the counted time of a picture + shift = this script's clock
    def window(s, a, b):
        """FPS, longest picture and the number of long ones between two moments; None if more than a tenth of it was not play (a menu, a page to read, a film)"""
        if s.shift is None: return None
        i, j = bisect.bisect_left(s.end, a - s.shift), bisect.bisect_right(s.end, b - s.shift); w = s.end[i:j]
        if len(w) < 3 or bisect.bisect_right(s.out, w[-1]) - bisect.bisect_left(s.out, w[0]) > .1 * len(w): return None      # single pictures may be told wrongly by a second thread of the game
        d = [(y - x) * 1000 for x, y in zip(w, w[1:])]; mid = sorted(d)[len(d) // 2]; return dict(fps=round(1000 * len(d) / sum(d), 1), longest=round(max(d), 1), long=sum(x > max(3 * mid, 16) for x in d))
    def lines(s, a, b): return [x for x in s.stat if x['t'] + s.lag <= b and x['t'] + s.lag - x['ms'] * .3 >= a and 'card' in x and 'main' in x]      # 300 pictures lie in one line
def held(x):
    """what held a picture back: whoever was at work for nearly the whole of it"""
    ms = x['ms']; who = {'card': x.get('card', 0), 'drawing thread': max(x['works'], x.get('graphics', 0)), 'game thread': x.get('main', 0)}; k = max(who, key=who.get)
    if x['screen'] > .1 * ms: return 'the limit'
    return k if who[k] >= .85 * ms else f'nobody alone (most: {k})'
class FT(C.Structure): _fields_ = [('l', C.c_uint32), ('h', C.c_uint32)]
def busy():
    """(processors that were idle, seconds; all their seconds) of this PC"""
    if os.name != 'nt': f = [int(x) for x in open('/proc/stat').readline().split()[1:9]]; return (f[3] + f[4]) / 100, sum(f) / 100
    a, b, c = FT(), FT(), FT(); C.windll.kernel32.GetSystemTimes(C.byref(a), C.byref(b), C.byref(c)); v = [(x.h * 2**32 + x.l) / 1e7 for x in (a, b, c)]; return v[0], v[1] + v[2]
class Scan:
    def __init__(s, game, out, a):
        s.g, s.O, s.a = game, out, a; s.f = out / 'scan.json'; out.mkdir(parents=True, exist_ok=True); s.began = time.time(); s.lost = 0
        s.d = json.loads(s.f.read_text('utf8')) if s.f.exists() else dict(game=game.NAME, help=game.HELP, program=str(getattr(game, 'EXE', '')), places={}, stays={}); s.d['help'] = game.HELP; s.d['ways'] = {'program': s.d['program']} | {k: ', '.join(f'{x[4:].lower()} {y}' for x, y in v.items()) for k, v in game.SIZES.items()}
    def save(s): t = s.f.with_suffix('.new'); t.write_text(json.dumps(s.d, indent=1), 'utf8'); os.replace(t, s.f); (s.O / 'ranking.txt').write_text(table(s.d, 999), 'utf8')
    def left(s): return s.a.minutes * 60 - (time.time() - s.began)
    def hold(s, run, w, yaw, pitch, seconds):
        t = time.time()
        while time.time() - t < seconds and run.alive(): run.look(yaw, pitch); w.log(); time.sleep(.04)
        return t, time.time()
    def around(s, run, w, place):
        h = run.where(); level = place.split('/')[0]
        for k, r in s.d['places'].items():                              # a number past the last checkpoint: the game begins at one that was there already
            if 'at' in r and (q := k.split(' ', 1)[1]) != place and q.split('/')[0] == level and sum((x - y)**2 for x, y in zip(r['at'], h['at'])) < 1 and r.get('began', h['yaw']) == h['yaw']: return dict(same=q)
        for _ in range(3):                                              # something that is not play came in between (a page to read): once more
            s.hold(run, w, h['yaw'], 0, FIRST); w.pictures(); looks = []; cpu = run.cpu if hasattr(run, 'cpu') else lambda: None; i0, o0, t0 = busy(), cpu(), time.time()
            for k in range(s.a.steps):
                yaw = round(h['yaw'] + 360 * k / s.a.steps) % 360
                for pitch, sec in (0, 1.), (UP, .5), (-UP, .5): a, b = s.hold(run, w, yaw, pitch, SETTLE + sec); looks.append([a + SETTLE, b, yaw, pitch])
            i1, o1, wall = busy(), cpu(), time.time() - t0; time.sleep(.8); w.pictures(); R = [dict(yaw=y, pitch=p, **r) for a, b, y, p in looks if (r := w.window(a, b))]
            if not run.alive() or len(R) >= .8 * len(looks): break
        if len(R) < .8 * len(looks) or not run.alive(): return None
        slow = min(R, key=lambda r: r['fps']); a, _ = s.hold(run, w, slow['yaw'], slow['pitch'], 3.4); a += .4; L = []
        while run.alive() and time.time() - a < 14 and not (L := w.lines(a, time.time())): s.hold(run, w, slow['yaw'], slow['pitch'], .3)
        b = time.time(); time.sleep(.7); w.pictures(); again = w.window(a, b); here = run.where()
        if not again or not run.playing(): return None
        x = L[-1] if L else {}; r = dict(fps=again['fps'], round=slow['fps'], longest=max(q['longest'] for q in R), long=sum(q['long'] for q in R), best=max(q['fps'] for q in R), yaw=slow['yaw'], pitch=slow['pitch'], at=h['at'], began=h['yaw'], moved=round(sum((p - q)**2 for p, q in zip(h['at'], here['at']))**.5, 1) if here else None, looks=R, when=time.strftime('%Y-%m-%d %H:%M'), held=held(x) if x else '?', upscaler=w.upscaler, rough=not run.speed.exists(), program=str(getattr(s.g, 'EXE', '')), stat={k: v for k, v in x.items() if k != 't'})
        r['checkpoint'] = h.get('checkpoint'); r['busy'] = round((1 - (i1[0] - i0[0]) / max(i1[1] - i0[1], 1e-9)) * os.cpu_count(), 1); r['beside'] = None if o0 is None else round(max(0, r['busy'] - (o1 - o0) / wall), 1); return r
    def visit(s, todo, size):
        """one start of the program, as many places as it can change to"""
        place = todo[0]; run = s.g.Run(s.O / 'runs' / f'{size}_{re.sub(r"[^0-9a-zA-Z]+", "_", place)}_{time.strftime("%H%M%S")}', place, size, max(60, s.left())); w = Watch(run); failed = None
        try:
            ok = run.wait()
            while True:
                r = s.around(run, w, place) if ok else None; key = f'{size} {place}'
                if r and 'same' in r: s.d['places'][key] = r; print(f'{key}: the same place as {r["same"]}', flush=True)
                elif r:
                    was = s.d['places'].get(key, {}); r['tries'] = was.get('tries', 0) + 1; best = r if 'fps' not in was or (r['beside'] or 0) <= (was['beside'] or 0) else dict(was, tries=r['tries']); best['crowded'] = (best['beside'] or 0) > s.a.calm; s.d['places'][key] = best; print(f'{key}: {r["fps"]:.0f} FPS at {r["yaw"]} {r["pitch"]:+d}, held by {r["held"]}, longest {r["longest"]:.0f} ms', flush=True)
                else: failed = 'the program ended' if not run.alive() else 'nobody played'; s.d['places'][key] = dict(failed=failed, tries=s.d['places'].get(key, {}).get('tries', 0) + 1); print(f'{key}: FAILED, {failed}', flush=True)
                s.lost = s.lost + 1 if not r else 0; s.save(); todo = todo[1:]
                if failed or not todo or s.left() < 40 or not hasattr(run, 'go'): break
                place = todo[0]; ok = run.go(place)
                if not ok: break                                        # this one needs a start of its own
        finally: run.close(); keep = failed and run.log.exists() and shutil.copy(run.log, s.O / f'failed_{run.R.name}.txt'); shutil.rmtree(run.R, ignore_errors=True)
    def stay(s, place, seconds, size):
        run = s.g.Run(s.O / 'runs' / f'stay_{time.strftime("%H%M%S")}', place, size, seconds + 120); w = Watch(run)
        try:
            if not run.wait(): print('stay: nobody played'); return
            h = run.where(); known = s.d['places'].get(f'{size} {place}', {}); yaw, pitch = known.get('yaw', h['yaw']), known.get('pitch', 0); s.hold(run, w, yaw, pitch, FIRST); S = []; t0 = time.time()
            while run.alive() and time.time() - t0 < seconds: a, b = s.hold(run, w, yaw, pitch, 10); S.append((a, b, run.memory() if hasattr(run, 'memory') else None))
            time.sleep(.8); w.pictures(); R = []
            for a, b, mb in S:
                x = w.window(a, b); L = w.lines(a, b); mean = lambda k: round(sum(q[k] for q in L) / len(L), 2) if L else None
                if x: R.append(dict(x, s=round(a - t0), mb=mb, draws=mean('draws'), card=mean('card'), main=mean('main'), graphics=mean('graphics')))
            s.d['stays'][f'{size} {place}'] = dict(at=h['at'], yaw=yaw, pitch=pitch, asked=seconds, stood=round(time.time() - t0), slices=R, when=time.strftime('%Y-%m-%d %H:%M')); s.save(); print(stay_told(f'{size} {place}', s.d['stays'][f'{size} {place}']))
        finally: run.close(); shutil.rmtree(run.R, ignore_errors=True)
    def pictures(s, n):
        from PIL import Image
        for key, r in ranked(s.d)[:n]:
            if s.left() < 45: return False
            to = s.O / f'worst_{re.sub(r"[^0-9a-zA-Z]+", "_", key)}.jpg'
            if to.exists(): continue
            size, place = key.split(' ', 1); run = s.g.Run(s.O / 'runs' / f'picture_{time.strftime("%H%M%S")}', place, size, 90); w = Watch(run)
            try:
                if run.wait(): s.hold(run, w, r['yaw'], r['pitch'], 2); q = run.picture(); q and Image.open(q).convert('RGB').resize((640, 360)).save(to, quality=80)
            finally: run.close(); shutil.rmtree(run.R, ignore_errors=True)
        return True
    def all(s):
        L = s.g.PLACES if s.a.places == 'all' else s.a.places.split(','); d = s.d['places']; first = s.a.sizes.split(',')[0]
        def open_(z, p): q = d.get(f'{z} {p}'); return q is None or 'failed' in q and q['tries'] < 2 or q.get('crowded', False) and q['tries'] < 3
        def do(z, L):
            tried = set()                                               # new places first; in one turn no place twice: what was crowded comes again in the next one
            while todo := [p for p in sorted(L, key=lambda p: d.get(f'{z} {p}', {}).get('tries', 0)) if p not in tried and not any('same' in d.get(f'{y} {p}', {}) for y in s.g.SIZES) and open_(z, p)]:
                if s.left() < 75 or hasattr(s.g, 'wait_turn') and not s.g.wait_turn(): return False      # e.g. the person the port is for plays
                tried.add(todo[0]); s.visit(todo, z)
                if s.lost >= 3: print('three places in a row failed: the scan itself is wrong, or the program'); sys.exit(2)
            return not any(open_(z, p) for p in L if not any('same' in d.get(f'{y} {p}', {}) for y in s.g.SIZES))
        for z in s.a.sizes.split(','):
            if not do(z, L): return 3
        if s.a.worst:
            n, more = s.a.worst.split(':'); W = [k.split(' ', 1)[1] for k, r in ranked(s.d) if k.split(' ')[0] == first and k.split(' ', 1)[1] in L][:int(n)]
            for z in more.split(','):
                if not do(z, W): return 3
        if s.a.stay:
            p, n = s.a.stay.split(':'); z = first
            if f'{z} {p}' not in s.d['stays']:
                if s.left() < float(n) + 60: return 3
                s.stay(p, float(n), z)
        if s.a.pictures and not s.pictures(s.a.pictures): return 3
        return 0 if any('fps' in q for q in d.values()) else 2
def ranked(d): return sorted(((k, r) for k, r in d['places'].items() if 'fps' in r), key=lambda q: q[1]['fps'])
def table(d, top):
    L = [f'{d["game"]}: heaviest places first ({d["help"]}; a still view, no fights)', *(f'way "{k}": {v}' for k, v in d.get('ways', {}).items()), f'{"size place":14} {"FPS":>5} {"round":>5} {"best":>5} {"longest":>7} {"long":>4} {"card":>5} {"game":>5} {"draw":>5} {"draws":>5} {"other":>5}  held back by; position, direction']; R = ranked(d)
    for k, r in R[:top]: x = r['stat']; L.append(f'{k:14} {r["fps"]:{4 if r.get("rough") else 5}.0f}{"~" if r.get("rough") else ""} {r["round"]:5.0f} {r["best"]:5.0f} {r["longest"]:7.1f} {r["long"]:4} {x.get("card", 0):5.2f} {x.get("main", 0):5.2f} {x.get("graphics", 0):5.2f} {x.get("draws", 0):5} {r["busy"] if r.get("beside") is None else r["beside"]:5.1f}{"!" if r.get("crowded") else " "} {r["held"]}; {" ".join(f"{v:.0f}" for v in r["at"])}, {r["yaw"]}{r["pitch"]:+d}{"; " + r["upscaler"] if r.get("upscaler") else ""}')
    bad = [f'{k} ({r["failed"]})' for k, r in d['places'].items() if 'failed' in r]; L.append(f'{len(R)} measured, {len(bad)} failed{": " + ", ".join(bad) if bad else ""}. Times in ms a picture; "long": pictures of more than 16 ms and three times the usual, in the whole round; "other": processors that other programs of this PC kept busy (!: too many, the number is too low); ~: a program without TMX_MEASURE, only averages of 300 pictures are known'); return '\n'.join(L + [stay_told(k, r) for k, r in d['stays'].items()]) + '\n'
def stay_told(k, r):
    S = r['slices']
    if not S: return f'stay {k}: nothing measured'
    a, b = S[:6], S[-6:]; f = lambda q: sum(x['fps'] for x in q) / len(q); return f'stay {k}: {r["stood"]} s of {r["asked"]:.0f}; first minute {f(a):.0f} FPS, last minute {f(b):.0f}, slowest 10 s {min(x["fps"] for x in S):.0f}; longest picture {max(x["longest"] for x in S):.1f} ms, long ones {sum(x["long"] for x in S)}; memory {S[0]["mb"]} -> {S[-1]["mb"]} MB'
def compare(d, old):
    R = [(r['fps'] / o['fps'] - 1, k, o['fps'], r['fps']) for k, r in d['places'].items() if 'fps' in r and 'fps' in (o := old['places'].get(k, {}))]; far = sorted(q for q in R if abs(q[0]) > .1)
    return f'{len(R)} places in both scans, {len(far)} changed by more than 10 %' + ''.join(f'\n  {k}: {a:.0f} -> {b:.0f} FPS ({c:+.0%})' for c, k, a, b in far)
def self_test():
    import tempfile
    class Run: pass
    with tempfile.TemporaryDirectory() as t:
        r = Run(); r.log, r.speed = Path(t) / 'log.txt', Path(t) / 'speed.txt'; now = time.time(); w = Watch(r)       # 100 FPS for 6 s, then 50 FPS for 6 s with one picture of 100 ms; the log's clock began 20 s ago, the first picture came 3 s later
        assert Watch(r).window(0, 1) is None; steps = [10000] * 600 + [20000] * 150 + [100000] + [20000] * 149; r.speed.write_text('tmx speed 1\n' + ''.join(f'p {x} 1 0.0\n' for x in steps)); at = [3 + sum(steps[:i + 1]) / 1e6 for i in range(len(steps))]
        line = lambda n, ms, card: f"  {at[n - 1]:.6f} graphics     flip {n}, screen 2 (1280x720)\n  {at[n - 1]:.6f} graphics     a flip takes {ms} ms: the queue's thread waits 0.00 for labels, 0.03 for commands, 0.00 for the screen, works 4.13; draws 998, passes 26, new pipelines 0, lost 0\n  {at[n - 1]:.6f} graphics       the graphics card works {card} ms a flip (3D scene)\n  {at[n - 1] + .1:.6f} -              threads at work, ms of a processor a picture: graphics 3.54, main 9.40, SPU1 x 2.19\n"
        last = at[-1] + .1; r.log.write_text(line(300, '10.00', '2.0') + line(600, '10.00', '2.0') + line(900, '20.00', '19.0')); w.pictures(); z = time.time() - last; f = lambda a, b: w.window(a + z, b + z)
        q = Watch(r); q.rough(); g = q.window(5 + z, 9 + z); assert abs(g['fps'] - 100) < 1, g
        w.out = w.end[650:720]; assert f(4, 8.5) and f(8, 14) is None; w.out = []; a, b = f(4, 8.5), f(10, 14); assert abs(a['fps'] - 100) < 1 and a['long'] == 0, a; assert 44 < b['fps'] < 51 and b['longest'] == 100 and b['long'] == 1, b
        assert len(w.lines(z + 3.2, z + 9.5)) == 1 and held(w.stat[0]) == 'game thread' and held(w.stat[2]) == 'card'; assert held(dict(w.stat[0], main=5.)).startswith('nobody'); assert held(dict(w.stat[0], screen=4.)) == 'the limit'
        P = lambda **k: dict(game='x', help='y', stays={}, places={k_: dict(fps=v, round=v, best=v, longest=1., long=0, at=[0, 0, 0], yaw=0, pitch=0, held='card', busy=1, stat={}) if v else dict(failed='nobody played', tries=2) for k_, v in k.items()})
        d = P(a=200., b=90., c=0); assert [k for k, _ in ranked(d)] == ['b', 'a'] and '1 failed: c' in table(d, 9) and '-55%' in compare(d, P(a=200., b=200.))
    print('scan_places: self-test right')
def main():
    if '--self-test' in sys.argv: return self_test()
    p = argparse.ArgumentParser(); p.add_argument('game', nargs='?'); p.add_argument('out', nargs='?'); p.add_argument('--places', default='all'); p.add_argument('--sizes', default='small'); p.add_argument('--minutes', type=float, default=9); p.add_argument('--steps', type=int, default=8); p.add_argument('--worst'); p.add_argument('--calm', type=float, default=8); p.add_argument('--stay'); p.add_argument('--pictures', type=int, default=0); p.add_argument('--with', dest='old'); p.add_argument('--table'); p.add_argument('--top', type=int, default=15); a = p.parse_args(); old = json.loads(Path(a.old).read_text('utf8')) if a.old else None
    if a.table: d = json.loads((Path(a.table) / 'scan.json').read_text('utf8')); print(table(d, a.top), end=''); old and print(compare(d, old)); return 0
    spec = importlib.util.spec_from_file_location('scan_game', a.game); game = importlib.util.module_from_spec(spec); sys.path.insert(0, str(Path(a.game).resolve().parent)); spec.loader.exec_module(game); S = Scan(game, Path(a.out).resolve(), a); r = S.all(); old and print(compare(S.d, old)); print({0: 'all done', 2: 'nothing could be measured', 3: 'more to do: call again'}[r]); return r
if __name__ == '__main__': sys.exit(main())
