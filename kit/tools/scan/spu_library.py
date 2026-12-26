"""The SPU programs inside Sony's SPURS libraries: python tools/scan/spu_library.py exe/system/spu LIBRARY=PLACE ...    (from exe/system/LIBRARY.elf, written by tools/ppu/link_prx.py; PLACE: where it was put, hexadecimal)
Two ELFs (the SPURS kernels) and raw modules. A raw module starts with four `ila $2` instructions, its signature, on a 128-byte boundary."""
import json, struct, sys
from pathlib import Path
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True); R = out.resolve().parent; progs = []
# what is known of the libraries of system software 4.92: offset of each program and what it does. Of another library, or of one that looks different, the programs are named by their offset
NAMES = {'libsre': {0x20380: 'kernel1', 0x20C00: 'kernel2', 0x21480: 'service', 0x23680: 'tasks', 0x25500: 'tasks2_a', 0x25B80: 'tasks2_b', 0x26300: 'jobchain_a', 0x2A180: 'jobchain_b'}, 'libspurs_jq': {0x7200: 'jobqueue'}}
for lib, base in ((x.split('=')[0], int(x.split('=')[1], 16)) for x in sys.argv[2:]):
    d = (R / f'{lib}.elf').read_bytes(); fs, = struct.unpack_from('>Q', d, 64 + 32); m = d[0x1000:0x1000 + fs]; W = lambda o: struct.unpack_from('>I', m, o)[0]; found = []; inside = 0
    for o in range(0, len(m) - 16, 128):
        if o < inside: continue
        if m[o:o + 7] == b'\x7fELF\1\2\1' and m[o + 19] == 23: found.append((o, 'elf')); h = o + W(o + 28); inside = max(o + W(h + 32 * i + 4) + W(h + 32 * i + 16) for i in range(m[o + 45]))
        elif all(W(o + 4 * k) & 0xFE00007F == 0x42000002 for k in range(4)): found.append((o, 'policy'))
    known = NAMES.get(lib, {}); names = known if known.keys() == {o for o, _ in found} else {o: f'{lib}_{o:X}' for o, _ in found}
    if names is not known and found: print(f'{lib}: {len(found)} programs, not those of system software 4.92: named by their offset')
    for k, (o, kind) in enumerate(found):
        end = found[k + 1][0] if k + 1 < len(found) else len(m)
        while end > o and W(end - 4) == 0: end -= 4
        b = m[o:end]; p = dict(kind=kind, name=names[o], va=base + o, size=len(b), image=f'fw_{names[o]}.{"elf" if kind == "elf" else "bin"}'); (out / p['image']).write_bytes(b)
        if kind == 'elf':
            h = struct.unpack_from('>HHIIIIIHHHHHH', b, 16); ph = [struct.unpack_from('>8I', b, h[4] + 32 * i) for i in range(h[9])]
            p.update(entry=h[3], loads=[dict(at=x[2], file=x[1], bytes=x[4], memory=x[5], code=bool(x[6] & 1)) for x in ph if x[0] == 1])
        progs.append(p); print(p['image'], hex(p['va']), hex(p['size']))
if not {'elf', 'policy'} <= {p['kind'] for p in progs}: sys.exit('no SPU programs were found in the libraries of this PS3 system software. Install the newest version in RPCS3 and set the game up again')
json.dump(dict(programs=progs), open(out / 'index.json', 'w'), indent=1)
