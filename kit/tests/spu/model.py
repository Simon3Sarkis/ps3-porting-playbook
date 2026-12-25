"""An independent model of the SPU's instructions in exact arithmetic, after the SPU ISA 1.2. Registers are 16 guest bytes.
run(insn, state) -> dict with 't' (new register), 'store' (address, bytes), 'pc', 'channel', 'halt'. Shares only the decoder with the translator,
and that is checked against the Linux kernel's table (opcodes.py)."""
from fractions import Fraction as Q
M = 0xFFFFFFFF
sx = lambda x, n: ((x & ((1 << n) - 1)) ^ (1 << (n - 1))) - (1 << (n - 1))
U = lambda v, n: [int.from_bytes(v[k:k + n], 'big') for k in range(0, 16, n)]
S = lambda v, n: [sx(x, 8 * n) for x in U(v, n)]
J = lambda xs, n: b''.join((int(x) & ((1 << 8 * n) - 1)).to_bytes(n, 'big') for x in xs)
P0 = lambda x: J([x, 0, 0, 0], 4)
# single precision, extended range: exponent 255 is a number, below the normal range is zero, results are cut
def num(b): e = b >> 23 & 255; return Q(0) if e == 0 else (-1 if b >> 31 else 1) * Q((b & 0x7FFFFF) | 0x800000) * Q(2) ** (e - 150)
def lg(v): e = v.numerator.bit_length() - v.denominator.bit_length(); return e if Q(2) ** e <= v else e - 1
def cut(v):
    if v == 0: return 0
    s = 0x80000000 if v < 0 else 0; v = abs(v); e = lg(v)
    if e > 128: return s | 0x7FFFFFFF
    if e < -126: return 0
    m = v / Q(2) ** (e - 23); return s | (e + 127) << 23 | (m.numerator // m.denominator) & 0x7FFFFF
trunc = lambda v: (abs(v.numerator) // v.denominator) * (-1 if v < 0 else 1)
clamp = lambda x, a, b: max(a, min(b, x))
# double precision: ('n',), ('i', s), ('z', s) or ('f', value); operands below the normal range are zero
def dbl(b):
    s, e, f = b >> 63, b >> 52 & 2047, b & ((1 << 52) - 1)
    if e == 2047: return ('n',) if f else ('i', s)
    return ('z', s) if e == 0 else ('f', (-1 if s else 1) * Q(f | 1 << 52) * Q(2) ** (e - 1075))
def pack(x, how, eb=11, fb=52, flush=False):
    top, bias = (1 << eb) - 1, (1 << (eb - 1)) - 1
    if x[0] == 'n': return top << fb | 1 << (fb - 1)
    if x[0] != 'f': return x[1] << (eb + fb) | (top << fb if x[0] == 'i' else 0)
    v = abs(x[1]); s = int(x[1] < 0); e = max(lg(v), 1 - bias); m = v / Q(2) ** (e - fb); n = m.numerator // m.denominator; r = m - n
    up = r > 0 and (how == 0 and (r > Q(1, 2) or r == Q(1, 2) and n & 1) or how == 2 and not s or how == 3 and s); n += bool(up)
    if n >> (fb + 1): n >>= 1; e += 1
    if n < 1 << fb: return s << (eb + fb) | (0 if flush else n)
    if e > bias: big = how == 0 or how == 2 and not s or how == 3 and s; return s << (eb + fb) | (top << fb if big else (top << fb) - 1)
    return s << (eb + fb) | (e + bias) << fb | n & ((1 << fb) - 1)
neg = lambda x: x if x[0] == 'n' else (x[0], 1 - x[1]) if x[0] != 'f' else ('f', -x[1])
sg = lambda x: int(x[1] < 0) if x[0] == 'f' else x[1]
def mul(a, b):
    if 'n' in (a[0], b[0]): return ('n',)
    s = sg(a) ^ sg(b); k = a[0] + b[0]
    if 'i' in k: return ('n',) if 'z' in k else ('i', s)
    return ('z', s) if 'z' in k else ('f', a[1] * b[1])
def add(a, b, how):
    if 'n' in (a[0], b[0]): return ('n',)
    if a[0] == 'i': return ('n',) if b[0] == 'i' and a[1] != b[1] else a
    if b[0] == 'i': return b
    if a[0] == b[0] == 'z': return a if a[1] == b[1] else ('z', int(how == 3))
    if a[0] == 'z': return b
    if b[0] == 'z': return a
    v = a[1] + b[1]; return ('f', v) if v else ('z', int(how == 3))

def shift(x, n, bits, kind):
    if kind == 'l': return x << n if n < bits else 0
    if kind == 'a': return sx(x, bits) >> n
    return x >> n
rol = lambda x, n, b: (x << n | x >> (b - n)) & ((1 << b) - 1)
CMP = {'ceq': lambda x, y: x == y, 'cgt': lambda x, y: x > y, 'clgt': lambda x, y: x > y}
size = lambda op, stem: {'b': 1, 'h': 2, '': 4}[op[len(stem):].rstrip('i')]

def run(i, st):
    op = i.op; r = st['r']; a, b, k, t = r[i.a], r[i.b], r[i.c], r[i.t]; a0, b0 = U(a, 4)[0], U(b, 4)[0]; ls = st['ls']; pc = st['pc']; imm = i.i; o = {'pc': pc + 4}
    def T(v): assert len(v) == 16, op; o['t'] = v
    def each(n, f, *v): T(J([f(*x) for x in zip(*[U(y, n) for y in v])], n))
    def eachs(n, f, *v): T(J([f(*x) for x in zip(*[S(y, n) for y in v])], n))
    whole = int.from_bytes(a, 'big'); ALL = (1 << 128) - 1; W = lambda x: (x & ALL).to_bytes(16, 'big')
    if op[:3] in ('lqd', 'lqx', 'lqa', 'lqr', 'stq'):
        at = {'d': a0 + imm * 16, 'x': a0 + b0, 'a': imm * 4, 'r': pc + imm * 4}[op[-1]] & 0x3FFF0
        if op[0] == 'l': T(ls(at))
        else: o['store'] = (at, t)
    elif op in ('il', 'ila'): T(J([imm] * 4, 4))
    elif op == 'ilh': T(J([imm] * 8, 2))
    elif op == 'ilhu': T(J([imm << 16] * 4, 4))
    elif op == 'iohl': each(4, lambda x: x | imm & 0xFFFF, t)
    elif op in ('fsmbi', 'fsmb'): m = imm if op == 'fsmbi' else a0; T(bytes(255 * (m >> (15 - n) & 1) for n in range(16)))
    elif op == 'fsmh': T(J([-(a0 >> (7 - n) & 1) for n in range(8)], 2))
    elif op == 'fsm': T(J([-(a0 >> (3 - n) & 1) for n in range(4)], 4))
    elif op in ('gb', 'gbh', 'gbb'): v = U(a, {'gb': 4, 'gbh': 2, 'gbb': 1}[op]); T(P0(sum((x & 1) << (len(v) - 1 - n) for n, x in enumerate(v))))
    elif op[0] == 'c' and op[1:] in ('bd', 'hd', 'wd', 'dd', 'bx', 'hx', 'wx', 'dx'):
        n = {'b': 1, 'h': 2, 'w': 4, 'd': 8}[op[1]]; at = a0 + (imm if op[2] == 'd' else b0) & 15 & -n; v = bytearray(range(16, 32)); v[at:at + n] = {1: b'\3', 2: b'\2\3', 4: bytes(range(4)), 8: bytes(range(8))}[n]; T(bytes(v))
    elif op in ('ah', 'a'): each(2 if op == 'ah' else 4, lambda x, y: x + y, a, b)
    elif op in ('ahi', 'ai'): each(2 if op == 'ahi' else 4, lambda x: x + imm, a)
    elif op in ('sfh', 'sf'): each(2 if op == 'sfh' else 4, lambda x, y: y - x, a, b)
    elif op in ('sfhi', 'sfi'): each(2 if op == 'sfhi' else 4, lambda x: imm - x, a)
    elif op == 'addx': each(4, lambda x, y, z: x + y + (z & 1), a, b, t)
    elif op == 'sfx': each(4, lambda x, y, z: y + (x ^ M) + (z & 1), a, b, t)
    elif op == 'cg': each(4, lambda x, y: x + y >> 32, a, b)
    elif op == 'cgx': each(4, lambda x, y, z: x + y + (z & 1) >> 32, a, b, t)
    elif op == 'bg': each(4, lambda x, y: y + (x ^ M) + 1 >> 32, a, b)
    elif op == 'bgx': each(4, lambda x, y, z: y + (x ^ M) + (z & 1) >> 32, a, b, t)
    elif op[:3] == 'mpy':
        ai, bi, au, bu = S(a, 2), S(b, 2), U(a, 2), U(b, 2); w = range(4); lo = lambda v: [v[2 * n + 1] for n in w]; hi = lambda v: [v[2 * n] for n in w]; old = U(t, 4)
        v = {'mpy': lambda: [x * y for x, y in zip(lo(ai), lo(bi))], 'mpyu': lambda: [x * y for x, y in zip(lo(au), lo(bu))], 'mpyi': lambda: [x * imm for x in lo(ai)], 'mpyui': lambda: [x * (imm & 0xFFFF) for x in lo(au)],
             'mpya': lambda: [x * y + z for x, y, z in zip(lo(ai), lo(bi), U(k, 4))], 'mpyh': lambda: [x * y << 16 for x, y in zip(hi(au), lo(bu))], 'mpys': lambda: [x * y >> 16 for x, y in zip(lo(ai), lo(bi))],
             'mpyhh': lambda: [x * y for x, y in zip(hi(ai), hi(bi))], 'mpyhha': lambda: [x * y + z for x, y, z in zip(hi(ai), hi(bi), old)], 'mpyhhu': lambda: [x * y for x, y in zip(hi(au), hi(bu))], 'mpyhhau': lambda: [x * y + z for x, y, z in zip(hi(au), hi(bu), old)]}[op](); T(J(v, 4))
    elif op == 'clz': each(4, lambda x: 32 - x.bit_length(), a)
    elif op == 'cntb': each(1, lambda x: bin(x).count('1'), a)
    elif op == 'avgb': each(1, lambda x, y: x + y + 1 >> 1, a, b)
    elif op == 'absdb': each(1, lambda x, y: abs(x - y), a, b)
    elif op == 'sumb': T(b''.join(sum(b[n:n + 4]).to_bytes(2, 'big') + sum(a[n:n + 4]).to_bytes(2, 'big') for n in range(0, 16, 4)))
    elif op == 'xsbh': each(2, lambda x: sx(x, 8), a)
    elif op == 'xshw': each(4, lambda x: sx(x, 16), a)
    elif op == 'xswd': each(8, lambda x: sx(x, 32), a)
    elif op in ('and', 'andc', 'or', 'orc', 'xor', 'nand', 'nor', 'eqv'): each(4, {'and': lambda x, y: x & y, 'andc': lambda x, y: x & ~y, 'or': lambda x, y: x | y, 'orc': lambda x, y: x | ~y, 'xor': lambda x, y: x ^ y, 'nand': lambda x, y: ~(x & y), 'nor': lambda x, y: ~(x | y), 'eqv': lambda x, y: ~(x ^ y)}[op], a, b)
    elif op == 'orx': v = U(a, 4); T(P0(v[0] | v[1] | v[2] | v[3]))
    elif op.rstrip('i')[:3] in ('and', 'xor') or op in ('ori', 'orbi', 'orhi'): stem = op[:3] if op[0] != 'o' else 'or'; f = {'and': lambda x: x & imm, 'or': lambda x: x | imm, 'xor': lambda x: x ^ imm}[stem]; each(size(op, stem), f, a)
    elif op == 'selb': each(4, lambda x, y, z: x & ~z | y & z, a, b, k)
    elif op == 'shufb': ab = a + b; T(bytes(0 if x >> 6 == 2 else 255 if x >> 5 == 6 else 128 if x >> 5 == 7 else ab[x & 31] for x in k))
    elif op.startswith(('shlq', 'rotq')):
        if op.endswith('bybi'): n = b0 >> 3
        else: n = imm if op[-1] == 'i' and op[-2:] != 'bi' or op.endswith('bii') else b0
        bits = 'by' not in op; kind = op[:5]
        if kind == 'rotqm': n = -n & (7 if bits else 31); T(W(whole >> (n if bits else 8 * n)))
        elif kind[:4] == 'shlq': n &= 7 if bits else 31; T(W(whole << (n if bits else 8 * n)))
        else: n &= 7 if bits else 15; T(W(rol(whole, n if bits else 8 * n, 128)))
    elif op.startswith(('shl', 'rot')):
        x = op[3:]; kind = 'l' if op[0] == 's' else 'r'
        if x[:2] == 'hm': x = 'mh' + x[2:]  # rothm, but rotmah
        if kind == 'r' and x[:1] == 'm': kind = 'm'; x = x[1:]
        if kind == 'm' and x[:1] == 'a': kind = 'a'; x = x[1:]
        n = 2 if x[:1] == 'h' else 4; bits = 8 * n; f = {'l': lambda v, c: shift(v, c & 2 * bits - 1, bits, 'l'), 'r': lambda v, c: rol(v, c & bits - 1, bits), 'm': lambda v, c: shift(v, -c & 2 * bits - 1, bits, 'u'), 'a': lambda v, c: shift(v, -c & 2 * bits - 1, bits, 'a')}[kind]
        each(n, (lambda v: f(v, imm)) if x[-1:] == 'i' else f, *((a,) if x[-1:] == 'i' else (a, b)))
    elif op.startswith(('ceq', 'cgt', 'clgt')):
        stem = 'clgt' if op[1] == 'l' else op[:3]; n = size(op, stem); f = CMP[stem]; mask = (1 << 8 * n) - 1; imm = sx(imm, 8) if n == 1 else imm  # bytes use the low 8 bits only
        if op[-1] == 'i': (each if stem == 'clgt' else eachs)(n, (lambda x: -f(x, imm & mask)) if stem == 'clgt' else lambda x: -f(x, imm), a)
        else: (each if stem == 'clgt' else eachs)(n, lambda x, y: -f(x, y), a, b)
    elif op in ('fa', 'fs', 'fm'): f = {'fa': lambda x, y: x + y, 'fs': lambda x, y: x - y, 'fm': lambda x, y: x * y}[op]; each(4, lambda x, y: cut(f(num(x), num(y))), a, b)
    elif op in ('fma', 'fms', 'fnms'): f = {'fma': lambda x, y, z: x * y + z, 'fms': lambda x, y, z: x * y - z, 'fnms': lambda x, y, z: z - x * y}[op]; each(4, lambda x, y, z: cut(f(num(x), num(y), num(z))), a, b, k)
    elif op in ('fceq', 'fcmeq', 'fcgt', 'fcmgt'): g = abs if 'm' in op else lambda x: x; f = CMP['ceq' if op[-1] == 'q' else 'cgt']; each(4, lambda x, y: -f(g(num(x)), g(num(y))), a, b)
    elif op in ('csflt', 'cuflt'): (eachs if op[1] == 's' else each)(4, lambda x: cut(Q(x) / Q(2) ** (155 - imm & 127)), a)
    elif op == 'cflts': each(4, lambda x: clamp(trunc(num(x) * Q(2) ** (173 - imm & 127)), -1 << 31, (1 << 31) - 1), a)
    elif op == 'cfltu': each(4, lambda x: clamp(trunc(num(x) * Q(2) ** (173 - imm & 127)), 0, M), a)
    elif op in ('frest', 'frsqest'): o['estimate'] = [num(x) for x in U(a, 4)]
    elif op == 'fi': each(4, fi, a, b)
    elif op[0] == 'd' and op != 'dsync':
        how = [st['fpscr'] >> 10 & 3, st['fpscr'] >> 8 & 3]; v = []
        for n in range(2):
            x, y, z = (dbl(U(q, 8)[n]) for q in (a, b, t)); h = how[n]
            if op in ('dfa', 'dfs'): q = pack(add(x, y if op == 'dfa' else neg(y), h), h)
            elif op == 'dfm': q = pack(mul(x, y), h)
            else: q = pack(add(mul(x, y), z if op in ('dfma', 'dfnma') else neg(z), h), h); q = q ^ 1 << 63 if op[2] == 'n' and q != 0x7FF8 << 48 else q
            v.append(q)
        T(J(v, 8))
    elif op == 'fesd':
        def f(x): e = x >> 23 & 255; s = x >> 31; return s << 63 if e == 0 else (0x7FF8 << 48 if x & 0x7FFFFF else s << 63 | 0x7FF << 52) if e == 255 else pack(('f', num(x)), 0)
        v = U(a, 4); T(J([f(v[0]), f(v[2])], 8))
    elif op == 'frds': v = [pack(dbl(x), st['fpscr'] >> (10 - 2 * n) & 3, 8, 23, True) for n, x in enumerate(U(a, 8))]; T(J([v[0], 0, v[1], 0], 4))
    elif op == 'fscrrd': T(P0(st['fpscr']))
    elif op == 'fscrwr': o['fpscr'] = a0 & 0xF00
    elif op == 'rdch': T(P0(0xC0000000 | i.a))
    elif op == 'rchcnt': T(P0(0xD0000000 | i.a))
    elif op == 'wrch': o['channel'] = (i.a, U(t, 4)[0])
    elif op in ('nop', 'lnop', 'sync', 'dsync', 'hbr', 'hbra', 'hbrr'): pass
    elif op in ('br', 'bra', 'brsl', 'brasl', 'brz', 'brnz', 'brhz', 'brhnz'):
        x = U(t, 4)[0]; to = imm * 4 + (0 if op[2:3] == 'a' else pc) & 0x3FFFC
        if op in ('brsl', 'brasl'): T(P0(pc + 4))
        if {'brz': x == 0, 'brnz': x != 0, 'brhz': x & 0xFFFF == 0, 'brhnz': x & 0xFFFF != 0}.get(op, True): o['pc'] = to
    elif op in ('bi', 'bisl', 'biz', 'binz', 'bihz', 'bihnz'):
        x = U(t, 4)[0]
        if op == 'bisl': T(P0(pc + 4))
        if {'biz': x == 0, 'binz': x != 0, 'bihz': x & 0xFFFF == 0, 'bihnz': x & 0xFFFF != 0}.get(op, True):
            o['pc'] = a0 & 0x3FFFC; de = imm & 0x30
            if de: o['interrupts'] = de == 0x10
    elif op[0] == 'h':
        y = imm if op[-1] == 'i' else sx(b0, 32); x = sx(a0, 32)
        o['halt'] = x == y if op[:3] == 'heq' else x > y if op[:3] == 'hgt' else x & M > y & M
    else: raise KeyError(op)
    return o
def fi(x, b):
    e = b >> 23 & 255
    if e == 0: return 0
    v = Q(1) + Q(b >> 10 & 0x1FFF, 1 << 13) - Q(b & 0x3FF, 1 << 13) * Q(x & 0x7FFFF, 1 << 19); return cut((-1 if b >> 31 else 1) * v * Q(2) ** (e - 127))
