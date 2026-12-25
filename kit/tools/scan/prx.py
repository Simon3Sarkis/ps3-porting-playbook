"""What is in a decrypted PRX (Sony library): segments, module information, exported and imported libraries, relocations.
   python tools/scan/prx.py exe/system/libsre.prx"""
import struct, sys, collections
from pathlib import Path
class Prx:
    def __init__(s, path):
        s.path = path; d = s.d = Path(path).read_bytes(); assert d[:4] == b'\x7fELF'
        s.type, s.machine = struct.unpack('>HH', d[16:20]); s.entry, phoff = struct.unpack('>QQ', d[24:40]); n = struct.unpack('>H', d[56:58])[0]; s.ph = []
        for i in range(n):
            t, f, off, va, pa, fs, ms, al = struct.unpack('>IIQQQQQQ', d[phoff + 56 * i:phoff + 56 * i + 56]); s.ph.append(dict(type=t, flags=f, off=off, va=va, pa=pa, fs=fs, ms=ms, align=al))
        s.load = [p for p in s.ph if p['type'] == 1]; end = max(p['va'] + p['ms'] for p in s.load); s.mem = bytearray(end)
        for p in s.load: s.mem[p['va']:p['va'] + p['fs']] = d[p['off']:p['off'] + p['fs']]
        s.info = s.load[0]['pa'] - s.load[0]['off']; m = s.mem; i = s.info      # the first segment's physical address holds the file offset of the module information
        s.attr = s.h(i); s.name = s.text(i + 4); s.toc, s.exp, s.exp_end, s.imp, s.imp_end = (s.w(i + 32 + 4 * k) for k in range(5))
        s.relocs = []
        for p in s.ph:
            if p['type'] == 0x700000A4:
                s.relocs += [struct.unpack('>QHBBIQ', d[o:o + 24]) for o in range(p['off'], p['off'] + p['fs'], 24)]   # (place, 0, segment of the value, segment of the place, kind, value)
    def w(s, a): return struct.unpack_from('>I', s.mem, a)[0]
    def h(s, a): return struct.unpack_from('>H', s.mem, a)[0]
    def text(s, a): return s.mem[a:s.mem.index(0, a)].decode('latin1')
    def libs(s, a, end, imported):
        while a < end:
            size = s.mem[a]; attr, nf, nv, nt = struct.unpack_from('>HHHH', s.mem, a + 4); name, nids, addrs = struct.unpack_from('>III', s.mem, a + 16)
            yield dict(name=s.text(name) if name else '', attr=attr, functions=[(s.w(nids + 4 * k), s.w(addrs + 4 * k), addrs + 4 * k) for k in range(nf)], variables=nv); a += size
if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'nid')); import imports; known = imports.names()
    for path in sys.argv[1:]:
        p = Prx(path); print('==', path, p.name, 'type', hex(p.type), 'toc', hex(p.toc))
        for x in p.ph: print('  segment', {k: hex(v) for k, v in x.items()})
        print('  relocations', len(p.relocs), dict(collections.Counter(r[4] for r in p.relocs)), p.relocs[:3])
        for kind, a, e in (('exports', p.exp, p.exp_end), ('imports', p.imp, p.imp_end)):
            for l in p.libs(a, e, kind == 'imports'): print('  ' + kind, l['name'] or '(module)', len(l['functions']), 'functions', l['variables'], 'variables', ' '.join(known.get(n, f'{n:08X}') for n, _, _ in l['functions'])[:1500 if kind == 'imports' else 200])
