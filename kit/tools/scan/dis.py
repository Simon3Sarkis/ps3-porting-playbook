"""Disassemble the game: python -I dis.py EBOOT.elf ADDR[:COUNT]..."""
import struct, sys
from capstone import *
d = open(sys.argv[1], "rb").read()
ph, n = struct.unpack_from(">Q", d, 32)[0], struct.unpack_from(">H", d, 56)[0]
seg = [struct.unpack_from(">IIQQQQQQ", d, ph + 56 * i) for i in range(n)]
off = lambda a: next(a - s[3] + s[2] for s in seg if s[0] == 1 and s[3] <= a < s[3] + s[5])
md = Cs(CS_ARCH_PPC, CS_MODE_64 | CS_MODE_BIG_ENDIAN); md.skipdata = True
for q in sys.argv[2:]:
    a, _, k = q.partition(":"); a = int(a, 16); o = off(a); print()
    for i in md.disasm(d[o:o + 4 * int(k or 16)], a): print(f"{i.address:X} {i.bytes.hex()} {i.mnemonic} {i.op_str}")
