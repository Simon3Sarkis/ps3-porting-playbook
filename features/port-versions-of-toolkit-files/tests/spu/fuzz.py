"""Made-up SPU programs, translated against interpreted: python fuzz.py [--seed N] [--programs N] [--translator DIR] [--header DIR] [--keep]
The programs have what the optimiser works on: loops with pointers and counters, floats of all sizes, constant shuffles, estimates, selects, constants in local store (some are
overwritten), calls between functions, values that live across them, channels. Half of them get interrupts in the middle. tests/spu/real.cpp runs them, for AVX2 and for AVX-512. The limits of sizes.json are made up too."""
import argparse, json, os, random, struct, subprocess, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; sys.path[:0] = [str(ROOT / 'tools/spu')]
import isa
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
CODE = {op: (k, n) for t, n in ((isa.RR, 21), (isa.RI7, 21), (isa.RI8, 22), (isa.RI16, 23), (isa.RI10, 24), (isa.RI18, 25), (isa.RRR, 28)) for k, op in t.items()}
def enc(op, t=0, a=0, b=0, k=0, i=0):
    v, n = CODE[op]; w = v << n
    if op in isa.RRR.values(): return w | t << 21 | b << 14 | a << 7 | k
    if op in isa.RI18.values(): return w | (i & 0x3FFFF) << 7 | t
    if op in isa.RI16.values(): return w | (i & 0xFFFF) << 7 | t
    if op in isa.RI10.values(): return w | (i & 1023) << 14 | a << 7 | t
    if op in isa.RI8.values(): return w | (i & 255) << 14 | a << 7 | t
    if op in isa.RI7.values(): return w | (i & 127) << 14 | a << 7 | t
    return w | b << 14 | a << 7 | t
F = list(range(2, 16)); I = list(range(16, 28)); M = [28, 29, 30]; P = [31, 32, 33, 34]; HIGH = list(range(80, 86))   # floats, integers, masks, pointers, and some that live across calls
FLOAT = [0, 0x80000000, 0x3F800000, 0xBF800000, 0x40490FDB, 0x7F7FFFFF, 0x7F800000, 0xFFFFFFFF, 0x00800000, 0x7F000000, 0x5F000000, 0x1F000000, 0x3A83126F, 1, 0x4F000000, 0xCF800001, 0x50123456, 0x53000000, 0x7E812345, 0xFEC00000]
def quad(g, calm=False):
    k = g.random()
    if calm and k < .5: return struct.pack('>4f', *(g.choice([0, 1, -1, .5, .25, -.75, 2, 3.14159, 100]) for _ in range(4)))
    if k < .3: return struct.pack('>4I', *[g.choice(FLOAT)] * 4)
    if k < .5: return struct.pack('>4I', *(g.choice(FLOAT) for _ in range(4)))
    if k < .75: return b''.join(bytes(range(4 * x, 4 * x + 4)) if x < 8 else b'\x80' * 4 for x in (g.randrange(9) for _ in range(4)))         # whole words
    if k < .95: return bytes(g.choice([g.randrange(32), g.randrange(32), 0x80, 0xC0, 0xE0]) for _ in range(16))
    return g.randbytes(16)
