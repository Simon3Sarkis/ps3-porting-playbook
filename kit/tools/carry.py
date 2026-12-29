"""python carry.py OURS.elf THEIRS.elf PLACES.txt [OUT.txt]
Carries places of one build of a game over to another build, by comparing the instructions. PLACES: lines "code HEX name" or "data HEX name". Reads both programs, changes nothing; what it writes are addresses and how sure they are, no code.
code: a window of instructions round the place is looked for (runs of four as seeds), then laid beside it with gaps allowed. data: every instruction that reaches the address is carried over like code, and what its twin reaches is a vote."""
import sys, struct, bisect, collections
import numpy as np
class Elf:
    def __init__(s, path):
        d = s.d = open(path, 'rb').read(); n = struct.unpack_from('>H', d, 0x38)[0]; ph = struct.unpack_from('>Q', d, 0x20)[0]; s.seg = []
        for i in range(n):
            t, f, o, v, p, fs, ms, al = struct.unpack_from('>IIQQQQQQ', d, ph + i * 56)
            if t == 1: s.seg.append((v, o, fs, ms, f))
        v, o, fs, ms, f = next(x for x in s.seg if x[4] & 1 and x[2]); s.va = v; s.W = np.frombuffer(d, '>u4', fs // 4, o).astype(np.uint32); s.end = v + fs
        entry = struct.unpack_from('>Q', d, 0x18)[0]; s.toc = s.word(entry + 4)
        # descriptors: (start of a function, its r2)
        s.funcs = {}; tocs = collections.Counter()
        for v, o, fs, ms, f in s.seg:
            w = np.frombuffer(d, '>u4', fs // 4, o).astype(np.int64); a, b = w[:-1], w[1:]; hit = np.nonzero((a >= s.va) & (a < s.end) & (a % 4 == 0) & (abs(b - s.toc) < 0x100000) & (b % 4 == 0))[0]
            for i in hit: tocs[int(b[i])] += 1; s.funcs[int(a[i])] = int(b[i])
        good = {t for t, k in tocs.items() if k >= 50} | {s.toc}; s.funcs = {a: t for a, t in s.funcs.items() if t in good}; s.starts = sorted(s.funcs); s.tocs = {t: tocs[t] for t in good}
        s.L = loose(s.W)
    def word(s, a):
        for v, o, fs, ms, f in s.seg:
            if v <= a and a + 4 <= v + fs: return struct.unpack_from('>I', s.d, o + a - v)[0]
        return None
    def toc_at(s, a): i = bisect.bisect_right(s.starts, a) - 1; return s.funcs[s.starts[i]] if i >= 0 else s.toc
def loose(W):
    o = W >> 26; N = W.copy(); m = o == 18; N[m] &= 0xFC000003; m = o == 16; N[m] &= 0xFFFF0003; m = ((o >= 32) & (o <= 58) | (o == 62) | (o == 14) | (o == 15)); N[m] &= 0xFFFF0000; return N
SEED = 4
class Carry:
    def __init__(s, A, B):
        s.A, s.B = A, B; s.known = {}; s.many = {}; s.settled = {}
        def grams(L):
            h = np.zeros(len(L) - SEED + 1, np.uint64)
            for k in range(SEED): h = h * np.uint64(0x9E3779B97F4A7C15) + L[k:len(L) - SEED + 1 + k].astype(np.uint64)
            return h
        with np.errstate(over='ignore'): s.ga = grams(A.L); gb = grams(B.L)
        s.order = np.argsort(gb, kind='stable'); s.gb = gb[s.order]
    def code(s, at, back=60, ahead=60):
        """-> (place, share of the window that is the same, share of the next best)"""
        if at in s.known: return s.known[at]
        A, B = s.A, s.B; i = (at - A.va) // 4; lo, hi = max(0, i - back), min(len(s.ga), i + ahead); votes = collections.Counter()
        for k in range(lo, hi):
            x = np.searchsorted(s.gb, s.ga[k], 'left'); y = np.searchsorted(s.gb, s.ga[k], 'right')
            if y - x > 300: continue
            for p in s.order[x:y]: votes[(int(p) - (k - i)) >> 4] += 1 / (1 + (y - x) / 8)
        best = []; seen = set()
        for b, _ in votes.most_common(8):
            r = s.lay(i, lo, hi, (b << 4) + 8)
            if r and r[0] not in seen: seen.add(r[0]); best.append(r)
        for n, (p, q) in enumerate(best):
            if B.L[p] != A.L[i]:
                c = max(((sum(A.L[i + k] == B.L[p + d + k] for k in range(-6, 7) if 0 <= i + k < len(A.L) and 0 <= p + d + k < len(B.L)), -abs(d), p + d) for d in range(-12, 13) if 0 <= p + d < len(B.L) and B.L[p + d] == A.L[i]), default=None)
                if c and c[0] >= 5: best[n] = (c[2], q)
        best.sort(key=lambda r: -r[1]); r = (None, 0, 0) if not best else (B.va + 4 * best[0][0], best[0][1], best[1][1] if len(best) > 1 else 0); s.known[at] = r; s.many[at] = [(B.va + 4 * p, q) for p, q in best]; return r
    def lay(s, i, lo, hi, c, wide=40):
        """both windows beside each other, gaps allowed: the place that i falls on, and how much is the same"""
        a = s.A.L[lo:hi]; first = max(0, c - (i - lo) - wide); b = s.B.L[first:c + (hi - i) + wide]; n, m = len(a), len(b)
        if m < 8: return None
        S = np.zeros((n + 1, m + 1), np.int32); eq = a[:, None] == b[None, :]; ramp = np.arange(m + 1)      # local ends in b are free; a gap costs 1, the same gives 3, another -2
        for x in range(1, n + 1):
            d = S[x - 1, :-1] + np.where(eq[x - 1], 3, -2); u = S[x - 1] - 1; row = u.copy(); row[1:] = np.maximum(row[1:], d); S[x] = np.maximum.accumulate(row + ramp) - ramp
        y = int(np.argmax(S[n])); x = n; same = 0; place = None
        while x > 0 and y > 0:
            if S[x, y] == S[x - 1, y - 1] + (3 if eq[x - 1, y - 1] else -2):
                if x - 1 == i - lo: place = first + y - 1
                same += bool(eq[x - 1, y - 1]); x -= 1; y -= 1
            elif S[x, y] == S[x - 1, y] - 1: x -= 1
            else: y -= 1
        return None if place is None else (place, same / n)
    def data(s, D, deep=False):
        """every instruction that reaches this address is carried over; what its twin reaches is a vote"""
        if not hasattr(s, 'reach'):
            s.ra, s.rb = reached(s.A), reached(s.B); s.reach = collections.defaultdict(list)
            for i, v in s.ra.items(): s.reach[v].append(i)
        votes = collections.Counter(); P = s.reach.get(D, []); P = P[::max(1, len(P) // 40)]
        for i in P:
            to, q, q2 = s.place(s.A.va + 4 * i)
            if to is None or q < .5: continue
            j = (to - s.B.va) // 4; v = s.rb.get(j)
            if v is not None and s.B.W[j] >> 26 == s.A.W[i] >> 26: votes[v] += q if q >= q2 + .04 else q / 4
        t = votes.most_common(2)
        if t or deep: return (t[0][0], t[0][1], t[1][1] if len(t) > 1 else 0, len(P)) if t else (None, 0, 0, len(P))
        if not hasattr(s, 'ends'): s.ends = sorted(s.reach)
        k = bisect.bisect_left(s.ends, D); side = []
        for step in (-1, 1):      # nothing names it: it lies between two that moved by the same distance
            x = k - 1 if step < 0 else k; found = None
            for _ in range(12):
                if not 0 <= x < len(s.ends) or abs(s.ends[x] - D) > 0x8000: break
                r = s.data(s.ends[x], True)
                if r[0] and r[1] >= 1.5 and r[1] >= 3 * r[2]: found = r[0] - s.ends[x]; break
                x += step
            side.append(found)
        return (D + side[0], 1.5, 0, 0) if side[0] is not None and side[0] == side[1] else (None, 0, 0, 0)
    def place(s, at):
        """like code(), but when several places look the same the functions round it decide: they lie in the same order in both programs"""
        r = s.code(at)
        if r[0] is None or len(s.many[at]) < 2 or r[1] >= r[2] + .1: return r
        if at in s.settled: return s.settled[at]
        k = bisect.bisect_right(s.A.starts, at) - 1; near = []
        for d in range(1, 40):
            for x in (k - d, k + d):
                if 0 <= x < len(s.A.starts) and len(near) < 9:
                    a = s.A.starts[x]; t = s.code(a, 4, 100)
                    if t[0] and t[1] >= .8 and t[1] >= t[2] + .15: near.append(t[0] - a)
        if len(near) >= 5:
            m = sorted(near)[len(near) // 2]; c = sorted((abs(p - at - m), -q, p) for p, q in s.many[at] if q >= r[1] - .12)
            if len(c) == 1 or c[0][0] * 3 + 64 < c[1][0]: r = (c[0][2], -c[0][1], max(0, -c[0][1] - .3)) if c[0][0] < 0x4000 else r
        s.settled[at] = r; return r
def reached(E):
    """instruction -> the address it reaches or makes, where that can be told by reading straight on: lis and addi/ori, the table (r2), and offsets from those"""
    W = E.W.tolist(); R = {}; lo, hi = next((v, v + fs) for v, o, fs, ms, f in E.seg if v <= E.toc < v + max(fs, ms) + 0x8000 and fs); starts = {(a - E.va) // 4 for a in E.starts}; reg = [None] * 32; toc = E.toc
    for i, w in enumerate(W):
        if i in starts: reg = [None] * 32; toc = E.funcs[E.va + 4 * i]
        o = w >> 26; t = w >> 21 & 31; a = w >> 16 & 31; d = (w & 0xFFFF ^ 0x8000) - 0x8000
        if o == 15: reg[t] = (d << 16) & 0xFFFFFFFF if a == 0 else None if reg[a] is None else (reg[a] + (d << 16)) & 0xFFFFFFFF
        elif o == 14:
            v = None if a in (0, 1) else (toc + d) & 0xFFFFFFFF if a == 2 else None if reg[a] is None else (reg[a] + d) & 0xFFFFFFFF; reg[t] = v
            if v is not None and v >= 0x10000: R[i] = v
        elif o == 24:
            v = None if reg[t] is None else reg[t] | w & 0xFFFF; reg[a] = v
            if v is not None and v >= 0x10000 and w & 0xFFFF: R[i] = v
        elif 32 <= o <= 55 or o in (58, 62):
            if o in (58, 62): d &= ~3
            base = toc if a == 2 else None if a in (0, 1) else reg[a]; load = o in (32, 33, 34, 35, 40, 41, 42, 43, 58)
            if base is not None: R[i] = (base + d) & 0xFFFFFFFF
            v = E.word(R[i]) if load and o == 32 and base is not None and lo <= R[i] < hi else None      # the tables of addresses: the one of r2, and the smaller one of each source file that it leads to
            if load: reg[t] = v
            if o in (33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55): reg[a] = None
            if v is not None and v >= 0x10000: R[i] = v
        elif o == 31:
            x = w >> 1 & 1023
            if x == 444: reg[a] = reg[t] if t == w >> 11 & 31 else None
            elif x in (0, 32, 4, 151, 183, 215, 407, 149, 181, 150, 214, 662, 918, 663, 727, 983, 598, 854, 1014, 246, 278, 467, 144): pass
            else: reg[t] = None; reg[a] = None if x in (28, 60, 124, 284, 316, 412, 476, 24, 536, 792, 824, 26, 922, 954, 986, 27, 539, 794, 58, 413, 826, 827) else reg[a]
        elif o in (20, 21, 23, 25, 26, 27, 28, 29, 30): reg[a] = None
        elif o in (7, 8, 12, 13): reg[t] = None
        elif o == 18 and w & 1 or o == 19 and w & 1: reg[3:13] = [None] * 10; reg[0] = None
    return R
def run(A, B, places):
    c = Carry(A, B); out = []
    for kind, at, name in places:
        if kind == 'code':
            to, q, q2 = c.place(at); same = to and A.L[(at - A.va) // 4] == B.L[(to - B.va) // 4]; out.append([kind, at, to, 'sure' if same and q >= .7 and q >= q2 + .1 else 'look', f'{q:.2f} {q2:.2f}', name])
        else:
            to, q, q2, n = c.data(at); out.append([kind, at, to, 'sure' if to and q >= 1.5 and q >= 3 * q2 else 'look', f'{q:.1f} {q2:.1f} of {n}', name])
    twice = collections.Counter((r[0], r[2]) for r in out if r[2])
    for r in out:
        if r[2] and twice[r[0], r[2]] > 1: r[3] = 'look'; r[5] += ' (another place comes to the same one)'
    return out
if __name__ == '__main__':
    A, B = Elf(sys.argv[1]), Elf(sys.argv[2]); print('tables', {hex(k): v for k, v in A.tocs.items()}, {hex(k): v for k, v in B.tocs.items()}, file=sys.stderr); P = []
    for l in open(sys.argv[3], encoding='utf8'):
        t = l.split(None, 2)
        if len(t) >= 2 and t[0] in ('code', 'data'): P.append((t[0], int(t[1], 16), t[2].strip() if len(t) > 2 else ''))
    out = open(sys.argv[4], 'w', encoding='utf8') if len(sys.argv) > 4 else sys.stdout
    for k, a, to, how, q, n in run(A, B, P): print(k, f'{a:X}', f'{to:X}' if to else '-', how, q, '|', n, file=out)
