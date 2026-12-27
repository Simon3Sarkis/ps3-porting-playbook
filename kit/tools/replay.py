"""replay.py: do again what a player did, from the tape beside the log or in a report (runtime/src/tape.cpp).
    python replay.py show TAPE|REPORT.zip                      how long, which files were opened when (levels, films), how much was pressed
    python replay.py make TAPE|REPORT.zip OUT.txt [--from S] [--to S] [--wait REGEX] [--name tape_before.txt]
Then start the game with TMX_TAPE=OUT.txt and TMX_PRESS=99999:start (so that a controller is there without hands), with the player's settings and, where it matters, a save at the same place. Rare faults: many times, with tests/trips/trips.py.
--wait: at these files the tape waits until the game opens them, so a slower or quicker start does not matter; what the first opening of a level or film is, the game knows: "suburbs|\\.pam". The default takes films and what is called level or map.
What it can and cannot: menus, films, changes of level and the first minutes of a level come again well. After a minute or two of free play the player stands somewhere else than that day: threads and picture times differ. A tape shorter than two minutes from the last wait is best."""
import re, sys, zipfile; from pathlib import Path
WAIT = r'(?i)\.(?:pam|bik|sfd|m2v|usm|mpg)$|level|map'
def text(p, name='tape.txt'):
    p = Path(p)
    if p.suffix == '.zip':
        with zipfile.ZipFile(p) as z:
            n = [i for i in z.infolist() if Path(i.filename).name == name]
            if not n: sys.exit(f'there is no {name} in it; there is: ' + ', '.join(Path(i.filename).name for i in z.infolist()))
            return z.open(n[0]).read(64 << 20).decode('ascii', 'replace')
    return p.read_text('ascii', 'replace')
def read(t):                                                           # (head, [(ms, line)])
    L = t.replace('\r', '').split('\n'); assert re.match(r'tape 1 \d+$', L[0]), 'this is no tape'; return L[0], [(int(m[1]), l) for l in L[1:] if (m := re.match(r'(\d+) (?:\d [0-9A-F]{4} [0-9A-F]{8} [0-9A-F]{4}|m\d -?[\d.]+ -?[\d.]+|= [\w.\-]+)$', l))]
def make(t, a=0., b=1e9, wait=WAIT):
    head, E = read(t); out = []; seen = set(); start = None
    for ms, l in E:
        if not a * 1000 <= ms <= b * 1000: continue
        if start is None: start = ms if a else 0
        if m := re.match(r'\d+ = (\S+)', l):
            if re.search(wait, m[1]) and (not out or m[1] != seen_last(out)): out.append(f'{ms - start} ! {m[1]}')
            continue
        out.append(f'{ms - start} ' + l.split(' ', 1)[1])
    return head + '\n' + '\n'.join(out) + '\n'
def seen_last(out): return next((l.split(' ! ')[1] for l in reversed(out) if ' ! ' in l), None)
def show(t, wait=WAIT):
    head, E = read(t); B = [l.split() for ms, l in E if re.match(r'\d+ \d ', l)]; M = sum(' m' in l for ms, l in E); last = {}; n = 0
    for x in B: n += bin(int(x[2], 16) & ~last.get(x[1], 0)).count('1'); last[x[1]] = int(x[2], 16)
    print(f'{E[-1][0] / 1000 if E else 0:.0f} s, {len(E)} lines, {n} presses, {M} moves of the mouse, players {"".join(sorted(last))}'); [print(f'{ms / 1000:9.1f} s  {l.split(" = ")[1]}') for ms, l in E if ' = ' in l and re.search(wait, l)]
def self_test():
    t = 'tape 1 63\n100 = boot.bin\n200 0 0040 80808080 0000\n300 0 0000 80808080 0000\n5000 = level1.psarc\n5100 = level1.psarc\n6000 0 0001 80FF8080 00FF\n6100 m0 -3.00 2.50\nrubbish\n9000 = level2.psarc\n9500 0 0000 80808080 0000\n'
    a = make(t).split('\n'); b = make(t, 5.5, 9.2).split('\n'); ok = [a[0] == 'tape 1 63', '5000 ! level1.psarc' in a, '5100 ! level1.psarc' not in a, '9000 ! level2.psarc' in a, not any('boot' in x or 'rubbish' in x for x in a), len(a) == 9, b[1] == '0 0 0001 80FF8080 00FF', b[2] == '100 m0 -3.00 2.50', b[3] == '3000 ! level2.psarc', len(b) == 5]; print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    a = sys.argv[1:]; opt = lambda n, d: a[a.index(n) + 1] if n in a else d
    if '--self-test' in a: sys.exit(self_test())
    if a[:1] == ['show'] and len(a) > 1: show(text(a[1], opt('--name', 'tape.txt')), opt('--wait', WAIT))
    elif a[:1] == ['make'] and len(a) > 2: Path(a[2]).write_text(make(text(a[1], opt('--name', 'tape.txt')), float(opt('--from', 0)), float(opt('--to', 1e9)), opt('--wait', WAIT)), 'ascii', newline='\n'); print(a[2])
    else: print(__doc__); sys.exit(2)
