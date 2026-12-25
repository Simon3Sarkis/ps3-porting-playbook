"""Finds for every instruction of program A (1.06) its place in program B (1.00). Used: the code without addresses, the order of the functions, and at the end what calls lead to.
NOT used, so that the result can be judged with it: strings, constants, tables of functions. Judged on 23 December 2026: see README.txt."""
import bisect, collections, ctypes, hashlib, sys
import numpy as np
from pathlib import Path
from image import Image
D = None; U = ctypes.POINTER(ctypes.c_uint32); I = ctypes.POINTER(ctypes.c_int)
def library(p): global D; D = ctypes.CDLL(str(p))                       # align.cpp, compiled by make.py
def lay(a, b):
    out = np.full(len(a), -1, np.int32); a = np.ascontiguousarray(a); b = np.ascontiguousarray(b)
    s = D.align(a.ctypes.data_as(U), len(a), b.ctypes.data_as(U), len(b), out.ctypes.data_as(I)); return s, out
def lis(p):
    tail = []; idx = []; prev = [0] * len(p)
    for k, (_, j) in enumerate(p):
        q = bisect.bisect_left(tail, j)
        if q == len(tail): tail.append(j); idx.append(k)
        else: tail[q] = j; idx[q] = k
        prev[k] = idx[q - 1] if q else -1
    r = []; k = idx[-1] if idx else -1
    while k >= 0: r.append(p[k]); k = prev[k]
    return r[::-1]