class Made:
    def __init__(s, g, kind, calm):   # calm: floats stay small, so that the quick version does not give up soon
        s.g = g; s.kind = kind; s.calm = calm; s.w = []; s.fix = []; s.at = {}; s.pool = [quad(g, calm) for _ in range(12)]; n = g.randrange(2, 5); s.depth = 0; s.link = [0] + [g.choice([0, 0, 0, 75]) for _ in range(n - 1)]   # the register a function is told in where to go back
        for f in range(n): s.function(f, n)
        while len(s.w) & 3: s.w.append(enc('nop', 0))
        for k, (at, op, t, what) in enumerate(s.fix): to = s.at[what] if isinstance(what, str) else len(s.w) + 4 * what; s.w[at] = enc(op, t, i=0x1000 + 4 * to if op == 'ila' else to - at)
        s.size = 4 * len(s.w); s.bytes = b''.join(struct.pack('>I', w) for w in s.w) + b''.join(s.pool)
    def put(s, op, *a, **k): s.w.append(enc(op, *a, **k))
    def to(s, op, t, what): s.fix.append((len(s.w), op, t, what)); s.w.append(0)
    def function(s, f, n):
        g = s.g; s.at[f'f{f}'] = len(s.w); keep = 60 + f; link = s.link[f]; s.put('ori', keep, link, i=0)
        for r in P: s.put('ila', r, i=0x21000 + 0x800 * (r - P[0]) + 16 * g.randrange(16))
        for r in M: s.to('lqr', r, g.randrange(len(s.pool)))
        if s.kind == 1:   # in job programs the translator counts on the calling convention: a function finds arguments in r3 to r11, nobody's values in r12 to r79 and r2
            for r in F + I:
                if not 3 <= r <= 11: s.to('lqr', r, g.randrange(len(s.pool))) if g.random() < .5 else s.put('ori', r, g.randrange(3, 12), i=0)
        for r in g.sample(HIGH, 3): s.put('ori', r, g.choice(F), i=0)
        s.body(f, n, g.randrange(2, 5)); s.put('ori', 3, g.choice(F + HIGH), i=0)
        if g.random() < .85: s.put('ori', link, keep, i=0); s.put('bi', 0, link)          # back to the caller, which goes on behind its call
        else: s.put('bi', 0, keep)                                                       # the translator does not see a return in this: a jump to anywhere
    def body(s, f, n, parts):
        g = s.g
        for _ in range(parts):
            k = g.random(); name = f'l{len(s.w)}'
            if k < .45 and s.depth < 2:  # a loop
                count = 40 + s.depth + 4 * f; s.depth += 1; s.put('il', count, i=g.randrange(1, 7)); s.at[name] = len(s.w); s.some(g.randrange(4, 30))
                if g.random() < .3: s.body(f, n, 1)
                if g.random() < .8: s.put('ai', *[g.choice(P)] * 2, i=g.choice([16, 32, -16, 4]))
                if g.random() < .3: x = g.choice(P); s.put('ai', x, g.choice(P), i=16)
                s.put('ai', count, count, i=-1); s.some(g.randrange(3)); s.to('brnz', count, name); s.depth -= 1
            elif k < .65: x = g.choice(I); s.put(g.choice(['cgti', 'ceqi', 'andi']), 50, x, i=g.randrange(4)); s.to(g.choice(['brz', 'brnz']), 50, name + 'e'); s.some(g.randrange(2, 14)); s.at[name + 'e'] = len(s.w)
            elif k < .85 and f + 1 < n: to = g.randrange(f + 1, n); s.to('brsl', s.link[to], f'f{to}')
            s.some(g.randrange(2, 16))
    def some(s, n):
        for _ in range(n): s.one()
    def one(s):
        g = s.g; k = g.random(); f = lambda: g.choice(F if g.random() < .93 else HIGH); x = lambda: g.choice(I); m = lambda: g.choice(M); put = s.put
        if k < .12: put('lqd', f(), g.choice(P), i=g.randrange(-3, 8))
        elif k < .15: put('lqx', f(), g.choice(P), g.choice(P[:1] + I[:1]) if g.random() < .3 else g.choice(I[:2]))
        elif k < .21: put('stqd', g.choice([f(), x(), g.choice(P)]), g.choice(P), i=g.randrange(-3, 8))
        elif k < .24: s.to('lqr', g.choice([f(), m()]), g.randrange(len(s.pool)))
        elif k < .245 and s.kind == 0: s.to('stqr', f(), g.randrange(len(s.pool)))      # a constant that is none
        elif k < .255 and s.kind == 0: s.to('ila', 51, g.randrange(len(s.pool))); put('stqd', f(), 51)   # the same, not seen by the translator
        elif k < .60 and s.calm and g.random() < .85: put(g.choice(['fa', 'fs', 'selb', 'and', 'ori']), f(), f(), g.choice([f(), m()]), m(), 0)
        elif k < .44: op = g.choice(['fma', 'fma', 'fnms', 'fms']); put(op, f(), f(), f(), f())
        elif k < .60: put(g.choice(['fa', 'fs', 'fm', 'fm']), f(), f(), f())
        elif k < .64:                                                                    # an estimate, what it is used for, and sometimes not
            a, b = g.sample(F, 2); put(g.choice(['frest', 'frsqest']), b, a); g.random() < .4 and s.one(); t = g.choice([a, b, f()]); put('fi', t, a if g.random() < .9 else f(), b); g.random() < .4 and put('stqd', t, g.choice(P))
        elif k < .70: a = m(); put(g.choice(['fcgt', 'fceq', 'fcmgt', 'fcmeq', 'cgt', 'clgt']), a, f(), f()); g.random() < .8 and put('selb', f(), f(), f(), a)
        elif k < .73: put(g.choice(['cflts', 'cfltu']), x(), f(), i=g.choice([173, 173, 160, 141, 200]))
        elif k < .76: put(g.choice(['csflt', 'cuflt']), f(), x(), i=g.choice([155, 155, 150, 141, 20]))
        elif k < .82: put('shufb', f(), f(), f(), m())
        elif k < .85: put(g.choice(['shlqbyi', 'rotqbyi', 'rotqmbyi']), f(), f(), i=g.choice([4, 8, 12, -4, -8, 0, 3]))
        elif k < .87: put(g.choice(['and', 'andc', 'or', 'xor']), f(), f(), m())
        elif k < .89: put(g.choice(['ilhu', 'il', 'ila', 'ilh', 'fsmbi']), g.choice([x(), f(), m()]), i=g.choice([0x3F80, 0x8000, 0x7FFF, 0xF0F0, 255, 0, 1]))
        elif k < .97: put(g.choice(['ai', 'andi', 'ori', 'xori', 'sfi', 'cgti', 'ceqi', 'clgti']), x(), x(), i=g.choice([1, 16, 255, -1, 0, 100])) if g.random() < .6 else put(g.choice(['a', 'sf', 'and', 'or', 'mpy', 'mpyu', 'ceq', 'cgt']), x(), x(), x())
        elif k < .985: put(g.choice(['rdch', 'wrch']), x(), a=g.randrange(70, 73))      # interrupts come behind these
        else: put(g.choice(['shli', 'rotmi', 'rotmai', 'roti']), x(), x(), i=g.choice([4, 31, -4, -8, -31, -20])) if g.random() < .6 else put(g.choice(['rotqby', 'shlqby', 'cwd', 'fsm', 'frest', 'cwx']), g.choice([x(), f()]), g.choice([f(), x()]), x())
