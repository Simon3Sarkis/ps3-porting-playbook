"""read_report.py: one page out of a player's report: which PC, what stopped, who waited for whom, was it seen before, when was it slow.
    python read_report.py REPORT.zip|FOLDER [--known known.txt] [--exe GAME.exe]      |      --self-test
known.txt: "SIGN | game | what it is | cured in", one a line; the sign of a new fault is printed, add it when the cause is known. Without --known: work/tester/known.txt of a folder above the kit, if it is there.
--exe: the very program that the player had (with its .pdb beside it): the places of a crash get names, through llvm-symbolizer or Microsoft's debugger (PORT_CDB).
A report comes from outside: it is only read, nothing of it is run or unpacked to the disk."""
import hashlib, os, re, shutil, subprocess, sys, zipfile; from collections import Counter; from pathlib import Path
MOST = 64 << 20
def files(p):
    p = Path(p)
    if p.is_dir(): return {f.name: f.read_bytes()[:MOST].decode('utf8', 'replace') for f in sorted(p.iterdir()) if f.suffix in ('.txt', '.ini')}
    with zipfile.ZipFile(p) as z: return {Path(i.filename).name: z.open(i).read(MOST).decode('utf8', 'replace') for i in z.infolist() if not i.is_dir() and i.filename.endswith(('.txt', '.ini')) and i.file_size <= MOST}
def sign(t): return hashlib.sha256(t.encode()).hexdigest()[:8]
def waits(text):                                                       # {number: (name, what it waits for, its way)}
    T = {}
    for l in text.split('\n'):
        m = re.match(r'\s+([0-9A-F]{8}) (.+?)\s+priority\s+-?\d+\s+(.*?); lr (.*?)\s*$', l)
        if m: T[m[1]] = (m[2].strip(), m[3], m[4])
    return T
def frozen(text):                                                      # the chain: who waits for the end of whom. Threads that always wait (services of the system) are not the reason
    T = waits(text); out = []; head = text.split('\n')[0]
    for n, (name, why, way) in T.items():
        chain, at, seen = [name], n, {n}
        while m := re.match(r'waits for end of a thread ([0-9A-Fa-f]+)', T[at][1]):
            to = m[1].upper().zfill(8)
            if to not in T: chain.append(f'thread {to}, which is not in the list any more'); break
            chain.append(T[to][0]); at = to
            if to in seen: chain.append('and so round in a circle'); break
            seen.add(to)
        if len(chain) > 1: last = T[at]; out.append((chain, re.sub(r'\b[0-9A-Fa-f]{6,}\b', '#', last[1]), last[2], way))
    busy = [(name, way) for name, why, way in T.values() if why.startswith('runs') and way not in ('0', '')]
    key = '|'.join(sorted(' > '.join(c) + ' ' + w for c, w, l, y in out)) or '|'.join(sorted({f'{n} {w.split(" < ")[0]}' for n, w in busy})); return head, out, busy, sign(key)
def crashed(line):                                                     # the same fault in two starts has other addresses but the same places in the program
    P = re.findall(r'[\w.\-]+\+0x[0-9A-Fa-f]+|[\w.\-]+\+[0-9A-Fa-f]{3,}', line); return sign('|'.join(P[:4]) or re.sub(r'\b[0-9A-Fa-f]{4,}\b|\d+', '#', line.split('STOPPED:')[-1])), P
