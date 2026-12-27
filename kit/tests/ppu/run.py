"""Test every instruction form the game uses: translated code against model.py.

usage: python ../kit/tests/ppu/run.py [--seed N] [--per-form WORDS] [--cases N] [--mutant N] [--strings]     in the folder of the game
Words are taken from the game itself (ppu --census), decoded by LLVM in WSL, run on random and awkward values.
--strings: only the words that are made here, so neither a game nor WSL is needed: lswi and stswi, which few games have, one word or more of each form in MADE, and the
cases of fixed(), whose inputs and results are written down. A few seconds. A run with a game tests them too.
--mutant N builds in mistake N of mutate.py.
"""
import argparse, collections, concurrent.futures as cf, os, random, struct, subprocess, sys, time
from fractions import Fraction as Q
from pathlib import Path
import numpy as np
sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / 'tools')]
import model, where

K, GAME = where.KIT, where.need_game(); T = GAME / 'build/tests'; PPU = Path(os.environ.get('PORT_PPU', GAME / 'build/tools/ppu.exe'))      # PORT_PPU: another translator, for planted mistakes
CL = where.CLANG_CL
BASE, MEM = 0x10000, 512
CASE = np.dtype([('index', '<u4'), ('trapped', '<u4'), ('r', '<u8', 32), ('f', '<u8', 32), ('v', 'V16', 32), ('cr', '<u4'), ('ca', '<u4'), ('ctr', '<u8'), ('lr', '<u8'), ('ra', '<u4'), ('rs', '<u4'), ('mem', 'V512')])
JUMPS = ('b', 'bl', 'bt', 'bf', 'bdnz', 'bdz', 'bclr', 'blr', 'blrl', 'bctr', 'bctrl', 'bcctr', 'bcctrl', 'bcl')
ELSEWHERE = {'mftb', 'mftbu', 'sc', 'mffs', 'mtfsf', 'mfspr', 'mtspr'}  # no result that a model could predict here

def by_hand(w):  # Cell only, LLVM does not know them
    return f"{ {519: 'lvlx', 551: 'lvrx', 647: 'stvlx', 679: 'stvrx'}[w >> 1 & 1023]}\t{w >> 21 & 31}, {w >> 16 & 31}, {w >> 11 & 31}"

def wrapping():  # masks that wrap around: the game has none, the translator claims to handle them
    g = random.Random(5); out = []
    for op, name in ((21, 'rlwinm'), (20, 'rlwimi'), (23, 'rlwnm')):
        for rc in (0, 1):
            for _ in range(4): s, a, b = g.randrange(32), g.randrange(32), g.randrange(32); me = g.randrange(0, 30); mb = g.randrange(me + 2, 32); out.append((op << 26 | s << 21 | a << 16 | b << 11 | mb << 6 | me << 1 | rc, f"{name}{'.' * rc}\t{a}, {s}, {b}, {mb}, {me}"))
    return out