class Match:
    def __init__(s, A, B, calls=lambda x: True, say=print, ordered=True):
        s.A, s.B = A, B; s.la = (A.ends - A.starts) // 4; s.lb = (B.ends - B.starts) // 4; n, m = len(s.la), len(s.lb); s.f = np.full(n, -1); s.why = [''] * n; s.good = np.zeros(n); s.back = np.full(m, -1); s.say = say
        s.ha = s.hashes(A); s.hb = s.hashes(B); s.ga = s.grams(A); s.gb = s.grams(B)
        if ordered: s.anchors(0, n, 0, m, 0); say('by order: %d of %d functions' % ((s.f >= 0).sum(), n))
        s.moved(); say('with moved ones: %d' % (s.f >= 0).sum()); s.lay_all()
        for _ in range(4):
            n = s.by_calls(calls); say('put right by the calls: %d' % n); s.lay_all()
            if not n: break
        for _ in range(2): s.meaning(calls); s.lay_all()
    def tok(s, im, i): return im.tok[(im.starts[i] - im.text) // 4:(im.ends[i] - im.text) // 4]
    def hashes(s, im): return [hashlib.md5(s.tok(im, i).tobytes()).digest() for i in range(len(im.starts))]
    def grams(s, im):                                                 # three operations with their numbers in a row, without registers; as numbers of 64 bit
        w = np.ascontiguousarray(im.tok); k = np.zeros(len(w), np.uint32); r = np.zeros(len(w), np.uint32); D.shapes(w.ctypes.data_as(U), len(w), k.ctypes.data_as(U), r.ctypes.data_as(U)); im.kinds = k; im.shape = r
        k = r.astype(np.uint64); g = (k * np.uint64(0x9E3779B97F4A7C15)); g[:-1] ^= k[1:] * np.uint64(0xC2B2AE3D27D4EB4F); g[:-2] ^= k[2:] * np.uint64(0x165667B19E3779F9); im.gram = g; out = []
        for a, b in zip((im.starts - im.text) // 4, (im.ends - im.text) // 4): out.append(collections.Counter(g[a:max(a + 1, b - 2)].tolist()))
        return out
    def like(s, i, j):                                                # 0 to 1: how many groups of three both have
        x, y = s.ga[i], s.gb[j]; p, q = sum(x.values()), sum(y.values())
        if min(p, q) * 2.0 / (p + q) < 0.3: return 0.0
        if len(x) > len(y): x, y = y, x
        return 2.0 * sum(min(v, y[k]) for k, v in x.items() if k in y) / (p + q)
    def set(s, i, j, why, good): s.f[i] = j; s.back[j] = i; s.why[i] = why; s.good[i] = good
    def anchors(s, a0, a1, b0, b1, deep):
        while a0 < a1 and b0 < b1 and s.ha[a0] == s.hb[b0]: s.set(a0, b0, 'exact', 1); a0 += 1; b0 += 1
        while a0 < a1 and b0 < b1 and s.ha[a1 - 1] == s.hb[b1 - 1]: a1 -= 1; b1 -= 1; s.set(a1, b1, 'exact', 1)
        if a0 == a1 or b0 == b1: return
        ca = collections.Counter(s.ha[a0:a1]); cb = collections.Counter(s.hb[b0:b1]); pb = {h: j for j, h in enumerate(s.hb[b0:b1], b0)}
        u = [(i, pb[h]) for i, h in enumerate(s.ha[a0:a1], a0) if ca[h] == 1 and cb.get(h) == 1 and (s.la[i] >= 4 or a1 - a0 < 200)]; u = lis(u)
        if u:
            x, y = a0, b0
            for i, j in u + [(a1, b1)]:
                s.anchors(x, i, y, j, deep + 1)
                if i < a1: s.set(i, j, 'exact', 1)
                x, y = i + 1, j + 1
            return
        s.fill(a0, a1, b0, b1)
    def fill(s, a0, a1, b0, b1):                                      # a gap without any function of the same code: the best row of pairs in the same order
        n, m = a1 - a0, b1 - b0
        if n * m > 400000: s.say('large gap', n, m); 
        v = np.zeros((n + 1, m + 1)); w = np.zeros((n, m))
        for i in range(n):
            for j in range(m):
                if s.ha[a0 + i] == s.hb[b0 + j]: q = 1.0
                else: q = s.like(a0 + i, b0 + j)
                small = min(s.la[a0 + i], s.lb[b0 + j]); w[i, j] = q * min(1, small / 6) if q >= (0.35 if small > 12 else 0.5) else -1
                v[i + 1, j + 1] = max(v[i, j + 1], v[i + 1, j], v[i, j] + w[i, j] if w[i, j] > 0 else 0)
        i, j = n, m
        while i and j:
            if w[i - 1, j - 1] > 0 and v[i, j] == v[i - 1, j - 1] + w[i - 1, j - 1]:
                q = 1.0 if s.ha[a0 + i - 1] == s.hb[b0 + j - 1] else s.like(a0 + i - 1, b0 + j - 1); s.set(a0 + i - 1, b0 + j - 1, 'exact' if q == 1.0 and s.ha[a0 + i - 1] == s.hb[b0 + j - 1] else 'order', q); i -= 1; j -= 1
            elif v[i, j] == v[i - 1, j]: i -= 1
            else: j -= 1
    def moved(s):                                                     # what is left: the same or nearly the same code anywhere else
        fb = [j for j in range(len(s.lb)) if s.back[j] < 0]; hb = collections.defaultdict(list); inv = collections.defaultdict(list); s.maybe = {}
        for j in fb: hb[s.hb[j]].append(j); [inv[g].append(j) for g in s.gb[j]]
        fa = [i for i in range(len(s.la)) if s.f[i] < 0]; ca = collections.Counter(s.ha[i] for i in fa)
        for i in fa:
            c = [j for j in hb.get(s.ha[i], ()) if s.back[j] < 0]
            if len(c) == 1 and ca[s.ha[i]] == 1 and s.la[i] >= 6: s.set(i, c[0], 'moved', 1)
        todo = []
        for i in fa:
            if s.f[i] >= 0 or s.la[i] < 8: continue
            votes = collections.Counter()
            for g, k in s.ga[i].items():
                l = inv.get(g, ())
                if len(l) <= 60:
                    for j in l: votes[j] += min(k, s.gb[j][g]) / len(l)
            best = sorted(((s.like(i, j), j) for j, _ in votes.most_common(12) if s.back[j] < 0), reverse=True)
            if best and best[0][0] > 0.5: todo.append((best[0][0] - (best[1][0] if len(best) > 1 else 0), best[0][0], i, best[0][1]))
        for d, q, i, j in sorted(todo, reverse=True):
            if s.back[j] < 0 and d > 0.05: s.set(i, j, 'moved', q)
    def lay_all(s):                                                   # instruction by instruction
        A, B = s.A, s.B; s.to = np.zeros(len(A.w), np.int64); s.close = np.zeros(len(A.w), np.int8)       # to: address in B, 0 none; close: 3 same word, 2 same but registers, 1 same operation, another number
        for i in np.nonzero(s.f >= 0)[0]:
            j = s.f[i]; a = (A.starts[i] - A.text) // 4; n = s.la[i]
            if s.ha[i] == s.hb[j]: s.to[a:a + n] = B.starts[j] + 4 * np.arange(n); s.close[a:a + n] = 3; continue
            q = getattr(s, 'ma', None); ta, tb = (s.tok(A, i), s.tok(B, j)) if q is None else (s.ma[a:a + n], s.mb[(B.starts[j] - B.text) // 4:(B.ends[j] - B.text) // 4]); _, m = lay(ta, tb); k = np.nonzero(m >= 0)[0]; s.to[a + k] = B.starts[j] + 4 * m[k].astype(np.int64); b0 = (B.starts[j] - B.text) // 4; same = ta[k] == tb[m[k]]; shape = A.shape[a + k] == B.shape[b0 + m[k]]
            s.close[a + k] = np.where(same, 3, np.where(shape, 2, 1))
    def meaning(s, use):                                              # with what is known now the words of both programs get comparable: what a call leads to, which data, which place in a structure (they grew or shrank between the versions)
        A, B = s.A, s.B; ta, tb = A.tok.copy(), B.tok.copy(); ok = s.to > 0; ia = {int(a): i for i, a in enumerate(A.starts)}; ib = {int(b): j for j, b in enumerate(B.starts)}
        for im, t, first in ((A, ta, True), (B, tb, False)):
            for x in np.nonzero((im.kind == 1) & ((im.w >> 26) == 18))[0].tolist():
                i = (ia if first else ib).get(int(im.ref[x])); 
                if i is None or first and s.f[i] < 0 or (first and not use(x)): continue
                t[x] = t[x] & 0xFC000003 | (int(s.f[i]) if first else i) + 1 << 2
        # calls that are kept back must look the same on both sides: B's are only given a name if the partner in A may be asked
        k = np.nonzero(ok & (A.kind == 1) & ((A.w >> 26) == 18))[0]
        for x in k.tolist():
            if not use(x): tb[(int(s.to[x]) - B.text) // 4] = B.tok[(int(s.to[x]) - B.text) // 4]
        k = np.nonzero(ok & (A.kind >= 2) & (A.kind <= 3) & (s.close >= 2))[0]; y = (s.to[k] - B.text) // 4; V = collections.defaultdict(collections.Counter)
        for a, b, q in zip(A.ref[k].tolist(), B.ref[y].tolist(), (B.kind[y] == A.kind[k]).tolist()):
            if q: V[a][b] += 1
        s.data = {a: c.most_common(1)[0][0] for a, c in V.items()}
        for im, t, first in ((A, ta, True), (B, tb, False)):
            for x in np.nonzero((im.kind >= 2) & (im.kind <= 3))[0].tolist():
                r = int(im.ref[x]); r = s.data.get(r) if first else r
                if r is not None: t[x] = t[x] & 0xFFFF0003 | (r * 40503 >> 3 & 0x3FFF) << 2
        op = A.w >> 26; dform = ((op >= 32) & (op <= 55) | (op == 14) | (op == 58) | (op == 62)) & (A.kind == 0) & ((A.w >> 16 & 31) != 1) & ((A.w >> 16 & 31) != 0); k = np.nonzero(ok & dform)[0]; y = (s.to[k] - B.text) // 4; F = collections.defaultdict(collections.Counter)
        g = B.kind[y] == 0; good = np.ones(len(k), bool)
        for q in (-3, -2, -1, 1, 2, 3): z = np.clip(k + q, 0, len(s.to) - 1); good &= (s.to[z] - s.to[k] == 4 * q)
        mask = np.where(op[k] >= 58, 0xFFFC, 0xFFFF)
        for a, b, c in zip((A.w[k] & mask).tolist(), (B.w[y] & mask).tolist(), (g & good).tolist()):
            if c: F[a][b] += 1
        s.field = {}
        for a, c in F.items():
            (b, n), *_ = c.most_common(1)
            if n >= 3 and n >= 0.7 * sum(c.values()): s.field[a] = b
        s.fields = {a: dict(c) for a, c in F.items()}; k = np.nonzero(dform)[0]
        for x in k.tolist():
            m = 0xFFFC if op[x] >= 58 else 0xFFFF; v = int(A.w[x]) & m; b = s.field.get(v)
            if b is not None and b != v: ta[x] = int(ta[x]) & ~m & 0xFFFFFFFF | b & m
        s.ma, s.mb = ta, tb; D.shapes(ta.ctypes.data_as(U), len(ta), A.kinds.ctypes.data_as(U), A.shape.ctypes.data_as(U)); D.shapes(tb.ctypes.data_as(U), len(tb), B.kinds.ctypes.data_as(U), B.shape.ctypes.data_as(U))
    def by_calls(s, use):                                             # what the calls (and jumps into other functions) say, where they contradict the order. use(x): may instruction x be asked? (the test keeps some back)
        A, B = s.A, s.B; k = np.nonzero((s.to > 0) & (A.kind == 1) & ((A.w >> 26) == 18))[0]; votes = collections.defaultdict(collections.Counter); n = 0; ia = {int(a): i for i, a in enumerate(A.starts)}; ib = {int(b): j for j, b in enumerate(B.starts)}; s.votes = votes
        for x in k.tolist():
            i, j = ia.get(int(A.ref[x])), ib.get(int(B.ref[(int(s.to[x]) - B.text) // 4]))
            if i is not None and j is not None and use(x): votes[i][j] += int(s.close[x] == 3) + 1
        for i, c in votes.items():
            (j, v), *_ = c.most_common(1); now = s.f[i]
            if j == now or v < 2 * c.get(now, 0) + 2 or v < 0.6 * sum(c.values()): continue
            small = max(s.la[i], s.lb[j]) <= 12; q = 1.0 if s.ha[i] == s.hb[j] else s.like(i, j)
            if q < (0.3 if v >= 6 else 0.5) and not (small and v >= 8): continue
            other = s.back[j]
            if other >= 0 and votes.get(other, {}).get(j, 0) >= v / 2: continue        # the same code kept once or twice by the linker: both are called
            if other >= 0: s.f[other] = -1; s.why[other] = ''
            if now >= 0: s.back[now] = -1
            s.set(i, j, 'calls', q); n += 1
        for i in np.nonzero(s.f < 0)[0]:                              # left over by an exchange
            if 0 < i < len(s.f) - 1 and s.f[i - 1] >= 0 and s.f[i + 1] == s.f[i - 1] + 2 and s.back[s.f[i - 1] + 1] < 0 and s.like(i, s.f[i - 1] + 1) > 0.5: s.set(i, s.f[i - 1] + 1, 'order', s.like(i, s.f[i - 1] + 1)); n += 1
        return n
    def place(s, a):
        k = (a - s.A.text) // 4; return int(s.to[k]), int(s.close[k])