AT0 = struct.pack('>4I', enc('ai', 79, 79, i=1), enc('iret', b=0x10), 0, 0)   # interrupts: counted in r79, then on where it was, with interrupts let in again
def elf(code):
    h = bytearray(116); h[:7] = b'\x7fELF\x01\x02\x01'; struct.pack_into('>HHIIII', h, 16, 2, 23, 1, 0x1000, 52, 0); struct.pack_into('>H', h, 42, 32); struct.pack_into('>H', h, 44, 2)
    struct.pack_into('>IIIIIIII', h, 52, 1, 128, 0x1000, 0x1000, len(code), len(code), 5, 128)
    struct.pack_into('>IIIIIIII', h, 84, 1, 128 + len(code), 0, 0, 16, 16, 5, 16); return bytes(h) + bytes(12) + code + AT0
def make(g, d, count):
    d.mkdir(parents=True, exist_ok=True); ps = []; sizes = {}
    for n in range(count):
        kind = n % 2; calm = n % 4 > 1; m = Made(g, kind, calm); name = f'{n:02}_made'; b = m.bytes + bytes(-len(m.bytes) % 16)
        if kind == 0: (d / f'{name}.elf').write_bytes(elf(b)); ps.append(dict(kind='elf', va=0, size=144 + len(b), entry=0x1000, name=name, loads=[dict(at=0x1000, file=128, bytes=m.size, memory=m.size, code=True), dict(at=0x1000 + m.size, file=128 + m.size, bytes=len(b) - m.size, memory=0, code=False), dict(at=0, file=128 + len(b), bytes=16, memory=16, code=True)], image=f'{name}.elf'))
        else: (d / f'{name}.bin').write_bytes(b); ps.append(dict(kind='job', va=0, size=len(b), header=[len(b), m.size, 0, 0, 0, 0, 0, 0, 0], image=f'{name}.bin'))
        q = sizes[f'p{n:02}'] = dict(limits={}, rare=[]); base = 0x1000 if kind == 0 else 0
        for k, w in enumerate(m.w):
            i = isa.decode(w)
            if i.op[0] == 'f' and g.random() < (.05 if calm else .5):
                for r in {i.a, i.b, i.c}: q['limits'][f'{base + 4 * k:X}:{r}'] = g.choice([14, 28, 42, 42, 64, 100, 128])
                if g.random() < .3: q['limits'][f'{base + 4 * k:X}:128'] = g.choice([42, 100, 999])
                if g.random() < .05: q['rare'].append(f'{base + 4 * k:X}')
    json.dump(dict(programs=ps), open(d / 'index.json', 'w')); json.dump(sizes, open(d / 'sizes.json', 'w'))
