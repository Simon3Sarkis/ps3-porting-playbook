"""Another version of a library of the PS3 system software, made out of the player's own decrypted one, for the tests of "any system software": python launcher/tests/made_library.py IN.prx OUT.prx [--number 0x495000] [--move]
--number: only the number of the version is another one, as between 4.92 and 4.93. --move: 128 bytes of code more in the middle, everything behind them lies elsewhere, and the SPU programs 256 bytes further still; branches, relocations and the header are put right. It must do the same as before, but nothing lies where it did."""
import struct, sys
from pathlib import Path
a = sys.argv[1:]; number = int(a[a.index('--number') + 1], 16) if '--number' in a else 0x495000; d = bytearray(Path(a[0]).read_bytes()); W = lambda o: struct.unpack_from('>I', d, o)[0]; P = lambda o, v: struct.pack_into('>I', d, o, v & 0xFFFFFFFF); Q = lambda o: struct.unpack_from('>Q', d, o)[0]
ph = Q(32); n = struct.unpack_from('>H', d, 56)[0]; seg = [struct.unpack_from('>IIQQQQQQ', d, ph + 56 * i) for i in range(n)]; text, data = [s for s in seg if s[0] == 1]; rel = [s for s in seg if s[0] == 0x700000A4]; base = text[2]; size = text[5]; code_end = text[4] - base & ~3
high = {}; count = 0                                                  # the number: lis R, 0x49 ... ori R, R, 0x2000
for o in range(base, base + code_end, 4):
    w = W(o)
    if w >> 26 == 15 and not w >> 16 & 31: high[w >> 21 & 31] = o
    elif w >> 26 == 24 and w >> 21 & 31 == w >> 16 & 31 and (h := high.get(w >> 16 & 31)) and o - h < 256 and W(h) & 0xFFFF == 0x49 and w & 0xFFFF in (0x2000, 0x3000): P(o, w & 0xFFFF0000 | number & 0xFFFF); count += 1; d[h + 2:h + 4] = struct.pack('>H', number >> 16)
assert count, 'no version number was found'
def insert(at, more, fill):                                            # `more` bytes at `at` of the first segment, which grows by them
    global d, seg, rel, size, code_end
    new = lambda x: x + more if x >= at else x
    if at < code_end:                                                  # branches over the place
        for o in range(0, code_end, 4):
            w = W(base + o); op = w >> 26
            if op == 18 and not w & 2: x = w & 0x3FFFFFC; x -= (x & 0x2000000) << 1; P(base + o, w & ~0x3FFFFFC | (new(o + x) - new(o)) & 0x3FFFFFC)
            elif op == 16 and not w & 2: x = w & 0xFFFC; x -= (x & 0x8000) << 1; P(base + o, w & ~0xFFFC | (new(o + x) - new(o)) & 0xFFFC)
    d[base + at:base + at] = fill
    for i in range(n):
        t, f, off, va, pa, fs, ms, al = seg[i]; mine = off == base and t == 1; struct.pack_into('>IIQQQQQQ', d, ph + 56 * i, t, f, off + (more if off > base else 0), va + (more if t == 1 and not mine else 0), base + new(pa - base) if mine else pa, fs + (more if mine else 0), ms + (more if mine else 0), al)
    if Q(40) > base: struct.pack_into('>Q', d, 40, Q(40) + more)
    seg = [struct.unpack_from('>IIQQQQQQ', d, ph + 56 * i) for i in range(n)]; rel = [s for s in seg if s[0] == 0x700000A4]; size += more; code_end += more if at < code_end else 0
    for s in rel:
        for o in range(s[2], s[2] + s[5], 24):
            place, z, of, to, kind, value = struct.unpack_from('>QHBBIQ', d, o); struct.pack_into('>QHBBIQ', d, o, new(place) if to == 0 else place, z, of, to, kind, new(value) if of == 0 else value)
if '--move' in a:
    first = next(o for o in range(code_end + 127 & ~127, size, 128) if d[base + o:base + o + 7] == b'\x7fELF\1\2\1' or all(W(base + o + 4 * k) & 0xFE00007F == 0x42000002 for k in range(4)))
    insert(first, 256, bytes(256)); mid = next(o for o in range(code_end // 2 & ~15, code_end, 16) if W(base + o - 4) == 0x4E800020 and W(base + o) >> 16 in (0xF821, 0x7C08))      # behind a blr, before a function
    insert(mid, 128, struct.pack('>I', 0x60000000) * 32); print(f'{count} times the number {number:X}, code moved from {mid:X}, SPU programs from {first:X}')
else: print(f'{count} times the number {number:X}')
Path(a[1]).write_bytes(d)
