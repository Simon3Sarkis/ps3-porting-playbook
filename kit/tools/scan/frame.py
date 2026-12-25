"""Where the time of a picture goes: reads a timeline written by the program (TMX_TIMELINE, format "TMXT").
  python -I tools/scan/frame.py FILE                  averages: the chain that decides the picture's length, work and idle time of the SPUs
  ... --pictures FIRST:COUNT                          only these pictures, each with all its stages
  ... --chrome OUT.json                               the same timeline for chrome://tracing or ui.perfetto.dev
  ... --beside 36,37 | none                           SPU programs (numbers) that run beside the pictures all the time, for sound or films, and so are no tasks of a picture. Else what game.txt of this folder says ([spu] not_in_picture)
  ... --selftest                                      runs on made-up timelines whose answer is known
A stage is a row of jobs of one program with no gap over GAP ms. The chain is found from the flip backwards: what ended last before this moment, and so on.
What a program adds to the chain is the most a picture can gain from making it faster; it gains less if something else then ends last."""
import argparse, collections, json, struct, sys
from pathlib import Path
WAIT, GO, WAKE, POKE, PROGRAM, JOB, JOB_END, LABEL, GATE, FLIP, IDLE, BUSY, VBLANK, SPU_WAIT, PUSH = range(1, 16)
GAP, NEAR = 1.0, 0.15   # ms; NEAR: a stage that ends this much after the next one began still counts as before it
def load(path):
    d = open(path, 'rb').read()
    if d[:4] != b'TMXT' or struct.unpack_from('<I', d, 4)[0] != 1: sys.exit(f'{path} is not a timeline this tool can read')
    rate, count = struct.unpack_from('<QI', d, 8); at = 20; words = {}; tracks = []
    for _ in range(count): a, l = struct.unpack_from('<QI', d, at); at += 12; words[a] = d[at:at + l].decode(); at += l
    n, = struct.unpack_from('<I', d, at); at += 4
    for _ in range(n):
        name = d[at:at + 40].split(b'\0')[0].decode(); id_, c = struct.unpack_from('<II', d, at + 40); at += 48
        if at + 24 * c > len(d): sys.exit(f'{path} is cut off')
        tracks.append((name, id_, list(struct.iter_unpack('<QHHIQ', d[at:at + 24 * c])))); at += 24 * c
    return rate, words, tracks
def is_spu(name): return name[:3] == 'SPU' and name[3:4].isdigit()
def program(words, x): return words.get((x & 255) + 1, '?')   # upper half of x: the processor it ran on
class Timeline:
    def __init__(self, rate, words, tracks, beside=()):                   # beside: numbers of programs, two digits
        self.words, self.tracks, self.ms = words, tracks, rate / 1000; self.spans = []; self.spus = sorted(n[:4] for n, _, _ in tracks if is_spu(n))
        for name, _, marks in tracks:   # spans: from, to, program, SPU
            if not is_spu(name): continue
            job = task = None
            for at, k, x, a, b in marks:
                if k == JOB: job = (at, program(words, x))
                elif k == JOB_END and job: self.spans.append((job[0], at, job[1], name[:4])); job = None
                elif k == PROGRAM:       # a task has no job marks: it lasts until another program goes on
                    p = program(words, x)
                    if task and p != task[1]: self.spans.append((task[0], at, task[1], name[:4])); task = None
                    if not task and '_elf_' in p and p[:2] not in beside: task = (at, p)
        self.spans.sort(); g = [m for n, _, m in tracks if n == 'graphics']
        if len(g) != 1: sys.exit('the timeline has no graphics thread')
        self.flips = [m[0] for m in g[0] if m[1] == FLIP]; self.held = []; w = None
        for at, k, x, a, b in g[0]:
            if k == WAIT: w = (at, words.get(b, '?'))
            elif k == GO and w: self.held.append((w[0], at, w[1])); w = None
    def stages(self, a, b):
        out = []; last = {}
        for s, e, p, u in self.spans:
            if e <= a or s >= b: continue
            r = last.get(p)
            if r and s - r['to'] < GAP * self.ms: r['to'] = max(r['to'], e); r['n'] += 1; r['work'] += e - s; r['on'].add(u)
            else: r = last[p] = { 'p': p, 'from': s, 'to': e, 'n': 1, 'work': e - s, 'on': { u } }; out.append(r)
        return out
    def chain(self, i):
        """rows (what, from, to) from the flip before the picture to its own flip; 'nothing' is time in which no stage explains the wait"""
        a, b = self.flips[i], self.flips[i + 1]; stages = self.stages(a, b); out = []; t = b; near = NEAR * self.ms; used = set()
        holds = [(max(s, a), min(e, b)) for s, e, w in self.held if e > a and s < b and e - s > near]
        def graphics(t): return max([e for s, e in holds if e <= t + 1] + [a])   # where the piece of the thread's work that ends at t began
        begin = graphics(t); out.append(('graphics', begin, t)); t = begin
        while t > a:
            c = [r for r in stages if id(r) not in used and r['from'] < t - 1 and r['to'] <= t + near and r['to'] > a]
            inside = [s for s, e in holds if s < t <= e]; own = inside[0] if inside else t       # until here the graphics thread worked itself
            end = max((r['to'] for r in c), default=0); best = max((r for r in c if r['to'] >= end - 2 * near), key=lambda r: min(r['to'], t) - r['from'], default=None)   # of those that end together the longest: small tasks run beside
            if own > a and (not best or best['to'] < min(own, t - near)):       # a stage that ended just now is what the next one followed, even if the graphics thread works too
                if t > own: out.append(('nothing', own, t))
                t = own; begin = graphics(t); out.append(('graphics', begin, t)); t = begin; continue
            if not best: out.append(('nothing', a, t)); break
            used.add(id(best))
            if best['to'] < t: out.append(('nothing', best['to'], t)); t = best['to']
            f = max(best['from'], a)
            out.append((best['p'], f, t)); t = f
        return [(p, s, e) for p, s, e in reversed(out) if e > s]
    def idle(self, a, b):
        c = collections.Counter({ u: 0 for u in self.spus })
        for s, e, p, u in self.spans:
            if e > a and s < b: c[u] += min(e, b) - max(s, a)
        return { u: (b - a - w) / self.ms for u, w in c.items() }
