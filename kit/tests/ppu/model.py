"""An independent model of the PPU instructions, written from the architecture books and working on LLVM's disassembly text.

It shares nothing with the translator: other language, other decoder, exact integer and rational arithmetic instead of the
host's instructions. run(text, state) returns what the instruction changes.
"""
import math
import struct
from fractions import Fraction as Q

M64, M32 = (1 << 64) - 1, (1 << 32) - 1
s32 = lambda x: ((x & M32) ^ 0x80000000) - 0x80000000
s64 = lambda x: ((x & M64) ^ (1 << 63)) - (1 << 63)
sx = lambda x, n: ((x & ((1 << n) - 1)) ^ (1 << (n - 1))) - (1 << (n - 1))
clamp = lambda x, a, b: a if x < a else b if x > b else x

# ---- floating point. A number is ('n',) for NaN, ('i', sign), ('z', sign) or ('f', Fraction)
def parse(bits, eb, fb):
    s, e, f = bits >> (eb + fb), bits >> fb & ((1 << eb) - 1), bits & ((1 << fb) - 1)
    if e == (1 << eb) - 1: return ('n',) if f else ('i', s)
    if e == 0: v = Q(f) * Q(2) ** (2 - (1 << (eb - 1)) - fb)
    else: v = Q(f | 1 << fb) * Q(2) ** (e - ((1 << (eb - 1)) - 1) - fb)
    return ('z', s) if v == 0 else ('f', -v if s else v)

def ilog2(v):  # floor of log2 of a positive fraction
    e = v.numerator.bit_length() - v.denominator.bit_length()
    return e if Q(2) ** e <= v else e - 1

def pack(x, eb, fb, flush=True):
    """Nearest, ties to even; results below the normal range become zero when `flush`.

    Whether a result lies below is asked after rounding to full precision, as the PC does it (see the head of ppu.h). Rounded as a denormal, with fewer
    bits, 2^-126 - 2^-150 would become the smallest normal number; it is zero here."""
    top, bias = (1 << eb) - 1, (1 << (eb - 1)) - 1
    if x[0] == 'n': return top << fb | 1 << (fb - 1)
    if x[0] == 'i': return x[1] << (eb + fb) | top << fb
    if x[0] == 'z': return x[1] << (eb + fb)
    v, s = abs(x[1]), int(x[1] < 0)
    e = ilog2(v) if flush else max(ilog2(v), 1 - bias)
    m = v / Q(2) ** (e - fb); n = m.numerator // m.denominator; r = m - n
    if r > Q(1, 2) or (r == Q(1, 2) and n & 1): n += 1
    if n >> (fb + 1): n >>= 1; e += 1
    if n < 1 << fb or e < 1 - bias: return s << (eb + fb) | (0 if flush else n)
    return s << (eb + fb) | (top << fb if e > bias else (e + bias) << fb | n & ((1 << fb) - 1))

D = lambda b: parse(b, 11, 52)
F = lambda b: parse(b, 8, 23)
def Fz(b):  # vector input: denormals count as zero
    return ('z', b >> 31) if not b & 0x7F800000 else F(b)
to_d = lambda x: pack(x, 11, 52)
to_f = lambda x: pack(x, 8, 23)
to_single = lambda x: to_d(F(to_f(x)))  # rounded to single, kept as a double
sgn = lambda x: x[1] if x[0] in 'iz' else int(x[1] < 0)
def neg(x): return x if x[0] == 'n' else (x[0], 1 - x[1]) if x[0] in 'iz' else ('f', -x[1])
def mul(a, b):
    if 'n' in (a[0], b[0]): return ('n',)
    s = sgn(a) ^ sgn(b); k = a[0] + b[0]
    if 'i' in k: return ('n',) if 'z' in k else ('i', s)
    return ('z', s) if 'z' in k else ('f', a[1] * b[1])
def add(a, b):
    if 'n' in (a[0], b[0]): return ('n',)
    if a[0] == 'i': return ('n',) if b[0] == 'i' and a[1] != b[1] else a
    if b[0] == 'i': return b
    if a[0] == 'z' and b[0] == 'z': return ('z', a[1] & b[1])
    if a[0] == 'z': return b
    if b[0] == 'z': return a
    v = a[1] + b[1]; return ('f', v) if v else ('z', 0)
def div(a, b):
    if 'n' in (a[0], b[0]) or a[0] == b[0] in ('i', 'z'): return ('n',)
    s = sgn(a) ^ sgn(b)
    if a[0] == 'i' or b[0] == 'z': return ('i', s)
    if b[0] == 'i' or a[0] == 'z': return ('z', s)
    return ('f', a[1] / b[1])
def sqrt(a):
    if a[0] == 'z' or a == ('i', 0): return a
    if a[0] != 'f' or a[1] < 0: return ('n',)
    v = a[1]; k = 160; n = v.numerator * v.denominator << 2 * k; r = math.isqrt(n)
    return ('f', Q(2 * r + (r * r != n), v.denominator << (k + 1)))  # below the last bit: sticky
def less(a, b):  # neither is NaN
    val = lambda x: (0, 0) if x[0] == 'z' else (-1 if x[1] else 1, 0) if x[0] == 'i' else (0, x[1])
    return val(a) < val(b)
