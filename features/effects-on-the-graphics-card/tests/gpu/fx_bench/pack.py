"""python pack.py OUT.fx A.stages [B.stages]   only what fx_bench needs of a recorded picture: the four inputs and the numbers"""
import struct, sys
E = {}
for f in sys.argv[2:]:
    d = open(f, 'rb').read(); n = struct.unpack_from('<I', d, 4)[0]; o = 8
    for _ in range(n):
        name, w, h, z, b = struct.unpack_from('<24s4I', d, o); o += 40; E[name.rstrip(b'\0').decode()] = (w, h, z, d[o:o + b]); o += b
print(sorted((k, v[0], v[1], v[2], len(v[3])) for k, v in E.items()))
keep = {k: v for k, v in E.items() if k in ('14 colour', '14 sun', '14 depth', '14 smoke', 'lens strength', '00 before', '00 after') or (len(k) == 8 and not v[0])}
with open(sys.argv[1], 'wb') as f:
    f.write(struct.pack('<4sI', b'TMXS', len(keep)))
    for n, (w, h, z, d) in keep.items(): f.write(struct.pack('<24s4I', n.encode(), w, h, z, len(d)) + d)
