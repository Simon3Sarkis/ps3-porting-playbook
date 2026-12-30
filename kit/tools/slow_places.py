"""The slowest places of a game, out of many players' reports: python tools/slow_places.py FILE|FOLDER .. [--version V] [--level L] [--most 40]
FILE: a report (.zip of SAVE A REPORT) or a slow_places.txt; a folder: all of both in it. Places of a level nearer than 12 m are one. The order: how far a place fell below what is usual on that PC, so slow and fast PCs count alike; what several lists name moves up.
A list says nothing about whose it is: two reports of one player count as two.
Only reads. A report is somebody else's file: only slow_places.txt is taken out of it, up to 400 KB, and nothing is unpacked onto the drive."""
import math, re, subprocess, sys, tempfile, zipfile
from pathlib import Path
NEAR = 12; W = r"level (.*?) \| (?:at (\S+) (\S+) (\S+) \| looks (\S+)|place not known, minute (\S+) of start (\d+))"; BY = r"held back by the (game's thread|drawing thread|card or the display|card)(?:, with [^|]*)?"; R = r'(\d+) draws \| (scene \d+x\d+, shown \d+x\d+ \| [^|]+) \| settings (\w+) \| (no limit|limit \d+)'
SLOW = re.compile(rf'\d+\. {W} \| ([\d.]+) a second, usual (\d+|\?) \| longest (\d+) ms \| {BY} \| game ([\d.]+), drawing ([\d.]+), waits for the card ([\d.]+), card (?:([\d.]+) ms|not measured) \| {R} \| slow in (\d+) of (\d+) s$'); LONG = re.compile(rf'\d+\. {W} \| (\d+) ms \| {BY} \| {R} \| (\d+) times?$')
def texts(paths):                                                      # (name, text) of every list; the name is only for the message when one cannot be read
    for p in map(Path, paths):
        for f in sorted([*p.rglob('*.zip'), *p.rglob('slow_places*.txt')]) if p.is_dir() else [p]:
            try:
                if f.suffix.lower() == '.zip':
                    with zipfile.ZipFile(f) as z:
                        if 'slow_places.txt' not in z.namelist(): print(f'{f.name}: no list of slow places in it (an older version?)'); continue
                        with z.open('slow_places.txt') as x: yield f.name, x.read(400000).decode('utf8', 'replace')
                else:
                    with open(f, 'rb') as x: yield f.name, x.read(400000).decode('utf8', 'replace')
            except (OSError, zipfile.BadZipFile, RuntimeError) as e: print(f'{f.name}: cannot be read ({type(e).__name__})')
def spot(m):
    try: p = tuple(float(x) for x in m.group(2, 3, 4, 5)) if m[2] else None
    except ValueError: return None
    return (m[1], p, m[6]) if not p or all(map(math.isfinite, p)) else None      # without a place: the minute since that program began
def read(t):                                                           # one list: version, card, seconds played, slow places, long pictures
    h = re.search(r'^slow places 2; version (.*?); card (.*?)\r?$', t, re.M); g = re.search(r'^played (\d+) s', t, re.M); T = re.search(r'^The slowest places of (.*) on this PC', t, re.M)
    if not h: return None
    o = dict(title=T[1] if T else '?', version=h[1], card=h[2], played=int(g[1]) if g else 0, slow=[], long=[], usual=re.findall(r'^level (.*?) \| (no limit|limit \d+) \| (scene \d+x\d+, shown \d+x\d+ \| [^|]+) \| settings \w+ \| usual (\d+) \| (\d+) s\r?$', t, re.M))
    for l in t.splitlines():
        if (m := SLOW.match(l)) and (s := spot(m)): o['slow'].append(dict(at=s, rate=float(m[8]), usual=int(m[9]) if m[9] != "?" else 0, longest=int(m[10]), by=m[11], ms=tuple(float(x) if x else None for x in m.group(12, 13, 14, 15)), draws=int(m[16]), size=m[17], limit=m[19], card=o['card']))
        elif (m := LONG.match(l)) and (s := spot(m)): o['long'].append(dict(at=s, ms=int(m[8]), by=m[9], times=int(m[14]), card=o['card']))
    return o
def near(a, b): return a[0] == b[0] and a[1] is not None and b[1] is not None and math.dist(a[1][:3], b[1][:3]) < NEAR      # minutes of two PCs have nothing in common
def loss(x): return min(1., x['rate'] / max(1, x['usual'] or 60)) * min(1., x['rate'] / 28.5)
def joined(lists, what, order):                                        # [[(number of the list, entry) ..] ..]: the worst entry of a place gives its middle
    v = []
    for x in sorted(((i, e) for i, l in enumerate(lists) for e in l[what]), key=lambda x: order(x[1])):
        for g in v:
            if near(g[0][1]['at'], x[1]['at']): g.append(x); break
        else: v.append([x])
    return v
