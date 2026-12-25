"""What the translator knows about a register's value at a place in the program, and what an instruction makes of it.
A fact is (kz, ko, lane, e, z): kz, ko: bits known to be 0 and 1, the register as one 128-bit number; lane: 4, 2 or 1 when every group of so many bytes is all zeros or
all ones, else 0; e: as single precision every lane is smaller than 2^e, None: nothing known, exponent 255 possible; z: 2: no lane is -0 or denormal ("canonical"), 1: the
C++ variable is raw, the register's value is canon() of it (spu.h), then e is known, 0: nothing known. All of this must be true, not likely: shorter code is chosen by it."""
ALL = (1 << 128) - 1; NONE = (0, 0, 0, None, 0); LANES = (96, 64, 32, 0); ZERO = -126
def four(w): return (w & 0xFFFFFFFF) * 0x00000001000000010000000100000001
def eight(h): return four((h & 0xFFFF) * 0x10001)
def bytes16(b): return four((b & 255) * 0x01010101)
def lane_of(x):
    for n in (4, 2, 1):
        m = (1 << 8 * n) - 1
        if all((x >> s & m) in (0, m) for s in range(0, 128, 8 * n)): return n
    return 0
def const(x):
    e = ZERO; z = 2
    for s in LANES:
        w = x >> s & 0xFFFFFFFF; b = w >> 23 & 255
        if b == 0 and w: z = 0                      # -0 or denormal
        if e is not None and b: e = None if b == 255 else max(e, b - 126)
    return (ALL & ~x, x, lane_of(x), e, z)
def known(f): return f[0] | f[1] == ALL
def low(a, b, sub):  # the low bits of a sum or a difference (a - b) as far as both are known
    kz = ko = 0
    for s in (0, 32, 64, 96):
        k = (a[0] | a[1]) & (b[0] | b[1]); k = k >> s & 0xFFFFFFFF; n = 0
        while n < 32 and k >> n & 1: n += 1
        m = (1 << n) - 1; x = a[1] >> s & m; y = b[1] >> s & m; v = (x - y if sub else x + y) & m; ko |= v << s; kz |= (m & ~v) << s
    return kz, ko
def each(x, n, f):  # f on every element of n bits
    m = (1 << n) - 1; return sum((f(x >> s & m) & m) << s for s in range(0, 128, n))
def shift(f, n, bits, right, lane=0):
    m = (1 << bits) - 1
    if n >= bits: return const(0)
    fill = (m & ~(m >> n)) if right else (1 << n) - 1; g = (lambda x: x >> n) if right else (lambda x: x << n)
    return (each(f[0], bits, lambda x: g(x) | fill), each(f[1], bits, g), 0, None, 0)
def flip(f): return (f[1], f[0], f[2], None, 0)
def both(a, b): kz, ko = a[0] | b[0], a[1] & b[1]; return (kz, ko, min(a[2], b[2]), None, 0)
def either(a, b): return (a[0] & b[0], a[1] | b[1], min(a[2], b[2]), None, 0)
def differ(a, b): return (a[0] & b[0] | a[1] & b[1], a[0] & b[1] | a[1] & b[0], min(a[2], b[2]), None, 0)
def words(k):  # a shuffle that only moves whole words: for each of them the register (0, 1) or None for zeros. Otherwise None
    r = []
    for s in LANES:
        w = [k >> s + 8 * n & 255 for n in (3, 2, 1, 0)]
        if all(x & 0xC0 == 0x80 for x in w): r.append(None)
        elif w[0] < 32 and not w[0] & 3 and w == [w[0], w[0] + 1, w[0] + 2, w[0] + 3]: r.append(w[0] >> 4)
        else: return None
    return r
