"""One version of the game's program as the matcher sees it: words, functions, and what every instruction points at.
Nothing here knows strings or tables of functions: with those the result can be judged."""
import re, struct, sys
import numpy as np
from pathlib import Path
LOGIC = {28, 60, 476, 124, 444, 412, 284, 316, 24, 27, 536, 539, 792, 794, 824, 826, 827, 26, 58, 922, 954, 986}          # op 31: the result goes to rA
NONE = {0, 32, 4, 68, 150, 214, 149, 151, 181, 183, 215, 247, 407, 439, 663, 695, 727, 759, 983, 231, 487, 135, 167, 199, 535, 567, 599, 631, 103, 359, 6, 38, 7, 39, 71, 86, 54, 246, 278, 1014, 982, 598, 854, 467, 144, 519, 551, 775, 807, 647, 679, 903, 935, 342, 374, 822, 662, 918, 790 - 1000}
class Image:
    def __init__(s, elf, starts):
        s.b = b = Path(elf).read_bytes() if not isinstance(elf, bytes) else elf; ph, sh = struct.unpack('>QQ', b[32:48]); pn, = struct.unpack('>H', b[56:58]); sn, = struct.unpack('>H', b[60:62]); s.segs = []; s.text = 0xFFFFFFFF; s.text_end = 0
        for i in range(pn):
            t, fl, off, va, pa, fs, ms, al = struct.unpack('>IIQQQQQQ', b[ph + i * 56:ph + i * 56 + 56])
            if t == 1 and ms: s.segs.append((va, off, fs, ms))
        for i in range(sn):
            nm, t, fl, ad, off, sz = struct.unpack('>IIQQQQ', b[sh + i * 64:sh + i * 64 + 40])
            if t == 1 and fl & 4 and sz: s.text = min(s.text, ad); s.text_end = max(s.text_end, ad + sz)
        s.text_end &= ~3; va, off, fs, ms = s.segs[0]; s.w = np.frombuffer(b, '>u4', (s.text_end - s.text) // 4, off + s.text - va).astype(np.uint32)
        s.end = max(va + ms for va, _, _, ms in s.segs); s.entry = struct.unpack('>Q', b[24:32])[0]; s.toc = s.word(s.entry + 4)
        s.starts = np.array(sorted(x for x in starts if s.text <= x < s.text_end), np.int64); s.ends = np.append(s.starts[1:], s.text_end); s.read()
    def off(s, a):
        for va, off, fs, ms in s.segs:
            if va <= a < va + fs: return a - va + off
        return -1
    def word(s, a): o = s.off(a); return struct.unpack('>I', s.b[o:o + 4])[0] if o >= 0 and o + 4 <= len(s.b) else None
    def at(s, a): return int(s.w[(a - s.text) // 4])
    def func(s, a): return int(np.searchsorted(s.starts, a, 'right')) - 1
    def read(s):
        """ref: the address an instruction points at (data or code), 0 none. kind: 1 a call or jump, 2 the TOC slot itself, 3 an address made or used. tok: the word without everything the linker may change."""
        w = s.w.tolist(); n = len(w); s.ref = np.zeros(n, np.int64); s.kind = np.zeros(n, np.int8); tok = s.w.copy(); T = s.text; E = s.text_end; hi = s.end; toc = s.toc; ref = s.ref; kind = s.kind; cache = {}
        lo = T; starts = set(((s.starts - T) // 4).tolist()); k = {}
        for i in range(n):
            if i in starts: k = {}
            x = w[i]; op = x >> 26
            if op == 18:
                d = x & 0x03FFFFFC; d -= (d & 0x2000000) << 1; ref[i] = T + 4 * i + d; kind[i] = 1; tok[i] = x & 0xFC000003
                if x & 1:
                    for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12): k.pop(r, 0)
                continue
            if op == 16: d = x & 0xFFFC; d -= (d & 0x8000) << 1; ref[i] = T + 4 * i + d; kind[i] = 1; tok[i] = x & 0xFFFF0003; continue
            if op == 19:
                if x & 1:
                    for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12): k.pop(r, 0)
                continue
            rd = x >> 21 & 31; ra = x >> 16 & 31
            if op == 14 or op == 15 or 32 <= op <= 55 or op == 58 or op == 62:
                im = x & 0xFFFF; im -= (im & 0x8000) << 1
                if op >= 58: im &= ~3
                if op == 15:
                    base = 0 if ra == 0 else k.get(ra); v = None if base is None else (base + (im << 16)) & 0xFFFFFFFF
                    if v is not None and lo <= v + 0x8000 and v < hi + 0x10000 and v >= 0x20000: k[rd] = v; tok[i] = x & 0xFFFF0000; kind[i] = 4
                    else: k.pop(rd, 0)
                    continue
                if ra == 2: base = toc
                elif ra == 0 and op == 14: k.pop(rd, 0); continue
                else: base = k.get(ra)
                a = None if base is None else (base + im) & 0xFFFFFFFF
                if a is not None and lo <= a < hi: ref[i] = a; kind[i] = 2 if ra == 2 else 3; tok[i] = x & 0xFFFF0000 | (x & 3 if op >= 58 else 0)
                else: a = None
                if op == 14:
                    if a is not None: k[rd] = a
                    else: k.pop(rd, 0)
                elif op in (32, 33, 34, 35, 40, 41, 42, 43, 46, 58):
                    if op & 1 and op != 58 and op < 46: k.pop(ra, 0)
                    v = None
                    if ra == 2 and op == 32 and a is not None:
                        v = cache.get(a, -1)
                        if v == -1: v = cache[a] = s.word(a)
                    if v is not None and lo <= v < hi: k[rd] = v
                    else: k.pop(rd, 0)
                elif op in (37, 39, 45, 49, 51, 53, 55): k.pop(ra, 0)
                elif op == 62 and x & 1: k.pop(ra, 0)
                continue
            if op in (20, 21, 23, 24, 25, 26, 27, 28, 29, 30): k.pop(ra, 0); continue
            if op == 31:
                xo = x >> 1 & 1023
                if xo == 444 and rd == x >> 11 & 31:
                    if rd in k: k[ra] = k[rd]
                    else: k.pop(ra, 0)
                elif xo in LOGIC or xo & 0x3FE == 826: k.pop(ra, 0)
                elif xo not in NONE: k.pop(rd, 0)
            elif op in (7, 8, 12, 13): k.pop(rd, 0)
        s.tok = tok
def starts_of(gen): return [int(x, 16) for x in re.findall(r'^\{0x([0-9A-F]+), f_', Path(gen, 'ppu_table.cpp').read_text(), re.M)]