def short(p): return 'p' + p[:2] if p[:2].isdigit() else p
def report(t, first, count, each):
    ms = t.ms; n = len(t.flips) - 1; last = n if count is None else min(n, first + count)
    if first >= last: sys.exit(f'the timeline has {n} whole pictures')
    chain = collections.Counter(); work = collections.Counter(); jobs = collections.Counter(); idle = collections.Counter(); total = 0
    for i in range(first, last):
        a, b = t.flips[i], t.flips[i + 1]; total += b - a; rows = t.chain(i); assert abs(sum(e - s for p, s, e in rows) - (b - a)) < 2 * ms * 0.01 + 100, 'the chain has holes'
        for p, s, e in rows: chain[p] += e - s
        for s, e, p, u in t.spans:
            if a <= s < b: work[p] += e - s; jobs[p] += 1
        for u, x in t.idle(a, b).items(): idle[u] += x
        if each:
            print(f'picture {i}: {(b - a) / ms:.2f} ms')
            for r in t.stages(a, b): print(f"  {short(r['p']):9} {(r['from'] - a) / ms:7.2f} to {(r['to'] - a) / ms:7.2f}  {r['n']:4} jobs on {len(r['on'])} SPUs, work {r['work'] / ms:6.2f} ms, {r['work'] / max(1, r['to'] - r['from']):.1f} at a time")
            print('  chain: ' + ', '.join(f'{short(p)} {(e - s) / ms:.2f}' for p, s, e in rows))
    n = last - first; print(f'{n} pictures, {total / n / ms:.2f} ms each (the program itself is a little faster without the timeline)\n{"":10}{"in the chain":>13}{"":7}{"work, all SPUs":>15}{"jobs":>7}')
    for p in sorted(set(chain) | set(work), key=lambda p: (-chain[p], -work[p])):
        if chain[p] + work[p] > 0.005 * ms * n: print(f'{short(p):10}{chain[p] / n / ms:10.2f} ms{100 * chain[p] / total:5.1f}% {work[p] / n / ms:12.2f} ms{jobs[p] / n:7.0f}')
    print('without a job, ms a picture: ' + ', '.join(f'{u} {x / n:.1f}' for u, x in sorted(idle.items())))
def chrome(t, path):
    t0 = min(m[0][0] for _, _, m in t.tracks if m); us = t.ms / 1000; out = []
    for i, (name, id_, marks) in enumerate(t.tracks):
        out.append({ 'ph': 'M', 'pid': 1, 'tid': i, 'name': 'thread_name', 'args': { 'name': name } }); w = None
        for s, e, p, u in t.spans if is_spu(name) else []:
            if u == name[:4]: out.append({ 'ph': 'X', 'pid': 1, 'tid': i, 'name': p, 'ts': (s - t0) / us, 'dur': (e - s) / us })
        for at, k, x, a, b in marks:
            if k == WAIT: w = (at, t.words.get(b, '?'), a)
            elif k == GO and w and at - w[0] > 20 * us: out.append({ 'ph': 'X', 'pid': 1, 'tid': i, 'name': 'waits: ' + w[1], 'cat': 'wait', 'ts': (w[0] - t0) / us, 'dur': (at - w[0]) / us, 'args': { 'on': f'{w[2]:X}' } }); w = None
            elif k in (FLIP, VBLANK): out.append({ 'ph': 'i', 's': 'g' if k == FLIP else 't', 'pid': 1, 'tid': i, 'name': 'flip' if k == FLIP else 'vertical sync', 'ts': (at - t0) / us })
            elif k == LABEL and x in (1, 2): out.append({ 'ph': 'i', 's': 't', 'pid': 1, 'tid': i, 'name': f'sets label {a:X} = {b & 0xFFFFFFFF:X}', 'ts': (at - t0) / us })
    json.dump({ 'traceEvents': out }, open(path, 'w')); print(f'{len(out)} entries written to {path}')