def shuffled(a, b, k):
    kz = ko = 0; src = []
    for p in range(16):
        m = k >> 8 * (15 - p) & 255; s = 8 * (15 - p)
        if m & 0xC0 == 0x80: kz |= 255 << s; src.append('0')
        elif m & 0xE0 == 0xC0: ko |= 255 << s; src.append('1')
        elif m & 0xE0 == 0xE0: kz |= 127 << s; ko |= 128 << s; src.append(None)
        else:
            f = b if m & 16 else a; q = 8 * (15 - (m & 15)); kz |= (f[0] >> q & 255) << s; ko |= (f[1] >> q & 255) << s; src.append((m >> 4 & 1, (m & 15) // f[2]) if f[2] else None)
    lane = 0
    if None not in src:
        lane = 1
        for n in (2, 4):
            if all(len(set(src[q:q + n])) == 1 for q in range(0, 16, n)): lane = n
    return kz, ko, lane
FIRST = (1 << 96) - 1
def after(op, i, a, b, k, t):
    """The fact for the result of an instruction with exact operands. i: the constant."""
    if op in ('il', 'ila'): return const(four(i))
    if op == 'ilhu': return const(four(i << 16))
    if op == 'ilh': return const(eight(i))
    if op == 'fsmbi': return const(sum(255 << 8 * n for n in range(16) if i >> n & 1))
    if op == 'iohl': return finish(either(t, const(four(i & 0xFFFF))))
    if op in ('ai', 'ori', 'orbi', 'orhi', 'shlqbyi', 'rotqbyi', 'xori', 'ahi') and not i or op == 'rotqbyi' and not i & 15: return a
    c = {'andbi': bytes16, 'orbi': bytes16, 'xorbi': bytes16, 'andhi': eight, 'orhi': eight, 'xorhi': eight}.get(op, four)(i)
    if op in ('and', 'andbi', 'andhi', 'andi') or op == 'andc' and known(b):
        y = b if op == 'and' else const(ALL & ~b[1]) if op == 'andc' else const(c); r = finish(both(a, y)); 
        if y[2] == 4 and a[3] is not None: return (*r[:3], a[3], a[4])
        if a[2] == 4 and y[3] is not None: return (*r[:3], y[3], y[4])
        for p, q in ((a, y), (y, a)):   # the exponent stays whole: a sign or low bits are cut off
            if known(q) and p[3] is not None and q[1] & four(0x7F800000) == four(0x7F800000): return (*r[:3], p[3], 2 if p[4] and not q[1] & four(0x80000000) else p[4])
        return r
    if op in ('or', 'orbi', 'orhi', 'ori'): return signed(either(a, b if op == 'or' else const(c)), a, b if op == 'or' else const(c))
    if op in ('xor', 'xorbi', 'xorhi', 'xori'): return signed(differ(a, b if op == 'xor' else const(c)), a, b if op == 'xor' else const(c))
    if op == 'andc':
        r = finish(both(a, flip(b))); return (*r[:3], a[3], a[4]) if b[2] == 4 and a[3] is not None else r
    if op == 'orc': return finish(either(a, flip(b)))
    if op == 'nand': return finish(flip(both(a, b)))
    if op == 'nor': return finish(flip(either(a, b)))
    if op == 'eqv': return finish(flip(differ(a, b)))
    if op == 'selb':
        r = finish((k[1] & b[0] | k[0] & a[0] | a[0] & b[0], k[1] & b[1] | k[0] & a[1] | a[1] & b[1], min(a[2], b[2], k[2]), None, 0))
        return (*r[:3], max(a[3], b[3]) if a[3] is not None and b[3] is not None else None, min(a[4], b[4])) if k[2] == 4 and not known(r) else r
    if op in ('ai', 'a'): return finish((*low(a, b if op == 'a' else const(c), False), 0, None, 0))
    if op == 'sf': return finish((*low(b, a, True), 0, None, 0))
    if op == 'sfi': return finish((*low(const(c), a, True), 0, None, 0))
    if op == 'shli': return finish(shift(a, i & 63, 32, False))
    if op == 'rotmi': return finish(shift(a, -i & 63, 32, True))
    if op == 'rotmai':
        n = -i & 63
        if n >= 31: return finish((0, 0, 4, None, 0))
        m = (1 << 32 - n) - 1; return finish((each(a[0], 32, lambda x: x >> n & m), each(a[1], 32, lambda x: x >> n & m), 4 if a[2] == 4 else 0, None, 0))
    if op == 'roti': n = i & 31; g = lambda x: x << n | x >> 32 - n; return finish((each(a[0], 32, g), each(a[1], 32, g), 4 if a[2] == 4 else 0, None, 0))
    if op == 'shlhi': return finish(shift(a, i & 31, 16, False))
    if op == 'rothmi': return finish(shift(a, -i & 31, 16, True))
    if op == 'rotmahi': return (0, 0, 2 if -i & 31 >= 15 else 0, None, 0)
    if op in ('shlqbyi', 'rotqbyi', 'rotqmbyi'):
        n = 8 * (i & 31 if op == 'shlqbyi' else i & 15 if op == 'rotqbyi' else -i & 31); whole = not n & 31; f = (a[3], a[4]) if whole and a[3] is not None else (None, 0)
        if n >= 128: return const(0)
        if op == 'shlqbyi': r = (a[0] << n & ALL | (1 << n) - 1, a[1] << n & ALL)
        elif op == 'rotqbyi': r = (a[0] << n & ALL | a[0] >> 128 - n, a[1] << n & ALL | a[1] >> 128 - n)
        else: r = (a[0] >> n | ALL & ~(ALL >> n), a[1] >> n)
        return finish((*r, a[2] if a[2] and not n % (8 * a[2]) else min(a[2], 1), *f))
    if op == 'shlqbii': n = i & 7; return finish((a[0] << n & ALL | (1 << n) - 1, a[1] << n & ALL, 0, None, 0))
    if op == 'rotqmbii': n = -i & 7; return finish((a[0] >> n | ALL & ~(ALL >> n), a[1] >> n, 0, None, 0))
    if op == 'shufb':
        if known(k):
            r = finish((*shuffled(a, b, k[1]), None, 0)); w = words(k[1])
            if w and not known(r):
                f = [(a, b)[x] for x in set(w) if x is not None]
                if all(x[3] is not None for x in f): return (*r[:3], max([x[3] for x in f], default=ZERO), min([x[4] for x in f], default=2))
            return r
        return (0, 0, 1 if a[2] and b[2] and k[0] & bytes16(128) == bytes16(128) else 0, None, 0)
    if op in ('cbd', 'chd', 'cwd', 'cdd', 'cbx', 'chx', 'cwx', 'cdx'): return (bytes16(0xE0), 0, 0, None, 0)
    if op == 'cuflt' and a[0] & four(0x80000000) == four(0x80000000): return (four(0x80000000), 0, 0, 32 - (155 - i & 127), 2)
    if op in ('fsm', 'ceq', 'ceqi', 'cgt', 'cgti', 'clgt', 'clgti', 'fceq', 'fcmeq', 'fcgt', 'fcmgt'): return (0, 0, 4, None, 0)
    if op in ('fsmh', 'ceqh', 'ceqhi', 'cgth', 'cgthi', 'clgth', 'clgthi'): return (0, 0, 2, None, 0)
    if op in ('fsmb', 'ceqb', 'ceqbi', 'cgtb', 'cgtbi', 'clgtb', 'clgtbi'): return (0, 0, 1, None, 0)
    if op in ('rdch', 'rchcnt', 'fscrrd', 'orx'): return (FIRST, 0, 0, None, 0)
    if op in ('gb', 'gbh', 'gbb'): return (ALL & ~({'gb': 15, 'gbh': 255, 'gbb': 65535}[op] << 96), 0, 0, None, 0)
    if op == 'clz': return (four(~63), 0, 0, None, 0)
    if op in ('cg', 'cgx', 'bg', 'bgx'): return (four(~1), 0, 0, None, 0)
    if op == 'csflt': return (0, 0, 0, 32 - (155 - i & 127), 2)
    if op == 'cuflt': return (0, 0, 0, 32 - (155 - i & 127), 2)          # rounded towards zero, so never 2^32
    if op in ('fa', 'fs', 'fm', 'fma', 'fms', 'fnms', 'frest', 'frsqest', 'fi'): return (0, 0, 0, None, 2)
    return NONE
def picks(k):  # the masks for pshufb that a constant shuffle is made of, by host byte, and the bytes that are 255 or 128 whatever the operands
    m = n = c = 0
    for p in range(16):
        x = k >> 8 * (15 - p) & 255; s = 8 * (15 - p); y = 15 - (x & 15)
        if x & 0x80: m |= 128 << s; n |= 128 << s; c |= (0 if x & 0xC0 == 0x80 else 255 if x & 0xE0 == 0xC0 else 128) << s
        elif x & 16: m |= 128 << s; n |= y << s
        else: m |= y << s; n |= 128 << s
    return m, n, c
def finish(f): return const(f[1]) if known(f) else f
def signed(r, a, b):  # `or` and `xor` with nothing but signs keep the size
    r = finish(r)
    for p, q in ((a, b), (b, a)):
        if known(q) and not q[1] & four(0x7FFFFFFF) and p[3] is not None and not known(r): return (*r[:3], p[3], 0)
    return r
def meet(a, b):
    """What holds when either of two may have been the way here. A raw value and one of which nothing is known do not go together: the way in from the raw one must call canon.
    Nor do a raw one and one of any size: canon calculates, and changes some of the bits of a lane with exponent 255 (a NaN for the host)."""
    e = None if a[3] is None or b[3] is None else max(a[3], b[3]); z = min(a[4], b[4])
    return (a[0] & b[0], a[1] & b[1], min(a[2], b[2]), e, 0 if z == 1 and e is None else z)
def implies(x, y): return not (y[0] & ~x[0] or y[1] & ~x[1] or y[2] > x[2] or y[3] is not None and (x[3] is None or x[3] > y[3]) or (y[4] == 2 and x[4] != 2) or (y[4] == 1 and not x[4]) or (y[4] == 0 and x[4] == 1))