def session(name, t):
    L = t.split('\n'); at = [float(m[1]) for l in L if (m := re.match(r'\s*(\d+\.\d{3,6}) ', l))]; o = dict(name=name, long=(at[-1] - at[0]) if at else 0, end='cut off without a word: ended from outside, or the PC went down', stops=[], bad=[], slow=[], limit=[])
    over = [l for l in L if re.search(r'STOPPED: \d+ seconds are over', l)]; o['stops'] = [l.strip() for l in L if 'STOPPED:' in l and l not in over]; frz = [l for l in L if 'FROZEN' in l or 'the game froze' in l]; end = [l for l in L[-12:] if 'the game ended itself' in l]
    if o['stops']: o['end'] = 'STOPPED'
    elif over: o['end'] = 'ended by its time limit (a test run of ours)'
    elif frz: o['end'] = 'FROZEN'
    elif end: o['end'] = 'ended as it should'
    elif not any('flip ' in l for l in L): o['end'] = 'no picture of the game (setup or preparation only)'
    lim = 0.
    for l in L:
        if m := re.search(r'up to (\d+) pictures a second|at most (\d+)\s*$', l): lim = float(m[1] or m[2]); o['limit'].append(int(lim))
        elif '30 pictures a second, by the game' in l: lim = 30.; o['limit'].append(30)
        if (m := re.match(r'\s*(\d+\.\d+).*a flip takes ([\d.]+) ms: the queue\'s thread waits ([\d.]+) for labels, ([\d.]+) for commands.*?works ([\d.]+); draws (\d+)', l)) and int(m[6]) > 200: o['slow'].append((float(m[2]), float(m[1]), int(m[6]), float(m[4]), float(m[5]), lim))
    shape = lambda l: re.sub(r'\b[0-9A-F]{4,}\b|\d+(?:\.\d+)?', '#', re.sub(r'^\s*[\d.]+\s+\S+\s+', '', l)); C = Counter(shape(l) for l in L if re.search(r'(?i)not known|failed|error|lost|cannot|missing|no memory|ran dry|not done in time', l) and not re.search(r'(?i)\b(?:lost|ran dry|failed|missing|times) 0\b| 0 of \d+ blocks|lost 0|ahead: ', l)); first = {}
    for l in L: first.setdefault(shape(l), l.strip())
    o['bad'] = [(n, first[s], s) for s, n in C.most_common(8)]; return o
def changed(ini):                                                      # rows whose table marks one choice as the original or standard one, and another is chosen
    o = []
    for l in ini.split('\n'):
        if m := re.match(r'(\w+) = (\S+)\s*;\s*([^:]+): (.*)$', l):
            c = dict(re.findall(r'(\S+) = ([^,]+?)(?:,|\s*$)', m[4])); mark = [k for k, v in c.items() if re.search(r'\((?:original|standard|recommended)\)', v)]
            if mark and m[2] not in mark: o.append(f'{m[3]}: {c.get(m[2], m[2])}')
    return o
def names(exe, places):
    s = shutil.which('llvm-symbolizer') or next(iter(map(str, Path('C:/Program Files/Microsoft Visual Studio/2022').glob('*/VC/Tools/Llvm/x64/bin/llvm-symbolizer.exe'))), None)
    if not s: return []
    A = [int(p.split('+')[-1], 16) for p in places if p.lower().startswith(Path(exe).stem.lower())]; r = subprocess.run([s, '--relative-address', '-e', str(exe), *map(hex, A)], capture_output=True, text=True, timeout=100); return [' at '.join(b.strip().split('\n')[:2]) for b in r.stdout.strip().split('\n\n') if b.strip()]
def page(F, known={}, exe=None):
    out = []; p = out.append; about = F.get('about.txt', ''); p('# ' + (about.split('\n')[0] or 'A report')); found = 0
    p(' | '.join(re.sub(r'\s+', ' ', l) for l in about.split('\n') if re.match(r'(this program|processor|memory|Windows|graphics card|displays|how far)', l)))
    if c := changed(F.get('settings.ini', '')): p('Settings that are not the original ones: ' + '; '.join(c))
    seen = lambda s: f'KNOWN: {known[s]}' if s in known else f'NEW, sign {s}'
    G = {}
    for n, t in F.items():
        if n.startswith('freeze'): h, ch, busy, s = frozen(t); G.setdefault(s, []).append((n, h, ch, busy))
    for s, L in G.items():
        found += 1; n, h, ch, busy = L[0]; p(f'\n## FREEZE, {len(L)} times, {seen(s)}'); [p('- ' + x[1]) for x in L]
        for c, w, l, y in ch: p(f'- {" waits for the end of ".join(c)}; the last one: {w} (at {l.split(" < ")[0]}, called from {" < ".join(l.split(" < ")[1:4])}); the first one asks at {y.split(" < ")[0]}')
        if not ch: p('- nobody waits for the end of another. Busy: ' + '; '.join(f'{a} at {b.split(" < ")[0]}' for a, b in busy[:8]))
    S = [session(n, t) for n, t in F.items() if re.match(r'log.*\.txt', n)]; D = {}
    for o in S:
        for l in o['stops'][:1]: s, P = crashed(l); D.setdefault(s, []).append((o, l, P))
    for s, L in D.items():
        found += 1; p(f'\n## CRASH, {len(L)} times, {seen(s)}'); p('- ' + L[0][1][:600])
        if exe: [p('  - ' + x) for x in names(exe, L[0][2])]
    p('\n## The starts')
    for o in S:
        w = f'- {o["name"]}: {o["long"] / 60:.1f} min, {o["end"]}'
        if o['slow']:
            Q = sorted(o['slow'], reverse=True); own = [q for q in Q if q[0] > 1.15 * 1000 / max(q[5], 30)]; w += f'; {len(Q)} looks in levels, the middle one {1000 / Q[len(Q) // 2][0]:.0f} pictures a second, limit {"/".join(map(str, dict.fromkeys(o["limit"])))}'
            if own: q = own[0]; w += f'; slowest at {q[1]:.0f} s: {1000 / q[0]:.0f} a second with {q[2]} draws, ' + ('the drawing waited for the game' if q[3] > q[4] else 'the drawing itself was busy')
        p(w)
    B, one = Counter(), {}
    for o in S:
        for n, l, s in o['bad']: B[s] += n; one.setdefault(s, l)
    if B: p('\n## Lines worth a look, the same ones counted together'); [p(f'- {n} x {one[s][:200]}') for s, n in B.most_common(12)]
    return '\n'.join(out), found