def selftest():
    words = { 1000: 'label' }; words.update({ i + 1: f'{i:02}_job_X' for i in range(36) }); words[1] = '00_elf_X'; M = 1000   # 1,000 ticks a millisecond
    def spu(k, *jobs): return (f'SPU{k} x', 0, [m for p, s, e in jobs for m in ((int(s * M), JOB, p | 7 << 8, 0, 0), (int(e * M), JOB_END, 0, 0, 0))])
    def run(spus, holds, end=40):
        g = [(0, FLIP, 0, 0, 0)] + [m for s, e in holds for m in ((int(s * M), WAIT, 0, 0, 1000), (int(e * M), GO, 0, 0, 0))] + [(end * M, FLIP, 0, 1, 0)]
        c = collections.Counter()
        for p, s, e in Timeline(M * 1000, words, [('graphics', 1, g)] + spus).chain(0): c[short(p)] += (e - s) / M
        return { p: round(x, 2) for p, x in c.items() }
    ok = True
    def tasks(beside): return sorted({ x[2] for x in Timeline(M * 1000, { 1: '00_elf_X', 41: '40_elf_Y', 1000: 'label' }, [('graphics', 1, [(0, FLIP, 0, 0, 0), (40 * M, FLIP, 0, 1, 0)]), ('SPU0 x', 0, [(M, PROGRAM, 0, 0, 0), (9 * M, PROGRAM, 40, 0, 0), (20 * M, PROGRAM, 0, 0, 0), (30 * M, PROGRAM, 40, 0, 0)])], beside).spans })
    def check(what, got, want):
        nonlocal ok; good = got == want; ok &= good; print(f'{"ok   " if good else "WRONG"} {what}: {got}' + ('' if good else f', expected {want}'))
    check('graphics, two stages, graphics', run([spu(0, (14, 8, 20), (23, 20, 35)), spu(1, (14, 8, 19), (23, 20, 34))], [(8, 35)]), { 'graphics': 13.0, 'p14': 12.0, 'p23': 15.0 })
    check('a stage beside the chain does not count', run([spu(0, (14, 8, 20), (23, 20, 35)), spu(1, (1, 5, 17))], [(8, 35)]), { 'graphics': 13.0, 'p14': 12.0, 'p23': 15.0 })
    check('a gap nobody explains', run([spu(0, (14, 8, 20), (23, 22, 35))], [(8, 35)]), { 'graphics': 13.0, 'p14': 12.0, 'p23': 13.0, 'nothing': 2.0 })
    check('no SPU work at all', run([], [(8, 35)]), { 'graphics': 13.0, 'nothing': 27.0 })
    check('a stage goes before the graphics work beside it', run([spu(0, (32, 1, 8), (14, 8, 20))], [(9, 20)], 25), { 'graphics': 6.0, 'p32': 7.0, 'p14': 12.0 })
    check('a small task that ends with a stage', run([spu(0, (14, 8, 20), (23, 20.05, 35)), spu(1, (5, 19.5, 20.04))], [(8, 35)]), { 'graphics': 13.0, 'p14': 12.0, 'nothing': 0.05, 'p23': 14.95 })
    check('no wait at all', run([spu(0, (14, 8, 20))], []), { 'graphics': 40.0 })
    check('every ELF program is a task', tasks(()), ['00_elf_X', '40_elf_Y']); check('but those that run beside the pictures', tasks(('40',)), ['00_elf_X'])
    t = Timeline(M * 1000, words, [('graphics', 1, [(0, FLIP, 0, 0, 0), (40 * M, FLIP, 0, 1, 0)]), spu(0, (14, 8, 20)), spu(1)]); check('idle', t.idle(0, 40 * M), { 'SPU0': 28.0, 'SPU1': 40.0 })
    sys.exit(0 if ok else 1)
def of_game(given):
    if given: return () if given == 'none' else tuple(given.split(','))
    if not Path('game.txt').exists(): print('no game.txt here: every ELF program counts as a task of a picture (--beside)'); return ()
    sys.path.insert(0, str(Path(__file__).resolve().parents[1])); import game_file; v = tuple(game_file.of().spu.not_in_picture); print('beside the pictures, not counted: ' + (' '.join(v) or 'none, so game.txt says')); return v
if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); p.add_argument('file', nargs='?'); p.add_argument('--pictures'); p.add_argument('--chrome'); p.add_argument('--beside'); p.add_argument('--selftest', action='store_true'); o = p.parse_args()
    if o.selftest: selftest()
    if not o.file: p.error('which timeline?')
    first, count = (int(x) for x in o.pictures.split(':')) if o.pictures else (0, None); t = Timeline(*load(o.file), of_game(o.beside)); report(t, first, count, bool(o.pictures))
    if o.chrome: chrome(t, o.chrome)
