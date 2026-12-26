"""Where a program reaches the registers of raw SPUs: python ../kit/tools/scan/raw_spu.py PROGRAM.elf [GROUP]
Raw SPU n lies at E0000000 + n * 100000, its registers from +40000 on. The program puts E0xx into the upper half of a register (addis) and adds the number and the rest. From every such instruction on, the values are followed through
the code: sums, copies, masks; a call forgets the registers that it may change; where two ways meet, only what both agree on stays. Every load and store with such an address is printed as a line for patches.txt (rule `device`).
What is no plain lwz or stw stands under OTHER: the translator refuses it, so it needs somebody to look. ESCAPES are such addresses that go into memory or into a call: from there on nobody follows them.
An address that comes out of memory whole is not found. A program that uses one stops when it gets there: the registers have no memory."""
import struct, sys
from collections import namedtuple
from pathlib import Path
NAMES = {0x43004: 'copy: local address', 0x43008: 'copy: main address, high half', 0x4300C: 'copy: main address', 0x43010: 'copy: size and tag', 0x43014: 'copy: command, and whether it was taken', 0x43204: 'kind of question about tags', 0x4321C: 'tags asked for', 0x4322C: 'tags that are done', 0x44004: 'mailbox to the PPU',
         0x4400C: 'mailbox to the SPU', 0x44014: 'state of the mailboxes', 0x4401C: 'run control', 0x44024: 'status', 0x44034: 'address of the next instruction', 0x5400C: 'signal 1', 0x5C00C: 'signal 2'}
Found = namedtuple('Found', 'at word offset plain store')
LOADS = {32, 33, 34, 35, 40, 41, 42, 43, 46, 48, 49, 50, 51, 58}; STORES = {36, 37, 38, 39, 44, 45, 47, 52, 53, 54, 55, 62}
X_LOADS = {23, 21, 87, 279, 343, 341, 55, 53, 119, 311, 20, 84, 534, 790, 535, 599, 7, 39, 71, 103, 359}; X_STORES = {151, 149, 215, 407, 183, 181, 247, 439, 150, 214, 662, 918, 663, 727, 983, 135, 167, 199, 231, 487, 1014}
class Elf:
    def __init__(s, path):
        d = s.d = Path(path).read_bytes()
        if d[:4] != b'\x7fELF' or d[4] != 2: sys.exit(f'{path} is no 64-bit ELF file (still encrypted?)')
        ph, sh = struct.unpack_from('>QQ', d, 32); pn, sn = struct.unpack_from('>HxxH', d, 56); s.segs = [q for q in (struct.unpack_from('>IIQQQQ', d, ph + 56 * i) for i in range(pn)) if q[0] == 1]
        t = [struct.unpack_from('>IIQQQQ', d, sh + 64 * i) for i in range(sn)]; t = [(x[3], x[3] + x[5]) for x in t if x[1] == 1 and x[2] & 4 and x[5]]; s.lo = min(a for a, _ in t); s.hi = max(b for _, b in t) & ~3
        s.words = {}
        for _, _, off, va, _, size in s.segs:
            a, b = max(va, s.lo), min(va + size, s.hi)
            if a < b: s.words.update(zip(range(a, b, 4), struct.unpack_from(f'>{(b - a) // 4}I', d, off + a - va)))
def find(elf):
    """Each beginning is followed for itself: one inside a loop knows less than what comes into the loop from in front of it, and would take that away where the two meet"""
    W = elf.words; first = {a for a, w in W.items() if w >> 26 == 15 and (w & 0xFFFF) >> 8 == 0xE0}; found = {}; gone = {}
    for a in sorted(first):
        f, g = follow(elf, first, a); gone.update(g)
        for x in f:
            y = found.get(x.at)
            if y and y.offset != x.offset and min(x.offset, y.offset) < 0x40000: x = max(x, y, key=lambda z: z.offset)      # one way says a register, the other one the beginning of the local store: the register is written down, and the runtime stops loudly if the address is none
            found[x.at] = x
    return sorted(found.values()), sorted(gone.items())
