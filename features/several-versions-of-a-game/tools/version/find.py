"""What the runtime and patches.txt use of update 1.06, and where that is in 1.00, how sure, why."""
import bisect, collections, re
import numpy as np
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def around(m, a, n=8):                                                # how many of the n instructions before and after lie beside the same word, at the same distance
    k = (a - m.A.text) // 4; t = m.to[max(0, k - n):k + n + 1]; c = m.close[max(0, k - n):k + n + 1]; i = m.A.func(a); lo = (m.A.starts[i] - m.A.text) // 4; hi = (m.A.ends[i] - m.A.text) // 4
    x = np.arange(max(0, k - n), k + n + 1)[:len(t)]; ins = (x >= lo) & (x < hi) & (x != k); good = ins & (c == 3) & (t - m.to[k] == 4 * (x - k)); return int(good.sum()), int(ins.sum())
def judge(m, a):
    """-> place in B (0: none), sure 'A' the same code, 'B' the place is certain but something around it changed, 'C' look at it, '-' none; why"""
    A, B = m.A, m.B; i = A.func(a); b, c = m.place(a)
    if m.f[i] < 0: return 0, '-', 'the function %X is not there' % A.starts[i]
    fb = B.starts[m.f[i]]; w = m.why[i]
    v = m.votes.get(i, {}); mine = v.get(m.f[i], 0) if v else 0; other = sum(v.values()) - mine if v else 0
    if not b: return 0, '-', 'function %X is %X, but this instruction has no partner (function %.0f %% the same)' % (A.starts[i], fb, 100 * m.good[i])
    g, n = around(m, a)
    if w == 'exact' or (m.la[i] == m.lb[m.f[i]] and (m.close[(A.starts[i] - A.text) // 4:(A.ends[i] - A.text) // 4] == 3).all()): return b, 'A' if m.la[i] >= 8 or mine > other else 'B', 'whole function the same'
    if c == 3 and g >= 0.75 * n and g >= min(6, n): return b, 'B', 'same word, %d of %d around it too' % (g, n)
    if c == 3 and g >= 0.4 * n: return b, 'B' if m.good[i] > 0.8 else 'C', 'same word, %d of %d around it' % (g, n)
    return b, 'C', ['', 'another number in it', 'other registers', 'same word'][c] + ', %d of %d around it' % (g, n)
def patches(p=ROOT / 'tools/ppu/patches.txt'):
    for l in open(p, encoding='utf8'):
        x = re.match(r'([0-9A-Fa-f]{4,8})\s+([0-9A-Fa-f]{8})\s+(\S+)\s+(\S+)\s*(;.*)?', l)
        if x: yield int(x[1], 16), int(x[2], 16), x[3], x[4], (x[5] or '').strip()
NOT = {0x1010101,0x10000, 0x20000, 0x40000, 0x100000, 0x80000, 0x78000, 0x7FFFF, 0x3FFFF, 0xFFFFF, 0xFFFFFF, 0x16181C, 0xF2F2F0, 0xA8ABB0, 0xC8281C, 0x33373E, 0x50608, 0x1000000, 0x1000001, 0xF0000, 0x491000, 0x1000500, 0x400000, 0x200020, 0x8000FF, 0xFF0000, 0xFF4000, 0xFFC000, 0x7FFFFF, 0xE0A020, 0xFF00FF, 0x10600, 0x1FFFF, 0x3FFFC, 0xFFFFC, 0x5400C, 0x5C00C, 0xB8D8F0, 0xC07840, 0xC0C0C8, 0xF0C040, 0x40A00, 0x408C0, 0x40A20, 0x40A30, 0x339999, 0xD68BD8, 0x6666CC, 0xC9587A, 0x222222, 0xCBC7C4, 0x6DBB4C, 0xD2483F, 0xE3B53C, 0x4C93DB, 0xC9BDA5, 0x272727, 0xA1007, 0x401008, 0x666666, 0x767472, 0x50505, 0x6E000}      # numbers in the source that look like addresses: colours, sizes
def comment(l): i = l.find('//'); return l if i < 0 else l[:i]
def used():
    r = collections.OrderedDict()
    for p in sorted((ROOT / 'runtime/src').iterdir()):
        f = p.name
        if p.suffix not in ('.cpp', '.h') or f.endswith('_shaders.h') or f in ('places.h', 'effects_sound.cpp'): continue      # effects_sound: addresses in an SPU's own memory
        for n, l in enumerate(p.read_text('utf8').splitlines(), 1):
            for part, note in ((comment(l), False), (l[len(comment(l)):], True)):
                for x in re.finditer(r'\b0x([0-9A-Fa-f]{5,8})[uUlL]{0,3}\b|(?:HOOK|FLAT|LEVEL|ORIGINAL)\((00[0-9A-F]{6})\b|\bb_(00[0-9A-F]{6})\b', part):
                    v = int(x[1] or x[2] or x[3], 16)
                    if 0x10200 <= v < 0x1AF1E30 and v not in NOT: r.setdefault(v, []).append((f, n, note))
    return r
def data_votes(m):                                                    # address of data in A -> votes for addresses in B, from instructions that lie beside each other
    A, B = m.A, m.B; k = np.nonzero((m.to > 0) & (A.kind >= 2) & (A.kind <= 3))[0]; b = (m.to[k] - B.text) // 4; ok = B.kind[b] == A.kind[k]; V = collections.defaultdict(collections.Counter)
    for x, y, c in zip(A.ref[k[ok]].tolist(), B.ref[b[ok]].tolist(), m.close[k[ok]].tolist()): V[x][y] += c
    return V, int((~ok).sum()), len(k)
def reached(im):                                                      # instruction -> address it uses, from the registers whose value is known: lis or the table of addresses, then addi, addic, ori or a load or store with an offset. Straight through each function; whatever writes a register otherwise, or may, makes it unknown
    out = {}; w = im.w.tolist()
    for i in range(len(im.starts)):
        k = {}
        for x in range((int(im.starts[i]) - im.text) // 4, (int(im.ends[i]) - im.text) // 4):
            y = w[x]; op = y >> 26; d = y >> 21 & 31; r = y >> 16 & 31; n = y & 0xFFFF; s = (n ^ 0x8000) - 0x8000; p = new = None
            if op == 15: new = n << 16 if not r else (n << 16) + k[r] if r in k else None; t = d
            elif op in (12, 13, 14): new = p = k[r] + s if r and r in k else None; t = d
            elif op == 24: new = p = k[d] | n if d in k else None; t = r
            elif 32 <= op <= 55:
                p = k[r] + s if r and r in k else None; t = d
                if op == 32 and r == 2: v = im.word(im.toc + s); new = v if v and 0x10000 < v < 0x2000000 else None      # the game's table of addresses
            elif op in (58, 62): p = k[r] + (s & ~3) if r and r in k else None; t = d
            else: t = None
            if p is not None and p > 0x10000: out[im.text + 4 * x] = p & 0xFFFFFFFF
            if op in (16, 18, 19) and y & 1: [k.pop(q, None) for q in (0, *range(3, 13))]; continue
            if t is None:                                             # which register does anything else write? In doubt both
                xo = y >> 1 & 1023
                if op in (4, 10, 11, 16, 17, 18, 19, 59, 63) or op == 31 and xo in (0, 32, 150, 151, 214, 215, 407, 149, 662, 663, 727, 918, 983, 231, 487, 199, 535, 599, 103, 359, 6, 38, 7, 39, 71): pass
                elif 20 <= op <= 30 or op == 31 and xo in (24, 26, 27, 28, 58, 60, 124, 284, 316, 412, 444, 476, 536, 539, 792, 794, 824, 826, 827, 922, 954, 986): k.pop(r, None)
                elif op in (7, 8): k.pop(d, None)
                else: k.pop(d, None); k.pop(r, None)
            elif not (op in (36, 38, 44, 62) or 48 <= op <= 55): k.pop(t, None)
            if op in (33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55): k.pop(r, None)
            if new is not None: k[t] = new & 0xFFFFFFFF
    return out
class Data:
    def __init__(s, m):
        s.m = m; V, _, _ = data_votes(m); A, B = m.A, m.B
        ra, rb = reached(A), reached(B); s.R = collections.defaultdict(collections.Counter)      # address in A -> what the partners of its users reach in B
        for i, a in ra.items():
            j = int(m.to[(i - A.text) // 4])
            if j in rb: s.R[a][rb[j]] += 1
        s.V = {a: c for a, c in V.items()}; s.sure = sorted((a, c.most_common(1)[0][0], c.most_common(1)[0][1], sum(c.values())) for a, c in s.V.items() if a >= A.text_end); s.keys = [x[0] for x in s.sure]
    def look(s, a):
        b, r, w = s.guess(a); c = s.R.get(a)
        if c:                                                         # the instructions that use this very address decide
            (top, n), t = c.most_common(1)[0], sum(c.values()); say = '%d of %d instructions that use it reach %X' % (n, t, top)
            if top == b: return b, 'A' if r == 'A' or n == t and n > 1 else 'B', w + '; ' + say
            if n >= .8 * t: return top, 'B', say + ' (by its neighbours it would be %X)' % b
            return b, 'C', w + '; but ' + say
        return b, r, w
    def guess(s, a):
        k = bisect.bisect_left(s.keys, a)
        if k < len(s.keys) and s.keys[k] == a: _, b, n, t = s.sure[k]; r = 'pointed at by %d places%s' % (n // 3 or 1, '' if n == t else ', %d say another' % ((t - n) // 3 or 1)); direct = b
        else: direct = None
        lo = s.sure[max(0, k - 4):k]; hi = s.sure[k + (direct is not None):k + 4 + (direct is not None)]; d = [x[0] - x[1] for x in lo + hi]; near = collections.Counter(d).most_common(1)[0]
        if direct is not None: return direct, 'A' if n >= .8 * t and near[0] == a - direct else 'B', r + '; %d of %d neighbours lie the same way' % (sum(x == a - direct for x in d), len(d))
        l = lo[-1][0] - lo[-1][1] if lo else None; h = hi[0][0] - hi[0][1] if hi else None
        if l == h: return a - l, 'B', 'between %X and %X, both moved by %X, %d of %d neighbours' % (lo[-1][0], hi[0][0], l, near[1], len(d))
        return (a - l if l is not None else 0), 'C', 'between %X (moved by %X) and %X (moved by %X)' % (lo[-1][0], l, hi[0][0], h)
def target(w):                                                         # the register that an instruction sets or stores
    op=w>>26
    if op in(48,49,50,51,59,63,14,15,32,33,34,35,40,41,42,43,58): return w>>21&31
    if op in(52,53,54,55,36,37,38,39,44,45): return w>>21&31
    if op in(20,21,23,24,25,26,27,28,29): return w>>16&31
    if op==31: return w>>21&31
    return None