def ranking(lists, level=None, most=40):
    pcs = lambda g: len({i for i, _ in g}); by = lambda g: ', '.join(f'{n} {sum(e["by"] == n for _, e in g)}x' for n in sorted({e['by'] for _, e in g}, key=lambda n: -sum(e['by'] == n for _, e in g))); place = lambda a: f'level {a[0]}' + (' at %.1f %.1f %.1f looks %.0f' % a[1] if a[1] else f', minute {a[2]}')
    slow = [g for g in joined(lists, 'slow', loss) if level is None or g[0][1]['at'][0] == level]; slow.sort(key=lambda g: (sum(loss(e) for _, e in g) / len(g)) / (1 + .25 * (pcs(g) - 1))); o = [f'{len(lists)} lists, {sum(l["played"] for l in lists) / 3600:.1f} hours in play; versions {", ".join(sorted({l["version"] for l in lists}))}; cards {", ".join(sorted({l["card"] for l in lists}))}', '', f'{len(slow)} slow places:']
    for n, g in enumerate(slow[:most], 1): e = g[0][1]; o.append(f'{n}. {place(e["at"])}: {pcs(g)} of {len(lists)} lists; worst {e["rate"]:.0f} where {e["usual"] or "?"} is usual ({e["card"]}, {e["size"].replace(" | ", ", ")}, {e["limit"]}, {e["draws"]} draws, drawing thread {e["ms"][1]} ms a picture); held back by {by(g)}; cards {", ".join(sorted({x["card"] for _, x in g}))}')
    long = [g for g in joined(lists, 'long', lambda e: -e['ms']) if level is None or g[0][1]['at'][0] == level]; long.sort(key=lambda g: (-pcs(g), -g[0][1]['ms'])); o += ['', f'{len(long)} places with a single long picture:']
    for n, g in enumerate(long[:most // 2], 1): e = g[0][1]; o.append(f'{n}. {place(e["at"])}: {pcs(g)} of {len(lists)} lists, {sum(x["times"] for _, x in g)} times, longest {e["ms"]} ms; held back by {by(g)}')
    return o
def test(exe):
    H = "The slowest places of Boat on this PC\nx\nslow places 2; version 1.0; card {}\nplayed 3600 s in 2 starts\n\nWhat is usual (x):\nlevel 20 | no limit | scene 1920x1080, shown 3840x2160 | DLSS Quality | settings 0A1F | usual {} | 900 s\n\nSlow places, the slowest first:\n"; L = "{}. level {} | at {} 0.0 0.0 | looks 90 | {} a second, usual {} | longest 30 ms | held back by {} | game 1.0, drawing 2.0, waits for the card 0.5, card not measured | 900 draws | scene 1920x1080, shown 3840x2160 | DLSS Quality | settings 0A1F | no limit | slow in 3 of 4 s\n"; E = "\nSingle long pictures (stutters), the longest first:\n1. level 20 | at 5.0 0.0 0.0 | looks 90 | 120 ms | held back by the card | 900 draws | scene 1920x1080, shown 3840x2160 | DLSS Quality | settings 0A1F | no limit | 2 times\n"
    a = H.format('Card A', 200) + L.format(1, 20, '50.0', '100.0', 200, 'the card') + L.format(2, 20, '300.0', '90.0', 200, 'the drawing thread, with DLSS Quality') + E; b = H.format('Card B', 40) + L.format(1, 20, '56.0', '18.0', 40, 'the card') + L.format(2, 21, '50.0', '25.0', 40, "the game's thread") + L.replace('at {} 0.0 0.0 | looks 90', 'place not known, minute {} of start 2').format(3, 20, '12.5', '26.0', 40, 'the card or the display') + '1. level 20 | at nan 0 0 | looks 0 | broken\n' + E; bad = 0
    def right(ok, what):
        nonlocal bad
        if not ok: bad += 1; print('BAD slow_places.py:', what)
    with tempfile.TemporaryDirectory(prefix='tmx_slow_') as t:
        t = Path(t); (t / 'slow_places_a.txt').write_text(a, 'utf8')
        with zipfile.ZipFile(t / 'report.zip', 'w') as z: z.writestr('slow_places.txt', b.replace('\n', '\r\n')); z.writestr('../out.txt', 'x')
        (t / 'broken.zip').write_bytes(b'PK broken'); lists = [x for _, s in texts([t]) if (x := read(s))]; o = '\n'.join(ranking(lists)); right(len(lists) == 2 and '4 slow places' in o and 'level 20, minute 12.5' in o and 'DLSS Quality' in o, 'the lists: ' + o); right('1. level 20 at 56.0 0.0 0.0 looks 90: 2 of 2 lists; worst 18 where 40' in o and 'cards Card A, Card B' in o and 'card 2x' in o, 'two lists, one place: ' + o); right('2 of 2 lists, 4 times, longest 120 ms' in o, 'long pictures: ' + o); right('2 slow places' not in o and '1 slow places' in '\n'.join(ranking(lists, '21')), 'one level only')
        r = subprocess.run([exe, str(t / 'slow_places_a.txt')], capture_output=True, text=True); x = read(r.stdout); right(r.returncode == 0 and x and [(e['at'], e['rate'], e['by']) for e in sorted(x['slow'], key=loss)] == [(e['at'], e['rate'], e['by']) for e in sorted(read(a)['slow'], key=loss)] and len(x['long']) == 1, 'what the game writes is what is read here: ' + r.stdout[:600])
    print(f'slow_places.py: {5 - bad} of 5 right'); return bad
if __name__ == '__main__':
    if '--test' in sys.argv: sys.exit(test(sys.argv[sys.argv.index('--test') + 1]))
    a = sys.argv[1:]; opt = {k: a.pop(i + 1) for k in ('--version', '--level', '--most') if k in a for i in [a.index(k)]}; F = [x for x in a if x not in opt]
    if not F: sys.exit(__doc__)
    L = []; games = set()
    for name, t in texts(F):
        x = read(t)
        if not x: print(f'{name}: not a list of slow places'); continue
        if opt.get('--version') in (None, x['version']): L.append(x); games.add(x['title'])
    if len(games) > 1: sys.exit('lists of several games: ' + ', '.join(sorted(games)) + '. One game at a time')
    print('\n'.join(ranking(L, opt.get('--level'), int(opt.get('--most', 40)))) if L else 'nothing to rank')
