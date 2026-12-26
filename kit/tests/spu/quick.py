"""The shorter forms that the optimiser uses (quick.cpp), and what facts.py claims about results, against model.py: python quick.py [--seed N] [--rounds N] [--header DIR] [--translator DIR] [--only forms|facts]"""
import argparse, collections, importlib, os, random, struct, subprocess, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / 'tools')); import where; CL = where.CLANG_CL; T = where.need_game() / 'build/tests/spu'      # ROOT: the kit
FLAGS = ['-nologo', '-std:c++20', '-O2', '-EHsc', '-D_CRT_SECURE_NO_WARNINGS', '-DTMX_SPU_EVERY_CHANNEL', '-clang:-ffp-contract=off', '-clang:-frounding-math', '-Wno-unused-command-line-argument']; WAYS = {'narrow': ['-arch:AVX2'], 'wide': ['-clang:-march=x86-64-v4', '-clang:-mavx512vbmi']}
def two(x): return f'{{ 0x{x >> 64:X}ull, 0x{x & (1 << 64) - 1:X}ull }}'
def forms(g, facts, header, rounds, seed, t, runner):
    t.mkdir(parents=True, exist_ok=True); rows = []
    for _ in range(1500):
        q = g.random(); k = g.choice([lambda: g.randrange(16), lambda: 16 + g.randrange(16), lambda: g.randrange(32), lambda: g.randrange(256)]); k = int.from_bytes(bytes(k() if q < .9 else g.choice([0x80, 0xC0, 0xE0]) for _ in range(16)), 'big'); m, n, c = facts.picks(k); rows.append(f'{{ {two(k)}, {two(m)}, {two(n)}, {two(c)} }}')
    (t / 'picks.h').write_text('static const Pick kPicks[] = {\n' + ',\n'.join(rows) + '\n};\n'); bad = False
    for w, f in WAYS.items():
        d = t / w; d.mkdir(exist_ok=True); r = subprocess.run([CL, *FLAGS, *f, f'-I{header}', f'-I{t}', ROOT / 'tests/spu/quick.cpp', runner, f'-Fe{d}/quick.exe', f'-Fo{d}/'], capture_output=True, text=True)
        if r.returncode: print('does not compile', (r.stdout + r.stderr)[:900]); return True
        r = subprocess.run([d / 'quick.exe', str(rounds), str(seed)], capture_output=True, text=True); print(r.stdout, end=''); bad |= r.returncode != 0
        if r.returncode not in (0, 1): print(f'WRONG ended with {r.returncode:X}')
    return bad
def true(f, x, facts):  # is the fact right for this value (z 1 is about C++ variables, not about values)
    if x & f[0] or ~x & f[1]: return 'a known bit'
    if f[2] and any((x >> s & (1 << 8 * f[2]) - 1) not in (0, (1 << 8 * f[2]) - 1) for s in range(0, 128, 8 * f[2])): return 'a group of bytes'
    for s in facts.LANES:
        w = x >> s & 0xFFFFFFFF; m = w & 0x7FFFFFFF
        if f[3] is not None and m >= f[3] + 127 << 23: return 'the size'
        if f[4] == 2 and w and m < 0x800000: return 'canonical'
    return ''
def weaker(g, f, facts):  # something less that is still true
    if g.random() < .25: return f
    if g.random() < .15: return facts.NONE
    k = lambda: g.choice([0, facts.ALL, g.getrandbits(128), g.getrandbits(128) | g.getrandbits(128), facts.four(g.getrandbits(32)), facts.four(0xFFFF0000), facts.four(0x7F800000), facts.four(0x80000000), facts.four(255)])
    m = k(); e = f[3]
    if e is not None: e = g.choice([e, min(128, e + g.randrange(9)), None])
    return (f[0] & m, f[1] & m, g.choice([x for x in (0, 1, 2, 4) if x <= f[2]]), e, g.choice([0, f[4]]))