def same(a, b): return not less(a, b) and not less(b, a)
def whole(x, how):  # to an integer: 'z' cut, 'n' nearest even, 'p' up, 'm' down
    f = x.numerator // x.denominator
    if how == 'm': return f
    if how == 'p': return -((-x.numerator) // x.denominator)
    if how == 'z': return f if x >= 0 else -((-x.numerator) // x.denominator)
    r = x - f; return f + (r > Q(1, 2) or (r == Q(1, 2) and f & 1))
def to_int(x, how, lo, hi, nan):
    if x[0] == 'n': return nan
    if x[0] == 'i': return lo if x[1] else hi
    return 0 if x[0] == 'z' else clamp(whole(x[1], how), lo, hi)
def widen(b):  # lfs: every bit pattern
    e = b >> 23 & 255; f = b & 0x7FFFFF
    if e == 255: return (b >> 31) << 63 | 0x7FF << 52 | f << 29
    return pack(F(b), 11, 52)
def narrow(d):  # stfs
    e = d >> 52 & 2047
    if e > 896 or not d & (M64 >> 1): return (d >> 62) << 30 | d >> 29 & 0x3FFFFFFF
    if 874 <= e: return (d >> 63) << 31 | ((d & ((1 << 52) - 1) | 1 << 52) >> 29) >> (897 - e)
    return (d >> 63) << 31

# ---- helpers
def mask(mb, me):
    a, b = M64 >> mb, M64 << (63 - me) & M64
    return a & b if mb <= me else a | b
rol64 = lambda x, n: (x << n | x >> (64 - n)) & M64 if n else x
def rol32(x, n): x &= M32; y = (x << n | x >> (32 - n)) & M32 if n else x; return y << 32 | y
lanes = lambda v, n: [int.from_bytes(v[i:i + n], 'big') for i in range(0, 16, n)]
slanes = lambda v, n: [sx(x, 8 * n) for x in lanes(v, n)]
join = lambda xs, n: b''.join((int(x) & ((1 << 8 * n) - 1)).to_bytes(n, 'big') for x in xs)

class Skip(Exception): pass

LOADS = {'lbz': (1, 0), 'lhz': (2, 0), 'lwz': (4, 0), 'ld': (8, 0), 'lha': (2, 1), 'lwa': (4, 1)}
STORES = {'stb': 1, 'sth': 2, 'stw': 4, 'std': 8}

class Run:
    """st: dict with r, f (64-bit ints), v (16 guest bytes), cr (32 bits), ca, ctr, lr, res (address, size), mem (bytearray), base."""
    def __init__(self, text, st):
        self.s = st; self.out = {}; self.nan_f = set(); self.nan_v = set(); self.low = set(); self.near = {}
        self.stores = {}; self.trapped = False
        op, _, rest = text.partition('\t'); self.op = op.strip()
        self.a = [x.strip() for x in rest.replace('(', ',').replace(')', '').split(',')] if rest.strip() else []
        self.a = [int(x, 0) for x in self.a]
        self.rc = self.op.endswith('.'); self.op = self.op.rstrip('.')
        fn = getattr(self, 'i_' + self.op, None)
        if fn: fn(*self.a)
        else: self.general()

    r = lambda self, n: self.s['r'][n]
    f = lambda self, n: D(self.s['f'][n])
    v = lambda self, n: self.s['v'][n]
    def set_r(self, n, x, low_only=False):
        x &= M64; self.out['r', n] = x
        if low_only: self.low.add(n)
        if self.rc: self.cmp(0, s64(x), 0)
    def cr_bits(self, f, lt, gt, eq, so):
        c = self.out.get('cr', self.s['cr']); k = 28 - 4 * f
        self.out['cr'] = c & ~(15 << k) | (lt << 3 | gt << 2 | eq << 1 | so) << k
    def cmp(self, f, a, b): self.cr_bits(f, a < b, a > b, a == b, 0)
    def set_f(self, n, bits):
        self.out['f', n] = bits; self.nan_f.add(n)
    def set_v(self, n, b, floats=False):
        self.out['v', n] = b
        if floats: self.nan_v.add(n)
    def store(self, ea, b): self.stores[ea & M32] = bytes(b)
    def load(self, ea, n):
        o = (ea & M32) - self.s['base']
        if not 0 <= o <= len(self.s['mem']) - n: raise Skip
        return bytes(self.s['mem'][o:o + n])
    def ea(self, a, b): return ((self.r(a) if a else 0) + self.r(b)) & M32

    # ---- families
    def general(self):
        op, a = self.op, self.a
        if op.startswith('l') and self.memory(op, True) or op.startswith('st') and self.memory(op, False): return
        if op in ARITH: return self.arith(op, *a)
        if op in LOGIC: return self.set_r(a[0], LOGIC[op](self.r(a[1]), self.r(a[2])))
        if op in FLOAT: return self.float(op)
        if op in VEC: return self.vector(op)
        if op.startswith('vcmp'): return self.vcmp(op)
        if op.startswith('cr'): return self.crop(op)
        raise Skip(op)

    def memory(self, op, load):
        for suffix, update, indexed in (('ux', 1, 1), ('u', 1, 0), ('x', 0, 1), ('', 0, 0)):
            if not op.endswith(suffix): continue
            stem = op[:len(op) - len(suffix)] if suffix else op
            if stem in (LOADS if load else STORES) or stem in ('lfs', 'lfd', 'stfs', 'stfd') and load == (stem[0] == 'l'): break
        else: return False
        if indexed: t, ra, rb = self.a; ea = (self.r(ra) if ra or update else 0) + self.r(rb)
        else: t, d, ra = self.a; ea = (self.r(ra) if ra or update else 0) + d
        if load:
            if stem == 'lfs': self.out['f', t] = widen(int.from_bytes(self.load(ea, 4), 'big'))
            elif stem == 'lfd': self.out['f', t] = int.from_bytes(self.load(ea, 8), 'big')
            else:
                n, signed = LOADS[stem]; x = int.from_bytes(self.load(ea, n), 'big'); self.out['r', t] = (sx(x, 8 * n) if signed else x) & M64
        else:
            if stem == 'stfs': b = narrow(self.s['f'][t]).to_bytes(4, 'big')
            elif stem == 'stfd': b = self.s['f'][t].to_bytes(8, 'big')
            else: n = STORES[stem]; b = (self.r(t) & ((1 << 8 * n) - 1)).to_bytes(n, 'big')
            self.load(ea, len(b)); self.store(ea, b)
        if update: self.out['r', ra] = ea & M64
        return True

    def i_lhbrx(self, t, a, b): self.out['r', t] = int.from_bytes(self.load(self.ea(a, b), 2), 'little')
    def i_ldbrx(self, t, a, b): self.out['r', t] = int.from_bytes(self.load(self.ea(a, b), 8), 'little')
    def i_lwbrx(self, t, a, b): self.out['r', t] = int.from_bytes(self.load(self.ea(a, b), 4), 'little')
    def i_stwbrx(self, t, a, b): self.store(self.ea(a, b), (self.r(t) & M32).to_bytes(4, 'little'))
    def string(self, a, n): n = n or 32; return (self.r(a) if a else 0) & M32, [min(4, n - k) for k in range(0, n, 4)]      # where, and how many bytes go to each register
    def i_lswi(self, t, a, n):
        ea, parts = self.string(a, n); b = self.load(ea, sum(parts))
        for k, size in enumerate(parts): self.out['r', (t + k) % 32] = int.from_bytes(b[4 * k:4 * k + size].ljust(4, b'\0'), 'big')
    def i_stswi(self, t, a, n): ea, parts = self.string(a, n); self.load(ea, sum(parts)); self.store(ea, b''.join((self.r((t + k) % 32) & M32).to_bytes(4, 'big')[:size] for k, size in enumerate(parts)))
    def i_stfiwx(self, t, a, b): self.store(self.ea(a, b), (self.s['f'][t] & M32).to_bytes(4, 'big'))
    def i_lwarx(self, t, a, b): self.out['r', t] = int.from_bytes(self.load(self.ea(a, b), 4), 'big')
    def i_ldarx(self, t, a, b): self.out['r', t] = int.from_bytes(self.load(self.ea(a, b), 8), 'big')
    def cond(self, t, a, b, n):
        ea = self.ea(a, b); ok = self.s['res'] == (ea, n)
        if ok: self.store(ea, (self.r(t) & ((1 << 8 * n) - 1)).to_bytes(n, 'big'))
        self.cr_bits(0, 0, 0, ok, 0)
    def i_stwcx(self, t, a, b): self.cond(t, a, b, 4)
    def i_stdcx(self, t, a, b): self.cond(t, a, b, 8)
    def i_dcbz(self, a, b): self.load(self.ea(a, b) & ~127, 128); self.store(self.ea(a, b) & ~127, bytes(128))
    def i_dcbt(self, *a): pass
    i_dcbf = i_dcbst = i_nop = i_sync = i_lwsync = i_isync = i_eieio = i_dcbt
    def i_lvx(self, t, a, b): self.set_v(t, self.load(self.ea(a, b) & ~15, 16))
    i_lvxl = i_lvx
    def i_lvewx(self, t, a, b):  # only the addressed word is defined
        ea = self.ea(a, b) & ~3; self.load(ea, 4); self.near['lane', t] = (ea & 15, self.load(ea, 4))
    def i_stvx(self, t, a, b): self.load(self.ea(a, b) & ~15, 16); self.store(self.ea(a, b) & ~15, self.v(t))
    i_stvxl = i_stvx
    def i_stvewx(self, t, a, b): ea = self.ea(a, b) & ~3; self.store(ea, self.v(t)[ea & 15:(ea & 15) + 4])
    def i_lvlx(self, t, a, b): ea = self.ea(a, b); n = 16 - (ea & 15); self.set_v(t, self.load(ea, n) + bytes(16 - n))
    def i_lvrx(self, t, a, b): ea = self.ea(a, b); n = ea & 15; self.set_v(t, bytes(16 - n) + (self.load(ea - n, n) if n else b''))
    def i_lvehx(self, t, a, b): ea = self.ea(a, b) & ~1; self.near['lane', t] = (ea & 15, self.load(ea, 2))      # only the addressed half is defined
    def i_stvebx(self, t, a, b): ea = self.ea(a, b); self.store(ea, self.v(t)[ea & 15:(ea & 15) + 1])
    def i_stvehx(self, t, a, b): ea = self.ea(a, b) & ~1; self.store(ea, self.v(t)[ea & 15:(ea & 15) + 2])
    def i_stvlx(self, t, a, b): ea = self.ea(a, b); n = 16 - (ea & 15); self.load(ea, n); self.store(ea, self.v(t)[:n])
    def i_stvrx(self, t, a, b):
        ea = self.ea(a, b); n = ea & 15
        if n: self.load(ea - n, n); self.store(ea - n, self.v(t)[16 - n:])
    def i_lvsl(self, t, a, b): n = self.ea(a, b) & 15; self.set_v(t, bytes(range(n, n + 16)))
    def i_lvsr(self, t, a, b): n = self.ea(a, b) & 15; self.set_v(t, bytes(range(16 - n, 32 - n)))

    # ---- integer
    def arith(self, op, t, a, b=None):
        x = self.r(a); y = self.r(b) if b is not None else 0; ca = self.s['ca']
        if op in ('sub', 'subc'): x, y = y, x; op = {'sub': 'subf', 'subc': 'subfc'}[op]  # LLVM's swapped alias
        carry = lambda s: self.out.__setitem__('ca', s >> 64)
        if op in ('add', 'subf', 'neg'): return self.set_r(t, x + y if op == 'add' else y - x if op == 'subf' else -x)
        full = {'addc': (x, y, 0), 'subfc': (x ^ M64, y, 1), 'adde': (x, y, ca), 'subfe': (x ^ M64, y, ca), 'addze': (x, 0, ca), 'subfze': (x ^ M64, 0, ca), 'addme': (x, M64, ca), 'subfme': (x ^ M64, M64, ca)}
        if op in full: s = sum(full[op]); carry(s); return self.set_r(t, s)
        if op == 'mullw': return self.set_r(t, s32(x) * s32(y))
        if op == 'mulld': return self.set_r(t, x * y)
        if op == 'mulhw': return self.set_r(t, s32(x) * s32(y) >> 32, True)
        if op == 'mulhwu': return self.set_r(t, (x & M32) * (y & M32) >> 32, True)
        if op == 'mulhd': return self.set_r(t, s64(x) * s64(y) >> 64)
        if op == 'mulhdu': return self.set_r(t, x * y >> 64)
        n, sg = (32 if 'w' in op else 64), not op.endswith('u')
        p, q = (sx(x, n), sx(y, n)) if sg else (x & ((1 << n) - 1), y & ((1 << n) - 1))
        if q == 0 or (q == -1 and p == -(1 << (n - 1))): raise Skip
        z = abs(p) // abs(q); self.set_r(t, -z if (p < 0) != (q < 0) else z, n == 32)
    def i_addic(self, t, a, i): s = self.r(a) + (i & M64); self.out['ca'] = s >> 64; self.set_r(t, s)
    def i_subfic(self, t, a, i): s = (self.r(a) ^ M64) + (i & M64) + 1; self.out['ca'] = s >> 64; self.set_r(t, s)
    def i_addi(self, t, a, i): self.set_r(t, self.r(a) + i)
    def i_addis(self, t, a, i): self.set_r(t, self.r(a) + (sx(i, 16) << 16))
    def i_li(self, t, i): self.set_r(t, i)
    def i_lis(self, t, i): self.set_r(t, sx(i, 16) << 16)
    def i_mulli(self, t, a, i): self.set_r(t, self.r(a) * i)
    def i_ori(self, a, s, i): self.set_r(a, self.r(s) | i)
    def i_oris(self, a, s, i): self.set_r(a, self.r(s) | i << 16)
    def i_xori(self, a, s, i): self.set_r(a, self.r(s) ^ i)
    def i_xoris(self, a, s, i): self.set_r(a, self.r(s) ^ i << 16)
    def i_andi(self, a, s, i): self.set_r(a, self.r(s) & i)
    def i_andis(self, a, s, i): self.set_r(a, self.r(s) & i << 16)
    def i_mr(self, a, s): self.set_r(a, self.r(s))
    def i_not(self, a, s): self.set_r(a, ~self.r(s))
    def i_extsb(self, a, s): self.set_r(a, sx(self.r(s), 8))
    def i_extsh(self, a, s): self.set_r(a, sx(self.r(s), 16))
    def i_extsw(self, a, s): self.set_r(a, s32(self.r(s)))
    def i_cntlzw(self, a, s): self.set_r(a, 32 - (self.r(s) & M32).bit_length())
    def i_cntlzd(self, a, s): self.set_r(a, 64 - self.r(s).bit_length())
    def i_slw(self, a, s, b): n = self.r(b) & 63; self.set_r(a, (self.r(s) & M32) << n & M32 if n < 32 else 0)
    def i_srw(self, a, s, b): n = self.r(b) & 63; self.set_r(a, (self.r(s) & M32) >> n)
    def i_sld(self, a, s, b): n = self.r(b) & 127; self.set_r(a, self.r(s) << n if n < 64 else 0)
    def i_srd(self, a, s, b): n = self.r(b) & 127; self.set_r(a, self.r(s) >> n)
    def shift_right(self, a, x, n): self.out['ca'] = int(x < 0 and x & ((1 << n) - 1) != 0); self.set_r(a, x >> n)
    def i_sraw(self, a, s, b): self.shift_right(a, s32(self.r(s)), self.r(b) & 63)
    def i_srad(self, a, s, b): self.shift_right(a, s64(self.r(s)), self.r(b) & 127)
    def i_srawi(self, a, s, n): self.shift_right(a, s32(self.r(s)), n)
    def i_sradi(self, a, s, n): self.shift_right(a, s64(self.r(s)), n)
    def i_rlwinm(self, a, s, sh, mb, me): self.set_r(a, rol32(self.r(s), sh) & mask(mb + 32, me + 32))
    def i_rlwnm(self, a, s, b, mb, me): self.set_r(a, rol32(self.r(s), self.r(b) & 31) & mask(mb + 32, me + 32))
    def i_rlwimi(self, a, s, sh, mb, me): k = mask(mb + 32, me + 32); self.set_r(a, rol32(self.r(s), sh) & k | self.r(a) & ~k)
    def i_slwi(self, a, s, n): self.i_rlwinm(a, s, n, 0, 31 - n)
    def i_srwi(self, a, s, n): self.i_rlwinm(a, s, 32 - n, n, 31)
    def i_clrlwi(self, a, s, n): self.i_rlwinm(a, s, 0, n, 31)
    def i_rotlwi(self, a, s, n): self.i_rlwinm(a, s, n, 0, 31)
    def i_rotlw(self, a, s, b): self.i_rlwnm(a, s, b, 0, 31)
    def i_rldicl(self, a, s, sh, mb): self.set_r(a, rol64(self.r(s), sh) & mask(mb, 63))
    def i_rldicr(self, a, s, sh, me): self.set_r(a, rol64(self.r(s), sh) & mask(0, me))
    def i_rldic(self, a, s, sh, mb): self.set_r(a, rol64(self.r(s), sh) & mask(mb, 63 - sh))
    def i_rldimi(self, a, s, sh, mb): k = mask(mb, 63 - sh); self.set_r(a, rol64(self.r(s), sh) & k | self.r(a) & ~k)
    def i_rldcl(self, a, s, b, mb): self.set_r(a, rol64(self.r(s), self.r(b) & 63) & mask(mb, 63))
    def i_sldi(self, a, s, n): self.i_rldicr(a, s, n, 63 - n)
    def i_clrldi(self, a, s, n): self.i_rldicl(a, s, 0, n)
    def i_rotldi(self, a, s, n): self.i_rldicl(a, s, n, 0)
    def compare(self, a, wide, signed, imm):
        f, x, y = a if len(a) == 3 else (0, *a)
        n = 64 if wide else 32; k = (lambda v: sx(v, n)) if signed else (lambda v: v & ((1 << n) - 1))
        self.cmp(f, k(self.r(x)), k(y if imm else self.r(y)))
    def i_cmpw(self, *a): self.compare(a, 0, 1, 0)
    def i_cmpd(self, *a): self.compare(a, 1, 1, 0)
    def i_cmplw(self, *a): self.compare(a, 0, 0, 0)
    def i_cmpld(self, *a): self.compare(a, 1, 0, 0)
    def i_cmpwi(self, *a): self.compare(a, 0, 1, 1)
    def i_cmpdi(self, *a): self.compare(a, 1, 1, 1)
    def i_cmplwi(self, *a): self.compare(a, 0, 0, 1)
    def i_cmpldi(self, *a): self.compare(a, 1, 0, 1)
    def i_twu(self, a, b): self.trapped = self.r(a) & M32 != self.r(b) & M32 or self.r(a) & M32 == self.r(b) & M32
    def i_twnei(self, a, i): self.trapped = s32(self.r(a)) != i
    def i_trap(self): self.trapped = True
    def crop(self, op):
        d, a, b = self.a if len(self.a) == 3 else (*self.a, self.a[-1]); c = self.s['cr']; x, y = c >> (31 - a) & 1, c >> (31 - b) & 1
        q = {'crand': x & y, 'cror': x | y, 'crxor': x ^ y, 'crnand': 1 - (x & y), 'crnor': 1 - (x | y), 'creqv': 1 - (x ^ y), 'crandc': x & (1 - y), 'crorc': x | (1 - y), 'crnot': 1 - x, 'crmove': x}[op]
        self.out['cr'] = c & ~(1 << (31 - d)) | q << (31 - d)
    def i_mcrf(self, d, s): x = self.s['cr'] >> (28 - 4 * s) & 15; self.cr_bits(d, x >> 3, x >> 2 & 1, x >> 1 & 1, x & 1)
    def i_mfcr(self, t): self.out['r', t] = self.s['cr']
    def i_mfocrf(self, t, m): self.near['field', t] = 28 - 4 * (7 - m.bit_length() + 1), self.s['cr']  # the rest is undefined
    def i_mtocrf(self, m, s):
        k = sum(15 << 4 * i for i in range(8) if m >> i & 1); self.out['cr'] = self.s['cr'] & ~k | self.r(s) & k
    i_mtcrf = i_mtocrf
    def i_mtcr(self, s): self.i_mtocrf(255, s)
    def i_mflr(self, t): self.out['r', t] = self.s['lr']
    def i_mfctr(self, t): self.out['r', t] = self.s['ctr']
    def i_mtlr(self, s): self.out['lr'] = self.r(s)
    def i_mtctr(self, s): self.out['ctr'] = self.r(s)

    # ---- scalar floating point
    def float(self, op):
        one = op.endswith('s') and op not in ('fabs', 'fnabs'); k = op[1:-1] if one else op[1:]; res = to_single if one else to_d
        x = [self.f(i) for i in self.a[1:]]
        y = {'add': lambda: add(*x), 'sub': lambda: add(x[0], neg(x[1])), 'mul': lambda: mul(*x), 'div': lambda: div(*x), 'sqrt': lambda: sqrt(x[0]),
             'madd': lambda: add(mul(x[0], x[1]), x[2]), 'msub': lambda: add(mul(x[0], x[1]), neg(x[2])),
             'nmadd': lambda: neg(add(mul(x[0], x[1]), x[2])), 'nmsub': lambda: neg(add(mul(x[0], x[1]), neg(x[2])))}[k]()
        self.set_f(self.a[0], res(y))
    def i_frsp(self, t, b): self.set_f(t, to_single(self.f(b)))
    def i_fres(self, t, b): self.near['f', t] = div(('f', Q(1)), self.f(b)), Q(1, 256), True
    def i_frsqrte(self, t, b): self.near['f', t] = div(('f', Q(1)), sqrt(self.f(b))), Q(1, 32), False
    def i_fmr(self, t, b): self.out['f', t] = self.s['f'][b]
    def i_fneg(self, t, b): self.out['f', t] = self.s['f'][b] ^ 1 << 63
    def i_fabs(self, t, b): self.out['f', t] = self.s['f'][b] & M64 >> 1
    def i_fnabs(self, t, b): self.out['f', t] = self.s['f'][b] | 1 << 63
    def i_fsel(self, t, a, c, b): x = self.f(a); self.out['f', t] = self.s['f'][c if x[0] == 'z' or x[0] != 'n' and not sgn(x) else b]
    def i_fcmpu(self, f, a, b):
        x, y = self.f(a), self.f(b)
        if 'n' in (x[0], y[0]): self.cr_bits(f, 0, 0, 0, 1)
        else: self.cr_bits(f, less(x, y), less(y, x), same(x, y), 0)
    def i_fctiwz(self, t, b, how='z'): self.out['f', t] = to_int(self.f(b), how, -1 << 31, (1 << 31) - 1, -1 << 31) & M64      # with its sign through the upper half: programs hand this to fcfid as it is
    def i_fctiw(self, t, b): self.i_fctiwz(t, b, 'n')
    def i_fctidz(self, t, b, how='z'): self.out['f', t] = to_int(self.f(b), how, -1 << 63, (1 << 63) - 1, -1 << 63) & M64
    def i_fctid(self, t, b): self.i_fctidz(t, b, 'n')
    def i_fcfid(self, t, b): n = s64(self.s['f'][b]); self.set_f(t, to_d(('f', Q(n)) if n else ('z', 0)))

    # ---- vectors
    def vector(self, op):
        n, kind, fn = VEC[op]; d, *src = self.a
        if kind == 'float': self.set_v(d, join([to_f(fn(*x)) for x in zip(*[[Fz(e) for e in lanes(self.v(s), 4)] for s in src])], 4), True)
        else: self.set_v(d, join([fn(*x) for x in zip(*[(slanes if kind == 's' else lanes)(self.v(s), n) for s in src])], n))
    def vcmp(self, op):
        d, a, b = self.a; k = op[4:]
        if k.endswith('fp'):
            x, y = ([Fz(e) for e in lanes(self.v(i), 4)] for i in (a, b)); ok = lambda p, q: 'n' not in (p[0], q[0]); n = 4
            fn = {'eqfp': lambda p, q: ok(p, q) and same(p, q), 'gefp': lambda p, q: ok(p, q) and not less(p, q), 'gtfp': lambda p, q: ok(p, q) and less(q, p)}[k]
        else:
            n = {'b': 1, 'h': 2, 'w': 4}[k[-1]]; get = slanes if k.startswith('gts') else lanes; x, y = get(self.v(a), n), get(self.v(b), n)
            fn = (lambda p, q: p == q) if k.startswith('equ') else (lambda p, q: p > q)
        z = [fn(p, q) for p, q in zip(x, y)]; self.set_v(d, join([-1 if q else 0 for q in z], n))
        if self.rc: self.cr_bits(6, all(z), 0, not any(z), 0)
    def i_vsel(self, d, a, b, c): x, y, k = (int.from_bytes(self.v(i), 'big') for i in (a, b, c)); self.set_v(d, (x & ~k | y & k).to_bytes(16, 'big'))
    def i_vperm(self, d, a, b, c): t = self.v(a) + self.v(b); self.set_v(d, bytes(t[i & 31] for i in self.v(c)))
    def i_vsldoi(self, d, a, b, n): self.set_v(d, (self.v(a) + self.v(b))[n:n + 16])
    def bitwise(self, d, a, b, fn): self.set_v(d, bytes(fn(x, y) & 255 for x, y in zip(self.v(a), self.v(b))))
    def i_vand(self, d, a, b): self.bitwise(d, a, b, lambda x, y: x & y)
    def i_vandc(self, d, a, b): self.bitwise(d, a, b, lambda x, y: x & ~y)
    def i_vor(self, d, a, b): self.bitwise(d, a, b, lambda x, y: x | y)
    def i_vxor(self, d, a, b): self.bitwise(d, a, b, lambda x, y: x ^ y)
    def i_vnor(self, d, a, b): self.bitwise(d, a, b, lambda x, y: ~(x | y))
    def i_vnot(self, d, a): self.i_vnor(d, a, a)
    def i_vmr(self, d, a): self.set_v(d, self.v(a))
    def merge(self, d, a, b, n, o): x, y = lanes(self.v(a), n), lanes(self.v(b), n); h = len(x) // 2; self.set_v(d, join([e for i in range(h) for e in (x[i + o * h], y[i + o * h])], n))
    def i_vmrghb(self, d, a, b): self.merge(d, a, b, 1, 0)
    def i_vmrghh(self, d, a, b): self.merge(d, a, b, 2, 0)
    def i_vmrghw(self, d, a, b): self.merge(d, a, b, 4, 0)
    def i_vmrglb(self, d, a, b): self.merge(d, a, b, 1, 1)
    def i_vmrglh(self, d, a, b): self.merge(d, a, b, 2, 1)
    def i_vmrglw(self, d, a, b): self.merge(d, a, b, 4, 1)
    def i_vspltb(self, d, b, i): self.set_v(d, self.v(b)[i:i + 1] * 16)
    def i_vsplth(self, d, b, i): self.set_v(d, self.v(b)[2 * i:2 * i + 2] * 8)
    def i_vspltw(self, d, b, i): self.set_v(d, self.v(b)[4 * i:4 * i + 4] * 4)
    def i_vspltisb(self, d, i): self.set_v(d, join([i] * 16, 1))
    def i_vspltish(self, d, i): self.set_v(d, join([i] * 8, 2))
    def i_vspltisw(self, d, i): self.set_v(d, join([i] * 4, 4))
    def i_vpkuwum(self, d, a, b): self.set_v(d, join(lanes(self.v(a), 4) + lanes(self.v(b), 4), 2))
    def pack2(self, d, a, b, get, n, lo, hi): self.set_v(d, join([clamp(x, lo, hi) for x in get(self.v(a), n) + get(self.v(b), n)], n // 2))
    def i_vpkuhus(self, d, a, b): self.pack2(d, a, b, lanes, 2, 0, 255)
    def i_vpkuwus(self, d, a, b): self.pack2(d, a, b, lanes, 4, 0, 65535)
    def i_vpkshus(self, d, a, b): self.pack2(d, a, b, slanes, 2, 0, 255)
    def i_vpkswss(self, d, a, b): self.pack2(d, a, b, slanes, 4, -1 << 15, (1 << 15) - 1)
    def i_vupkhsb(self, d, b): self.set_v(d, join(slanes(self.v(b), 1)[:8], 2))
    def i_vupklsb(self, d, b): self.set_v(d, join(slanes(self.v(b), 1)[8:], 2))
    def i_vupkhsh(self, d, b): self.set_v(d, join(slanes(self.v(b), 2)[:4], 4))
    def i_vupklsh(self, d, b): self.set_v(d, join(slanes(self.v(b), 2)[4:], 4))
    def mulh(self, d, a, b, get, first): self.set_v(d, join([x * y for x, y in zip(get(self.v(a), 2)[first::2], get(self.v(b), 2)[first::2])], 4))
    def i_vmulesh(self, d, a, b): self.mulh(d, a, b, slanes, 0)
    def i_vmulosh(self, d, a, b): self.mulh(d, a, b, slanes, 1)
    def i_vmulouh(self, d, a, b): self.mulh(d, a, b, lanes, 1)
    def msum(self, d, a, b, c, get):      # two products of halves and the word of the third, the sum cut to 32 bits
        x, y, z = get(self.v(a), 2), get(self.v(b), 2), lanes(self.v(c), 4); self.set_v(d, join([x[2 * i] * y[2 * i] + x[2 * i + 1] * y[2 * i + 1] + z[i] for i in range(4)], 4))
    def i_vmsumuhm(self, *a): self.msum(*a, lanes)
    def i_vmsumshm(self, *a): self.msum(*a, slanes)
    def i_vsl(self, d, a, b):      # the whole vector by 0 to 7 bits; defined only when every byte of b says the same number
        n = {x & 7 for x in self.v(b)}
        if len(n) > 1: raise Skip
        self.set_v(d, (int.from_bytes(self.v(a), 'big') << n.pop() & (1 << 128) - 1).to_bytes(16, 'big'))
    def i_vcmpbfp(self, d, a, b):      # is a within -b .. b? The first bit of a lane: not a <= b, the second: not a >= -b; a NaN sets both
        out = []
        for x, y in zip(lanes(self.v(a), 4), lanes(self.v(b), 4)):
            p, q = Fz(x), Fz(y); nan = 'n' in (p[0], q[0]); out.append((nan or less(q, p)) << 31 | (nan or less(p, neg(q))) << 30)
        self.set_v(d, join(out, 4))
        if self.rc: self.cr_bits(6, 0, 0, not any(out), 0)
    def i_vsumsws(self, d, a, b): self.set_v(d, join([0, 0, 0, clamp(sum(slanes(self.v(a), 4)) + slanes(self.v(b), 4)[3], -1 << 31, (1 << 31) - 1)], 4))
    def each_f(self, d, b, fn): self.set_v(d, join([to_f(fn(Fz(e))) for e in lanes(self.v(b), 4)], 4), True)
    def rnd(self, d, b, how):
        def one(x):
            if x[0] != 'f': return x
            n = whole(x[1], how); return ('f', Q(n)) if n else ('z', sgn(x))
        self.each_f(d, b, one)
    def i_vrfin(self, d, b): self.rnd(d, b, 'n')
    def i_vrfiz(self, d, b): self.rnd(d, b, 'z')
    def i_vrfip(self, d, b): self.rnd(d, b, 'p')
    def i_vrfim(self, d, b): self.rnd(d, b, 'm')
    def i_vcfsx(self, d, b, n): self.set_v(d, join([to_f(('f', Q(x, 1 << n)) if x else ('z', 0)) for x in slanes(self.v(b), 4)], 4))
    def i_vcfux(self, d, b, n): self.set_v(d, join([to_f(('f', Q(x, 1 << n)) if x else ('z', 0)) for x in lanes(self.v(b), 4)], 4))
    def cvt(self, d, b, n, lo, hi): self.set_v(d, join([to_int(mul(Fz(x), ('f', Q(1 << n))), 'z', lo, hi, 0) for x in lanes(self.v(b), 4)], 4))
    def i_vctsxs(self, d, b, n): self.cvt(d, b, n, -1 << 31, (1 << 31) - 1)
    def i_vctuxs(self, d, b, n): self.cvt(d, b, n, 0, M32)
    def est(self, d, b, fn, rel, absolute=False): self.near['v', d] = [fn(Fz(e)) for e in lanes(self.v(b), 4)], rel, absolute
    def i_vrefp(self, d, b): self.est(d, b, lambda x: div(('f', Q(1)), x), Q(1, 4096))
    def i_vrsqrtefp(self, d, b): self.est(d, b, lambda x: div(('f', Q(1)), sqrt(x)), Q(1, 4096))
    def i_vexptefp(self, d, b):
        def one(x):
            if x[0] == 'n': return x
            if x[0] == 'i': return ('z', 0) if x[1] else ('i', 0)
            y = 0.0 if x[0] == 'z' else float(x[1])
            return ('i', 0) if y >= 128 else ('z', 0) if y < -126 else ('f', Q(2.0 ** y))
        self.est(d, b, one, Q(1, 16))
    def i_vlogefp(self, d, b):
        def one(x):
            if x[0] == 'z': return ('i', 1)
            if x[0] == 'n' or sgn(x): return ('n',)
            if x[0] == 'i': return x
            y = math.log2(x[1].numerator) - math.log2(x[1].denominator); return ('f', Q(y)) if y else ('z', 0)
        self.est(d, b, one, Q(1, 32))

ARITH = {'add', 'sub', 'subf', 'subc', 'subfc', 'addc', 'adde', 'subfe', 'addze', 'subfze', 'addme', 'subfme', 'neg', 'mullw', 'mulld', 'mulhw', 'mulhwu', 'mulhd', 'mulhdu', 'divw', 'divwu', 'divd', 'divdu'}
LOGIC = {'and': lambda a, b: a & b, 'andc': lambda a, b: a & ~b, 'or': lambda a, b: a | b, 'orc': lambda a, b: a | ~b, 'xor': lambda a, b: a ^ b, 'nor': lambda a, b: ~(a | b), 'nand': lambda a, b: ~(a & b), 'eqv': lambda a, b: ~(a ^ b)}
FLOAT = {'f' + k + s for k in ('add', 'sub', 'mul', 'div', 'sqrt', 'madd', 'msub', 'nmadd', 'nmsub') for s in ('', 's')}
def fmax(a, b): return ('n',) if 'n' in (a[0], b[0]) else ('z', a[1] & b[1]) if a[0] == b[0] == 'z' else b if less(a, b) else a
def fmin(a, b): return ('n',) if 'n' in (a[0], b[0]) else ('z', a[1] | b[1]) if a[0] == b[0] == 'z' else a if less(a, b) else b
VEC = {
    'vaddfp': (4, 'float', add), 'vsubfp': (4, 'float', lambda a, b: add(a, neg(b))), 'vmaxfp': (4, 'float', fmax), 'vminfp': (4, 'float', fmin),
    'vmaddfp': (4, 'float', lambda a, c, b: add(mul(a, c), b)), 'vnmsubfp': (4, 'float', lambda a, c, b: neg(add(mul(a, c), neg(b))))}
for ch, size in (('b', 1), ('h', 2), ('w', 4)):
    bits = 8 * size; top = (1 << bits) - 1; lo, hi = -1 << (bits - 1), (1 << (bits - 1)) - 1
    VEC.update({
        f'vaddu{ch}m': (size, 'u', lambda a, b: a + b), f'vsubu{ch}m': (size, 'u', lambda a, b: a - b),
        f'vaddu{ch}s': (size, 'u', lambda a, b, t=top: min(a + b, t)), f'vsubu{ch}s': (size, 'u', lambda a, b: max(a - b, 0)),
        f'vadds{ch}s': (size, 's', lambda a, b, l=lo, h=hi: clamp(a + b, l, h)), f'vsubs{ch}s': (size, 's', lambda a, b, l=lo, h=hi: clamp(a - b, l, h)),
        f'vmaxu{ch}': (size, 'u', max), f'vminu{ch}': (size, 'u', min), f'vmaxs{ch}': (size, 's', max), f'vmins{ch}': (size, 's', min),
        f'vsl{ch}': (size, 'u', lambda a, b, n=bits: a << b % n), f'vsr{ch}': (size, 'u', lambda a, b, n=bits: a >> b % n), f'vsra{ch}': (size, 's', lambda a, b, n=bits: a >> b % n),
        f'vrl{ch}': (size, 'u', lambda a, b, n=bits: a << b % n | a >> (n - b % n))})