def follow(elf, first, begin):
    """-> [Found], [(address, word) where such an address goes into memory or a call]"""
    W = elf.words; found = {}; gone = {}; signed = lambda x: x - 0x10000 if x & 0x8000 else x; MASK = 0xFFFFFFFF; known = lambda v: v >> 24 == 0xE0
    state = {}; todo = [begin]
    def meet(at, r):
        if at not in W: return
        if at not in state: state[at] = dict(r); todo.append(at); return
        both = {k: v for k, v in state[at].items() if r.get(k) == v}
        if both != state[at]: state[at] = both; todo.append(at)
    while todo:
        at = todo.pop(); r = dict(state.get(at, {})); w = W[at]; o = w >> 26; d, a, b, x, i = w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 1 & 1023, signed(w & 0xFFFF); v = r.get(a) if a else None
        def touch(ea, store, plain): found[at] = Found(at, w, ea & 0xFFFFF, plain, store)
        if o == 18 or o == 16:
            to = (((w & 0x3FFFFFC) ^ 0x2000000) - 0x2000000 if o == 18 else signed(w & 0xFFFC)) + (0 if w & 2 else at)
            if w & 1:
                if any(3 <= k <= 10 for k in r): gone[at] = w
                r = {k: v for k, v in r.items() if k >= 14}
            else: meet(to & MASK, r)
            if o == 18 and not w & 1: continue
        elif o == 19 and x in (16, 528):
            if w & 1:
                if any(3 <= k <= 10 for k in r): gone[at] = w
                r = {k: v for k, v in r.items() if k >= 14}
            elif d & 20 == 20: continue
        elif o == 15 and at in first and not (a and a in r): r[d] = (i << 16) & MASK                       # E0xx0000, and what is added is the number of the SPU
        elif o in (14, 15): r.pop(d, None) if v is None else r.__setitem__(d, v + (i << 16 if o == 15 else i) & MASK)
        elif o in LOADS or o in STORES:
            e = i & ~3 if o in (58, 62) else i
            if v is not None and known(v + e & MASK): touch(v + e & MASK, o in STORES, o in (32, 36))
            elif o in (36, 62) and d in r: gone[at] = w
            if o in LOADS and o < 47 or o == 58: [r.pop(k, None) for k in (range(d, 32) if o == 46 else [d])]
            if o in (33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55) or (o in (58, 62) and w & 3 == 1): r.pop(a, None)
        elif o == 31 and (x in X_LOADS or x in X_STORES):
            y = r.get(b); z = v if v is not None else y
            if z is not None and known(z): touch(z, x in X_STORES, False)
            elif x in (151, 149) and d in r: gone[at] = w
            if x in X_LOADS: r.pop(d, None)
        elif o == 31 and x == 266: y = r.get(b); r.pop(d, None) if (v is None) == (y is None) else r.__setitem__(d, v if y is None else y)              # the number of the SPU, times 100000, is added here too
        elif o == 31 and x == 444: y = r.get(d); r.pop(a, None) if y is None or d != b else r.__setitem__(a, y)                                       # a copy
        elif o == 24: y = r.get(d); r.pop(a, None) if y is None else r.__setitem__(a, y | w & 0xFFFF)
        elif o == 30 and w >> 2 & 7 == 0 and not (b | w & 2) and (w >> 6 & 31 | w & 32) == 32: y = r.get(d); r.pop(a, None) if y is None else r.__setitem__(a, y)      # clrldi a, d, 32
        elif o in (20, 21, 23, 25, 26, 27, 28, 29, 30): r.pop(a, None)
        elif o == 31: r.pop(a, None); r.pop(d, None)                   # one of them is written
        elif o in (7, 8, 12, 13): r.pop(d, None)
        meet(at + 4, r) if r else None
    return sorted(found.values()), sorted(gone.items())
def lines(found, group='ALWAYS'): return [f'{f.at:X} {f.word:08X} device {group} ; {"store to" if f.store else "load from"} {f.offset:X}, {NAMES.get(f.offset, "a register without a name here")}' for f in found if f.plain and f.offset >= 0x40000]
if __name__ == '__main__':
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    found, gone = find(Elf(sys.argv[1])); print('\n'.join(lines(found, *sys.argv[2:])))
    for f in found:
        if f.offset < 0x40000: print(f'; {f.at:X} {f.word:08X}: local store at {f.offset:X}, that is memory')
        elif not f.plain: print(f'; OTHER {f.at:X} {f.word:08X}: register {f.offset:X}, {NAMES.get(f.offset, "without a name here")}')
    for at, w in gone: print(f'; ESCAPES at {at:X} {w:08X}')