def claims(g, facts, isa, model, run, count):
    bad = collections.Counter(); n = collections.Counter(); made = run.rare(); shown = set(); masks = [facts.four(0xFFFFFFFF), 0, facts.four(0x80000000), facts.four(0x7FFFFFFF), facts.four(0xFFFFFF00), 0x00010203_04050607_08090A0B_0C0D0E0F, 0x10111213_00010203_80808080_1C1D1E1F, 0x08090A0B_80808080_18191A1B_00010203, 0x001010C0_E0800102_03040506_1F1E1D1C]
    for op, words in sorted(made.items()):
        if op in run.SKIP | run.STEP_ONLY | {'nop', 'lnop', 'hbr', 'hbra', 'hbrr', 'sync', 'dsync', 'wrch', 'fscrwr', 'rdch', 'rchcnt', 'fscrrd'} or op[:2] in ('st', 'lq'): continue
        w0 = words[0]; k0 = {t[k]: s for t, s in ((isa.RR, 21), (isa.RI7, 21), (isa.RI8, 22), (isa.RI16, 23), (isa.RI10, 24), (isa.RI18, 25), (isa.RRR, 28)) for k in t}
        shift = k0[op]
        for _ in range(count):
            w = w0 >> shift << shift | g.getrandbits(shift); i = isa.decode(w); i = i._replace(t=1, a=2, b=3, c=4); v = []
            for r in range(4):
                x = int.from_bytes(run.value(g, op if g.random() < .5 else 'fa' if g.random() < .5 else 'a'), 'big')
                if g.random() < .35: x = g.choice(masks)
                elif g.random() < .1: x = sum(g.choice([0, 0xFFFFFFFF]) << s for s in facts.LANES)
                v.append(x)
            f = [weaker(g, facts.const(x), facts) for x in v]                                          # t a b k
            for x, y in zip(v, f): assert not true(y, x, facts), 'the test itself'
            r = [bytes(16)] * 128; r[1:5] = [x.to_bytes(16, 'big') for x in v]; m = model.run(i, dict(r=r, ls=lambda at: bytes(16), pc=0x1000, fpscr=0))
            if 't' not in m: continue
            y = int.from_bytes(m['t'], 'big'); fact = facts.after(op, i.i, f[1], f[2], f[3], f[0]); n[op] += 1; no = true(fact, y, facts)
            if fact[4] == 1: no = no or 'raw out of nothing'
            if no: 
                bad[op] += 1
                if op not in shown: shown.add(op); print(f'WRONG facts.after({op}, {i.i}): {no}: {y:032X} from', *(f'{x:032X}' for x in v[1:] + v[:1]), fact)
    for _ in range(count * 40):  # meet, implies
        x = int.from_bytes(run.value(g, 'fa'), 'big'); a, b = weaker(g, facts.const(x), facts), weaker(g, facts.const(int.from_bytes(run.value(g, 'fa'), 'big')), facts); m = facts.meet(a, b)
        if true(m, x, facts) or not facts.implies(a, m) or not facts.implies(b, m): bad['meet'] += 1
        if facts.implies(a, b) and true(b, x, facts): bad['implies'] += 1
    print(f'facts: {sum(n.values()):,} results of {len(n)} instructions, wrong: {dict(bad) or "none"}'); return bool(bad)
if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--seed', type=int, default=1); ap.add_argument('--rounds', type=int, default=300000); ap.add_argument('--cases', type=int, default=400); ap.add_argument('--header', default=ROOT / 'runtime/include'); ap.add_argument('--translator', default=ROOT / 'tools/spu'); ap.add_argument('--out', default=T / 'quick'); ap.add_argument('--runner', default=ROOT / 'runtime/src/spu_run.cpp'); ap.add_argument('--only', choices=['forms', 'facts']); o = ap.parse_args()
    sys.path[:0] = [str(o.translator), str(ROOT / 'tests/spu')]; import facts, isa, model, run; g = random.Random(o.seed); bad = False
    if o.only != 'facts': bad |= forms(g, facts, o.header, o.rounds, o.seed, Path(o.out), o.runner)
    if o.only != 'forms': bad |= claims(g, facts, isa, model, run, o.cases)
    sys.exit(bad)
