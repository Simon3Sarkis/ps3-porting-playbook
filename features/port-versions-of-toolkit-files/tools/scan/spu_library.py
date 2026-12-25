"""The SPU programs inside Sony's SPURS libraries: python tools/scan/spu_library.py OUTDIR    (from exe/fw492/*.elf, written by tools/ppu/link_prx.py)
Two ELFs (the SPURS kernels) and raw modules. A raw module starts with four `ila $2` instructions, its signature, on a 128-byte boundary."""
import json, struct, sys
from pathlib import Path
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True); R = Path(__file__).resolve().parents[2] / 'exe/fw492'; progs = []
# Functions of the two libraries that the game (1.06 or 1.00) and the libraries themselves call, by their numbers. Without one of them the game stops when it calls it
NEEDED = '011EE38B 07529113 1051D134 16394A4E 1656D49F 1686957E 182D9890 1B6EEA7E 1D2BCA4B 1EBCF459 1F402F8F 22AAB31D 26FA81B4 373523D4 3D1294FC 43DDAB4F 4A5EAB63 4A6465E3 4AC7BAE4 4E153E3E 4E1A17A6 4E66D483 57E4DEC3 5EF96465 5FB9B05D 5FD43FE4 634B1502 652B70E2 73E06F91 7E4EA023 7FDF4FEF 80A0264C 80A29E27 838FA4F0 87630976 8A85674D 8ADADF65 8C97A96C 8CE4CFFA 9034E538 90E392CF 91F2B7B0 9396BE1D 95180230 98D5B343 9DCBCB5D 9F72ADD3 9FCB567B A789E631 A7A94892 A9072DEE AA6269A8 B9BC6207 BD1C5D6B BEB600AC C0158D8B C10931CB C2ACDF43 C343EE10 CA4C4600 D06918C4 D2E23FA9 E0A6DBE4 E14CA62D EFEB2679 F244E799 F843818D'.split()
have = {l.split()[1] for lib in ('libsre', 'libspurs_jq') for l in (R / f'{lib}.exports').read_text().splitlines()}; gone = [n for n in NEEDED if n not in have]
if gone: sys.exit(f'this PS3 system software lacks {len(gone)} of the {len(NEEDED)} functions that the game needs: ' + ' '.join(gone[:12]) + '. Install version 4.93 in RPCS3 and set the game up again')
tested = True
NAMES = {(0, 0x20380): 'kernel1', (0, 0x20C00): 'kernel2', (0, 0x21480): 'service', (0, 0x23680): 'tasks', (0, 0x25500): 'tasks2_a', (0, 0x25B80): 'tasks2_b', (0, 0x26300): 'jobchain_a', (0, 0x2A180): 'jobchain_b', (1, 0x7200): 'jobqueue'}
for n, (lib, base) in enumerate((('libsre', 0x2000000), ('libspurs_jq', 0x2040000))):
    d = (R / f'{lib}.elf').read_bytes(); fs, = struct.unpack_from('>Q', d, 64 + 32); m = d[0x1000:0x1000 + fs]; W = lambda o: struct.unpack_from('>I', m, o)[0]; found = []; inside = 0
    for o in range(0, len(m) - 16, 128):
        if o < inside: continue
        if m[o:o + 7] == b'\x7fELF\1\2\1' and m[o + 19] == 23: found.append((o, 'elf')); h = o + W(o + 28); inside = max(o + W(h + 32 * i + 4) + W(h + 32 * i + 16) for i in range(m[o + 45]))
        elif all(W(o + 4 * k) & 0xFE00007F == 0x42000002 for k in range(4)): found.append((o, 'policy'))
    names = [v for (l, o), v in NAMES.items() if l == n]; tested = tested and [o for l, o in NAMES if l == n] == [o for o, _ in found]      # another version: the same number of programs keep their names by their order, else they are numbered
    for k, (o, kind) in enumerate(found):
        name = names[k] if len(found) == len(names) else f'{lib}_{k}'
        end = found[k + 1][0] if k + 1 < len(found) else len(m)
        while end > o and W(end - 4) == 0: end -= 4
        b = m[o:end]; p = dict(kind=kind, name=name, va=base + o, size=len(b), image=f'fw_{name}.{"elf" if kind == "elf" else "bin"}'); (out / p['image']).write_bytes(b)
        if kind == 'elf':
            h = struct.unpack_from('>HHIIIIIHHHHHH', b, 16); ph = [struct.unpack_from('>8I', b, h[4] + 32 * i) for i in range(h[9])]
            p.update(entry=h[3], loads=[dict(at=x[2], file=x[1], bytes=x[4], memory=x[5], code=bool(x[6] & 1)) for x in ph if x[0] == 1])
        progs.append(p); print(p['image'], hex(p['va']), hex(p['size']))
if not tested or len(progs) != len(NAMES): print(f'this is not the system software the port is tested with: {len(progs)} programs in its libraries')
if not {'elf', 'policy'} <= {p['kind'] for p in progs}: sys.exit('no SPU programs were found in the libraries of this PS3 system software. Install version 4.93 in RPCS3 and set the game up again')
json.dump(dict(programs=progs), open(out / 'index.json', 'w'), indent=1)