def read_known(f): return {a[0]: ' | '.join(a[1:]) for l in Path(f).read_text('utf8').split('\n') if len(a := [x.strip() for x in l.split('|')]) > 2 and re.fullmatch('[0-9a-f]{8}', a[0])} if f and Path(f).exists() else {}
def self_test():
    fr = lambda a, t: f'X: no new picture for 20 seconds, {t} seconds after the start, 5 pictures\n  01000001 main      priority 1001  runs; lr 44E54 < 1\n  01000{a} Show Sound    priority   50  waits for condition variable 860{a}02; lr 5F1190 < 5E9490\n  0100003B Source File          priority  190  waits for end of a thread 1000{a}; lr 5F0604 < 5F7CA4\n'
    F = {'about.txt': 'Game: a report\nprocessor: P\n', 'freeze 1.txt': fr('037', 9), 'freeze 2.txt': fr('041', 700), 'settings.ini': 'fov = 1.2  ; Field of view: 1 = 100% (original), 1.2 = 120%\nvsync = 1 ; Vsync: 0 = Off, 1 = On\n',
         'log.txt': "   1.000000 main   as many pictures a second as possible, at most 240\n   2.000000 graphics     a flip takes 20.00 ms: the queue's thread waits 0.00 for labels, 1.00 for commands, 0.00 for the screen, works 19.00; draws 900, passes 1, lost 0\n   9.000000 main  STOPPED: the port itself failed: exception C0000005 at game.exe+0x1234, read from 77AA; came from game.exe+0x99 < game.exe+0x88\n",
         'log 2.txt': '   1.000000 main  STOPPED: the port itself failed: exception C0000005 at game.exe+0x1234, read from 11BB; came from game.exe+0x99 < game.exe+0x88\n', 'log 3.txt': '   1.0000 graphics  flip 1, screen\n   61.0000 main    == the game ended itself\n', 'log 4.txt': '   1.0000 graphics  flip 1, screen\n   31.0000 main  something\n'}
    t, n = page(F); s = re.search(r'FREEZE, 2 times, NEW, sign (\w+)', t); t2, _ = page(F, {s[1]: 'the film'} if s else {})
    ok = [n == 2, s, 'Source File waits for the end of Show Sound' in t, 'CRASH, 2 times' in t, 'FREEZE, 2 times, KNOWN: the film' in t2, 'Field of view: 120%' in t, 'Vsync' not in t, '50 a second with 900 draws, the drawing itself was busy' in t, 'log 3.txt: 1.0 min, ended as it should' in t, 'log 4.txt: 0.5 min, cut off' in t]
    print(f'{sum(map(bool, ok))} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    a = sys.argv[1:]; sys.stdout.reconfigure(encoding='utf-8')
    if '--self-test' in a: sys.exit(self_test())
    if not a or not Path(a[0]).exists(): print(__doc__); sys.exit(2)
    opt = lambda n, d: a[a.index(n) + 1] if n in a else d; print(page(files(a[0]), read_known(opt('--known', next((p / 'work/tester/known.txt' for p in Path(__file__).resolve().parents if (p / 'work/tester/known.txt').exists()), None))), opt('--exe', None))[0])