def run(seed, programs, t, translator=ROOT / 'tools/spu', header=ROOT / 'runtime/include', jobs=8, seeds=12, only=False, runner=ROOT / 'runtime/src/spu_run.cpp'):
    """-> (what is wrong or '', the last line). only: AVX2 alone"""
    make(random.Random(seed), t / 'images', programs); env = dict(os.environ, TMX_SIZES=str(t / 'images/sizes.json'), TMX_GEN=str(t / 'gen'), TMX_OUT=str(t / 'obj'), TMX_INC=str(header), TMX_RUN=str(runner), TMX_FLAGS='-DTMX_SPU_EVERY_CHANNEL'); env.update(TMX_WIDE='0') if only else None; env.pop('TMX_SPU_NARROW', None)
    r = subprocess.run([sys.executable, Path(translator) / 'translate.py', t / 'images', t / 'gen'], capture_output=True, text=True, env=env)
    if r.returncode: return ('' if 'AssertionError' in r.stderr else 'FAILED, ') + 'translator: ' + r.stderr.strip().split('\n')[-1][:200], ''
    r = subprocess.run([sys.executable, ROOT / 'tools/build_spu.py', str(jobs)], capture_output=True, text=True, env=env)
    if r.returncode: return 'FAILED, does not compile: ' + ' '.join([l for l in (r.stdout + r.stderr).split('\n') if 'error' in l.lower()][:3] or [f'{r.returncode:X}', r.stdout[-200:], r.stderr[-200:]]), ''
    r = subprocess.run([CL, '-nologo', '-std:c++20', '-O2', '-EHsc', '-arch:AVX2', '-clang:-ffp-contract=off', '-clang:-frounding-math', '-D_CRT_SECURE_NO_WARNINGS', '-DTMX_SPU_EVERY_CHANNEL', '-Wno-deprecated-declarations', f'-I{header}', ROOT / 'tests/spu/real.cpp', t / 'obj/spu.lib', f'-Fe{t / "real.exe"}', f'-Fo{t}/', '-link', '-STACK:33554432'], capture_output=True, text=True)
    if r.returncode: return 'FAILED, real.cpp does not compile: ' + r.stdout[-300:], ''
    wrong = ''; last = ''
    for narrow in ('1',) if only else ('', '1'):
        for s in range(seeds):
            e = dict(os.environ); e.pop('TMX_SPU_NARROW', None); e.update(TMX_SPU_NARROW=narrow) if narrow else None
            try: r = subprocess.run([t / 'real.exe', t / 'images', '0', '1', str(seed * 100 + s)], capture_output=True, text=True, env=e, timeout=200)
            except subprocess.TimeoutExpired: return 'no end', ''
            last = (r.stdout.strip().split('\n') or [''])[-1]
            if r.returncode: wrong += ('AVX2: ' if narrow else 'AVX-512 or AVX2: ') + r.stdout.strip().split('\n')[0][:200] + f' ({r.returncode:X}) '
    return wrong, last
if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--seed', type=int, default=1); ap.add_argument('--programs', type=int, default=24); ap.add_argument('--states', type=int, default=25, help='random registers and store for every program: 6 times this many'); ap.add_argument('--translator', default=ROOT / 'tools/spu'); ap.add_argument('--header', default=ROOT / 'runtime/include'); o = ap.parse_args(); t0 = time.time()
    wrong, last = run(o.seed, o.programs, ROOT / f'build/tests/spu/fuzz{o.seed}', o.translator, o.header, seeds=o.states); print(wrong or 'nothing different'); print(last, f'{o.states} times, {time.time() - t0:.0f} s'); sys.exit(bool(wrong))