def strings():  # lswi and stswi: every count from 1 to 32 (written as 0), registers that go on from r31 to r0, always with the address outside of what is loaded
    g = random.Random(7); out = []
    for xo, name in ((597, 'lswi'), (725, 'stswi')):
        for n in range(1, 33):
            for d in (g.randrange(1, 12), 31 if n <= 4 else 32 - (n - 1) // 4):          # the second one crosses from r31 to r0 as soon as there are two registers
                free = [a for a in range(1, 32) if (a - d) % 32 >= (n + 3) // 4]; a = g.choice(free) if name == 'lswi' or n % 3 else d or 1      # what is stored may be the address itself
                out.append((31 << 26 | d << 21 | a << 16 | n % 32 << 11 | xo << 1, f'{name}\t{d}, {a}, {n % 32}'))
    return out
# Forms that few games have, by their number: the test should not depend on the game that it is run with. (opcode, number, operands as LLVM writes them)
MADE = {'lhbrx': (31, 790, 'dab'), 'ldbrx': (31, 532, 'dab'), 'lvehx': (31, 39, 'dab'), 'stvebx': (31, 135, 'dab'), 'stvehx': (31, 167, 'dab'), 'stvlx': (31, 647, 'dab'), 'stvrx': (31, 679, 'dab'), 'dcbf': (31, 86, 'ab'), 'dcbst': (31, 54, 'ab'), 'mtcrf': (31, 144, 'md'),
        'vpkuhus': (4, 142, 'dab'), 'vpkuwus': (4, 206, 'dab'), 'vpkshus': (4, 270, 'dab'), 'vpkswss': (4, 462, 'dab'), 'vupkhsb': (4, 526, 'db'), 'vupklsb': (4, 654, 'db'), 'vupkhsh': (4, 590, 'db'), 'vupklsh': (4, 718, 'db'), 'vmulesh': (4, 840, 'dab'), 'vmulosh': (4, 328, 'dab'),
        'vmulouh': (4, 72, 'dab'), 'vmsumuhm': (4, 38, 'dabc'), 'vmsumshm': (4, 40, 'dabc'), 'vsl': (4, 452, 'dab'), 'vcmpbfp': (4, 966, 'dab'), 'vcmpbfp.': (4, 966 | 1024, 'dab'), 'vlogefp': (4, 458, 'db')}
def made():
    g = random.Random(9); out = []
    for name, (o, x, shape) in MADE.items():
        for i in range(4):
            f = dict(zip('dabc', g.sample(range(1, 32), 4)), m=g.randrange(1, 256))
            if i == 3 and name[0] in 'ls': f['a'] = 0      # loads and stores: without a register, not with what stands in r0
            word = o << 26 | sum(f[k] << {'d': 21, 'a': 16, 'b': 11, 'c': 6, 'm': 12}[k] for k in shape) | (x << 1 if o == 31 else x)
            out.append((word, f"{name}\t{', '.join(str(f[k]) for k in shape)}"))
    return out

def fixed():  # inputs and results written down from the books, not worked out by the model: chance meets these too seldom. (word, text, inputs, (register, result))
    tiny, least = 0x36A0000000000000, 0x3810000000000000; out = []      # 2^-149 and 2^-126, the smallest normal number of single precision
    for k, want in ((0x3FE0000000000000, 0), (0x3FD0000000000000, least)):      # times 1/2: 2^-126 - 2^-150 has 24 bits, stays below and is zero. Times 1/4: 2^-126 - 2^-151 has 25 and rounds up to 2^-126
        given = {('f', 2): tiny, ('f', 3): k, ('f', 4): least}; out += [(0xEC2220FC, 'fnmsubs\t1, 2, 3, 4', given, (('f', 1), want)), (0xEC2220F8, 'fmsubs\t1, 2, 3, 4', given, (('f', 1), want | 1 << 63))]
    lane = lambda *x: struct.pack('>4I', *x)      # in a vector: 4095 * 2^-75 times 4097 * 2^-75 is 2^-126 - 2^-150 too
    out.append((0x1043292E, 'vmaddfp\t2, 3, 4, 5', {('v', 3): lane(0x1FFFF000, 0x3F800000, 0, 0), ('v', 4): lane(0x20000800, 0x00800000, 0, 0), ('v', 5): bytes(16)}, (('v', 2), lane(0, 0x00800000, 0, 0))))
    for x, cut, nearest in ((-1.5, -1, -2), (-2.5, -2, -2), (1.5, 1, 2), (-0.25, 0, 0), (3e9, 0x7FFFFFFF, 0x7FFFFFFF), (-3e9, -1 << 31, -1 << 31), (float('nan'), -1 << 31, -1 << 31)):      # the sign goes on through the upper half
        for w, name, want in ((0xFC20301E, 'fctiwz', cut), (0xFC20301C, 'fctiw', nearest)): out.append((w, f'{name}\t1, 6', {('f', 6): struct.unpack('>Q', struct.pack('>d', x))[0]}, (('f', 1), want & model.M64)))
    return out
def refused():  # loading over the address: not allowed, also r0 when no register is named
    words = [31 << 26 | d << 21 | a << 16 | n << 11 | 597 << 1 for d, a, n in ((5, 5, 4), (5, 6, 8), (5, 12, 0), (30, 1, 16), (0, 0, 4), (31, 0, 8))] + [31 << 26 | d << 21 | n << 11 | xo << 1 for d, n, xo in ((5, 4, 597), (0, 4, 725))]
    (T / 'refused.txt').write_text('\n'.join(f'{w:08X}' for w in words) + '\n', newline='\n'); r = subprocess.run([PPU, '--words', T / 'refused.txt', T / 'refused.cpp'], capture_output=True, text=True); s = (T / 'refused.cpp').read_text()
    bad = [f'{w:08X} was translated' for w in words[:6] if f'unsupported {w:08X}' not in r.stderr] + [f'{w:08X} is not supported' for w in words[6:] if f'unsupported {w:08X}' in r.stderr]
    return bad + ['without a register the address is 0' for _ in 'x' if s.count('tmx::u32 e = 0;') != 2]

def decode():
    census = T / 'census.txt'; subprocess.run([PPU, '--census', GAME / 'exe/game/EBOOT.elf', census], check=True, stdout=subprocess.DEVNULL)
    words = [w for l in open(census) for w in l.split()[:1] if int(w, 16)]; hand = [w for w in words if int(w, 16) >> 26 == 31 and (int(w, 16) >> 1 & 1023) in (519, 551, 647, 679)]      # a word of 0 is no instruction
    skip = set(hand); words = [w for w in words if w not in skip]
    (T / 'words.txt').write_text('\n'.join(words) + '\n', newline='\n')
    subprocess.run(['wsl', '-d', where.WSL, '--', 'bash', '-s'], cwd=T, stdin=open(K / 'tests/ppu/decode.sh'), check=True, stdout=subprocess.DEVNULL)
    dis = ['\t'.join(l.split(None, 1)).rstrip() for l in open(T / 'words.dis')]
    if len(dis) != len(words): sys.exit(f'LLVM decoded {len(dis)} of {len(words)} words')
    forms = collections.defaultdict(list)
    for w, d in list(zip(words, dis)) + [(h, by_hand(int(h, 16))) for h in hand]:
        forms[d.split('\t')[0].strip()].append((int(w, 16), d))
    return forms

EDGE = [0, 1, 2, 31, 32, 63, 64, 0x7F, 0x80, 0x7FFF, 0x8000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFF80000000]
def rint(g):
    k = g.random()
    if k < .3: return g.choice(EDGE)
    if k < .5: return g.randrange(0, 200)
    if k < .7: return model.s32(g.getrandbits(32)) & model.M64
    return g.getrandbits(64)
FEDGE = [0, 0x80000000, 0x3F800000, 0xBF800000, 0x7F800000, 0xFF800000, 0x7FC00000, 0x00000001, 0x807FFFFF, 0x00800000, 0x7F7FFFFF, 0x4F000000, 0xCF000000, 0x4F800000, 0x3F000000, 0x3FC00000, 0x40200000, 0x4EFFFFFF]
def rsingle(g):
    k = g.random()
    if k < .2: return g.choice(FEDGE)
    if k < .6: return g.getrandbits(1) << 31 | g.randrange(118, 137) << 23 | g.getrandbits(23)
    if k < .75: return struct.unpack('>I', struct.pack('>f', g.randrange(-64, 64) / 4))[0]  # ties and exact cancellation
    if k < .9: return g.getrandbits(1) << 31 | g.randrange(118, 137) << 23 | g.getrandbits(4) << 19 | g.choice([0, 1, 0x7FFFF])
    return g.getrandbits(32)
def rdouble(g, singles):
    if singles or g.random() < .3: return model.widen(rsingle(g)) if g.random() < .97 else model.widen(g.choice(FEDGE))
    if g.random() < .15: return g.choice([0x41DFFFFFFFC00000, 0x41E0000000000000, 0xC1E0000000000000, 0x43E0000000000000, 0xC3E0000000000000, 0x3FE0000000000000, 0x4004000000000000, 0x7FF8000000000000])
    return g.getrandbits(1) << 63 | g.randrange(1023 - 70, 1023 + 70) << 52 | g.getrandbits(52)
def rvec(g):
    k = g.random()
    if k < .55: return b''.join(struct.pack('>I', rsingle(g)) for _ in range(4))
    if k < .65: return struct.pack('>I', rsingle(g)) * 4
    if k < .8: return bytes(g.choice([0, 1, 7, 15, 16, 31, 127, 128, 255]) for _ in range(16))
    return g.randbytes(16)

def rare(g, words):  # masks that wrap around, and results that overwrite an input: a small sample may contain neither
    wrap = [x for x in words if x[0] >> 26 in (20, 21, 23) and (x[0] >> 6 & 31) > (x[0] >> 1 & 31)]
    alias = [x for x in words if x[0] >> 26 in (4, 31, 59, 63) and x[0] >> 21 & 31 in (x[0] >> 16 & 31, x[0] >> 11 & 31)]
    return [x for v in (wrap, alias) for x in g.sample(v, min(6, len(v)))]

def prepare(g, word, text):
    op = text.split('\t')[0].strip().rstrip('.'); singles = op.endswith('s') or op == 'fsel'
    st = dict(r=[rint(g) for _ in range(32)], f=[rdouble(g, singles) for _ in range(32)], v=[rvec(g) for _ in range(32)], cr=g.getrandbits(32), ca=g.getrandbits(1), ctr=g.getrandbits(64), lr=g.getrandbits(64), res=(0, 0), mem=bytearray(g.randbytes(MEM)), base=BASE)
    if op.startswith('stf') or op == 'fcfid' or op == 'fmr': st['f'] = [x if g.random() < .5 else model.widen(g.getrandbits(32) & 0x807FFFFF) if g.random() < .5 else g.getrandbits(64) & ~(0x7FF << 52) | g.randrange(874, 2047) << 52 for x in st['f']]
    if op.startswith('lfs'):
        for i in range(0, MEM, 4): st['mem'][i:i + 4] = struct.pack('>I', rsingle(g))
    for k, same in (('v', lambda v: bytes(c ^ (g.getrandbits(1) << 7 if i % 4 == 0 else 0) for i, c in enumerate(v))), ('f', lambda d: d ^ g.getrandbits(1) << 63)):
        if op[0] == k and g.random() < .2:  # inputs that differ in sign only: ties, cancellation, +0 against -0
            z = [n for n in range(32) if g.random() < .5]; x = st[k][word >> 16 & 31]
            if g.random() < .5: x = bytes(16) if k == 'v' else 0
            for n in z: st[k][n] = same(x)
    if op in ('fmadds', 'fmsubs', 'fnmadds', 'fnmsubs') and g.random() < .3:  # a product halfway between two singles and a tiny addend: rounding twice goes wrong
        st['f'][word >> 11 & 31] = struct.unpack('>Q', struct.pack('>d', g.choice([-1, 1]) * 2.0 ** g.randrange(-60, -40)))[0]
        st['f'][word >> 16 & 31] = struct.unpack('>Q', struct.pack('>d', 3.0))[0]; st['f'][word >> 6 & 31] = struct.unpack('>Q', struct.pack('>d', float(g.randrange(2 ** 23 + 1, 2 ** 25 // 3, 2))))[0]
    if op == 'vsl': n = g.randrange(8); st['v'][word >> 11 & 31] = bytes(g.getrandbits(8) & ~7 | n for _ in range(16))      # anything else is undefined
    o = word >> 26; x = word >> 1 & 1023; a = word >> 16 & 31; b = word >> 11 & 31; ea = BASE + 160 + g.randrange(0, 128)
    memory = 32 <= o <= 55 or o in (58, 62) or op.startswith(('lvx', 'lve', 'lvl', 'lvr', 'stv')) or (o == 31 and op[0] in 'ls' and op.startswith(('lw', 'ls', 'ld', 'lb', 'lh', 'lf', 'st'))) or op == 'dcbz'
    if memory:
        big = g.choice([0, 0, g.getrandbits(32) << 32])   # the upper half of an address register is ignored
        if 'arx' in op or 'cx' in op: ea &= ~7
        if op in ('lswi', 'stswi'): st['r'][a] = ea | big
        elif o != 31:
            d = model.sx(word, 16) & (~3 if o in (58, 62) else ~0)
            if not a: return None
            st['r'][a] = (ea - d + big) & model.M64
        elif not a and op[-2:] != 'ux': st['r'][b] = ea | big
        elif a == b: ea &= ~1; st['r'][a] = ea // 2
        else: st['r'][a] = (ea - st['r'][b] + big) & model.M64
        if 'cx' in op: st['res'] = g.choice([(ea, 4), (ea, 8), (ea + 8, 4), (0, 0)]);
    return st

def near(x, want, rel):  # x: parsed result, want: exact value
    if want[0] != 'f': return x == want or (want[0] == 'n') == (x[0] == 'n') and x[0] == want[0] and x[1:] == want[1:]
    if abs(want[1]) < Q(2) ** -125: return x[0] == 'z' or x[0] == 'f' and abs(x[1]) < Q(2) ** -124
    if abs(want[1]) > Q(2) ** 127: return True
    return x[0] == 'f' and abs(x[1] - want[1]) <= abs(want[1]) * rel

def work(job):
    seed, cases, items, exe, name = job; g = random.Random(seed); recs, info = [], []; skipped = collections.Counter()
    for index, word, text, *given in items:
        for _ in range(1 if given else cases):
            st = prepare(g, word, text)
            if st is None: skipped[text.split('\t')[0]] += 1; break
            if given: [st[k].__setitem__(n, x) for (k, n), x in given[0].items()]
            try: m = model.Run(text, st)
            except model.Skip: skipped[text.split('\t')[0]] += 1; continue
            recs.append((index, 0, st['r'], st['f'], [np.void(v) for v in st['v']], st['cr'], st['ca'], st['ctr'], st['lr'], *st['res'], np.void(bytes(st['mem'])))); info.append((word, text, st, m, given))
    a = np.zeros(len(recs), CASE)
    for i, r in enumerate(recs): a[i] = r
    p, q = T / f'{name}.in', T / f'{name}.out'; a.tofile(p); subprocess.run([exe, p, q], check=True)
    o = np.fromfile(q, CASE); p.unlink(); q.unlink(); fails, count = [], collections.Counter()
    if len(o) != len(a): raise SystemExit('harness stopped early')
    R, FR, VR = o['r'].tolist(), o['f'].tolist(), o['v']
    for i, (word, text, st, m, given) in enumerate(info):
        form = text.split('\t')[0].strip(); count[form] += 1; bad = []
        special = {k[1] for k in m.near if k[0] in ('lane', 'v')}, {k[1] for k in m.near if k[0] == 'f'}, {k[1] for k in m.near if k[0] == 'field'}
        for n in range(32):
            if n not in special[2]:
                w = m.out.get(('r', n), st['r'][n]); k = model.M32 if n in m.low else model.M64
                if R[i][n] & k != w & k: bad.append(f'r{n}={R[i][n]:016X} expected {w:016X}')
            if n not in special[1]:
                w = m.out.get(('f', n), st['f'][n]); x = FR[i][n]
                if x != w and not (n in m.nan_f and model.D(x)[0] == 'n' == model.D(w)[0]): bad.append(f'f{n}={x:016X} expected {w:016X}')
            if n not in special[0]:
                w = m.out.get(('v', n), st['v'][n]); x = VR[i][n].tobytes()
                if x != w and not (n in m.nan_v and all(p == q or model.F(p)[0] == 'n' == model.F(q)[0] for p, q in zip(model.lanes(x, 4), model.lanes(w, 4)))): bad.append(f'v{n}={x.hex()} expected {w.hex()}')
        for (kind, n), w in m.near.items():
            if kind == 'lane': ok = VR[i][n].tobytes()[w[0]:w[0] + len(w[1])] == w[1]
            elif kind == 'field': ok = R[i][n] >> w[0] & 15 == w[1] >> w[0] & 15
            elif kind == 'f': ok = near(model.D(FR[i][n]), w[0], w[1])
            else: ok = all(near(model.F(x), y, w[1]) for x, y in zip(model.lanes(VR[i][n].tobytes(), 4), w[0]))
            if not ok: bad.append(f'{kind}{n}: got {R[i][n] if kind == "field" else FR[i][n] if kind == "f" else VR[i][n].tobytes().hex()} expected {w}')
        if given:
            (k, n), w = given[1]; show = lambda x: x.hex() if k == 'v' else f'{x:016X}'
            for who, x in (('the program', FR[i][n] if k == 'f' else VR[i][n].tobytes()), ('the model', m.out[k, n])):
                if x != w: bad.append(f'{who} says {show(x)}, written down is {show(w)}')
        for k in ('cr', 'ca', 'ctr', 'lr'):
            if int(o[k][i]) != m.out.get(k, st[k]): bad.append(f'{k}={int(o[k][i]):X} expected {m.out.get(k, st[k]):X}')
        mem = bytearray(st['mem'])
        for ea, b in m.stores.items(): mem[ea - BASE:ea - BASE + len(b)] = b
        if o['mem'][i].tobytes() != mem: bad.append('memory differs')
        if bool(o['trapped'][i]) != bool(m.trapped): bad.append('trap differs')
        if bad: fails.append((form, f'{word:08X} {text}'.replace('\t', ' '), bad[:3], [f"{st['f'][int(x)]:016X}" for x in m.a[1:4]] if form[0] == 'f' else [st['v'][int(x)].hex() for x in m.a[1:4] if 0 <= x < 32] if form[0] == 'v' else [f"{st['r'][int(x)]:016X}" for x in m.a[1:4] if 0 <= x < 32]))
    return count, skipped, fails

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--seed', type=int, default=1); ap.add_argument('--per-form', type=int, default=24); ap.add_argument('--cases', type=int, default=40)
    ap.add_argument('--mutant', type=int); ap.add_argument('--strings', action='store_true'); ap.add_argument('--jobs', type=int, default=min(24, os.cpu_count())); o = ap.parse_args(); t0 = time.time()
    T.mkdir(parents=True, exist_ok=True); tag = ('strings' if o.strings else 'plain') if o.mutant is None else f'mutant{o.mutant}'
    forms = {'lswi': [], 'stswi': []} if o.strings else decode() if o.mutant is None or not (T / 'forms.txt').exists() else None
    if forms is None:
        forms = collections.defaultdict(list)
        for l in open(T / 'forms.txt'): w, d = l.rstrip('\n').split('|'); forms[d.split('\t')[0].strip()].append((int(w, 16), d))
    elif not o.strings: (T / 'forms.txt').write_text(''.join(f'{w:08X}|{d}\n' for v in forms.values() for w, d in v), newline='\n')
    g = random.Random(o.seed); pick = []
    left_out = {f for f in forms if f.rstrip('.+-') in JUMPS or f in ELSEWHERE}
    for f in sorted(set(forms) - left_out): v = sorted(forms[f]); pick += g.sample(v, min(o.per_form, len(v))) + rare(g, v)
    pick = ([] if o.strings else pick + wrapping()) + strings() + made() + fixed()
    if o.mutant is None and (wrong := refused()): sys.exit('FAIL lswi and stswi: ' + '; '.join(wrong))
    (T / f'{tag}.txt').write_text('\n'.join(f'{w:08X}' for w, *_ in pick), newline='\n')
    subprocess.run([PPU, '--words', T / f'{tag}.txt', T / f'{tag}.cpp'], check=True)
    include = K / 'runtime/include'
    if o.mutant is not None:
        import mutate
        h, c = mutate.apply(o.mutant, (include / 'tmx/ppu.h').read_text(encoding='utf8'), (T / f'{tag}.cpp').read_text(encoding='utf8'))
        include = T / tag / 'include'; (include / 'tmx').mkdir(parents=True, exist_ok=True); (include / 'tmx/ppu.h').write_text(h, encoding='utf8'); (T / f'{tag}.cpp').write_text(c, encoding='utf8')
    exe = T / f'{tag}.exe'; flags = ['-nologo', '-std:c++20', '-O2', '-EHsc', '-D_CRT_SECURE_NO_WARNINGS', '-arch:AVX2', '-clang:-ffp-contract=off', f'-I{include}']
    (T / tag).mkdir(exist_ok=True); subprocess.run([CL, *flags, K / 'tests/ppu/harness.cpp', T / f'{tag}.cpp', f'-Fe{exe}', f'-Fo{T / tag}\\'], check=True, stdout=subprocess.DEVNULL)
    items = [(i, *p) for i, p in enumerate(pick)]; n = o.jobs
    with cf.ProcessPoolExecutor(n) as ex: res = list(ex.map(work, [(o.seed * 1000 + k, o.cases, items[k::n], exe, f'{tag}{k}') for k in range(n)]))
    count = sum((r[0] for r in res), collections.Counter()); skipped = sum((r[1] for r in res), collections.Counter()); fails = [f for r in res for f in r[2]]
    by = collections.Counter(f[0] for f in fails); shown = set()
    for f in fails:
        if f[0] not in shown and len(shown) < 40: shown.add(f[0]); print('FAIL', by[f[0]], 'of', count[f[0]], f[1], '|', '; '.join(f[2]), '| in', *f[3])
    untested = sorted(f for f in set(forms) - left_out | {d.split('\t')[0].strip() for _, d, *_ in pick} if not count[f])
    print(f'{sum(count.values()):,} cases, {len(count)} forms, {len(pick)} different words, {len(fails)} failures in {len(by)} forms, {time.time() - t0:.0f} s')
    print('without a case:', ', '.join(untested) or 'none'); print('tested elsewhere or not at all:', ', '.join(sorted(left_out)))
    sys.exit(bool(fails) or bool(untested))

if __name__ == '__main__': main()
