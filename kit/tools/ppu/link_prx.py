"""Puts a decrypted PRX (Sony library) at a fixed address and writes it as an executable that tools/ppu translates and the runtime loads.
   python tools/ppu/link_prx.py IN.prx BASE(hex) OUT.elf      also writes OUT.exports: library, number of the function, descriptor"""
import struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scan')); from prx import Prx
p = Prx(sys.argv[1]); base = int(sys.argv[2], 16); out = Path(sys.argv[3]); m = p.mem; seg = [s['va'] + base for s in p.load]; text_end = p.info & ~3
def put(a, f, x): struct.pack_into(f, m, a, x)
for at, _, sv, sa, kind, add in p.relocs:                              # the place lies in segment `sa`, the value in segment `sv`
    a = p.load[sa]['va'] + at; v = (seg[sv] + add) & 0xFFFFFFFF
    if kind == 1: put(a, '>I', v)
    elif kind == 4: put(a, '>H', v & 0xFFFF)
    elif kind == 5: put(a, '>H', v >> 16)
    elif kind == 6: put(a, '>H', (v + 0x8000 >> 16) & 0xFFFF)
    else: sys.exit(f'relocation kind {kind} at {a:X} is not known')
lines = []; first = 0
i = p.info; toc, ex, ex_end, im, im_end = (p.w(i + 32 + 4 * k) - base for k in range(5)); toc += base; p2 = p
def lib_text(a): return p.text(a - base)
a = ex
while a < ex_end:
    size = m[a]; nf, = struct.unpack_from('>H', m, a + 6); name, nids, addrs = struct.unpack_from('>III', m, a + 16)
    for k in range(nf):
        d = p.w(addrs - base + 4 * k); lines.append(f'{lib_text(name) if name else "module"} {p.w(nids - base + 4 * k):08X} {d:X}'); first = first or d
        if p.w(d - base + 4) != toc: sys.exit('an exported function has another table of contents')
    a += size
n = len(p.load); size = sum(s['fs'] for s in p.load); hdr = 0x1000; ph = b''; body = b''; off = hdr
for s in p.load:
    ph += struct.pack('>IIQQQQQQ', 1, s['flags'] & 7, off, s['va'] + base, s['va'] + base, s['fs'], s['ms'], 16); body += bytes(m[s['va']:s['va'] + s['fs']]); off += s['fs']
param = struct.pack('>8I', 32, 0, 0, 0, 0, 0, im + base, im_end + base)   # only the range of the imports is used
ph += struct.pack('>IIQQQQQQ', 0x60000002, 4, off, 0, 0, 32, 32, 8); body += param; off += 32
sh = struct.pack('>IIQQQQIIQQ', 0, 1, 6, base, hdr, text_end, 0, 0, 16, 0); eh = b'\x7fELF\x02\x02\x01\x66' + bytes(8) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, first, 64, off, 0, 64, 56, n + 1, 64, 1, 0)
out.write_bytes((eh + ph).ljust(hdr, b'\0') + body + sh); out.with_suffix('.exports').write_text('\n'.join(lines) + '\n', newline='\n')
print(f'{p.name}: {base:X} to {base + max(s["va"] + s["ms"] for s in p.load):X}, code to {base + text_end:X}, {len(p.relocs)} places relocated, {len(lines)} exports')
