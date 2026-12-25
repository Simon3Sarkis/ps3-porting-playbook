"""Extracts every SPU program of an EBOOT: python -I tools/scan/spu_programs.py exe/v106/EBOOT.elf OUTDIR

Three kinds: ELF files, SPURS jobs (raw images with a JOBCRT header at +0x30 and an info block at the end), and what is left over
where SPU returns (bi $0) stand outside both. Writes the images and index.json.
The other versions hold the same programs, byte for byte, only somewhere lower. They get the names and places of 1.06, so that everything behind this is the same for all; the runtime takes the difference off again (places.cpp)."""
import json, re, struct, sys
from pathlib import Path
d = open(sys.argv[1], 'rb').read(); out = Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True); W = lambda o: struct.unpack('>I', d[o:o + 4])[0]
entry = struct.unpack('>Q', d[24:32])[0]; up = 0xD5AD00 - (d.index(b'JOBCRT Ver13') - 0x30)      # where the first job lies in 1.06, less where it lies here
so, sn = struct.unpack('>Q', d[40:48])[0], struct.unpack('>H', d[60:62])[0]; text_end = max(x[3] + x[5] for x in (struct.unpack('>IIQQQQ', d[so + 64 * i:so + 64 * i + 40]) for i in range(sn)) if x[2] & 4)
po, = struct.unpack('>Q', d[32:40]); seg = [struct.unpack('>IIQQQQQQ', d[po + 56 * i:po + 56 * i + 56]) for i in range(struct.unpack('>H', d[56:58])[0])]
def va(o): return next((s[3] + o - s[2] for s in seg if s[0] == 1 and s[5] and s[2] <= o < s[2] + s[5]), None)
progs = []
for m in re.finditer(rb'\x7fELF\x01\x02\x01', d):
    o = m.start(); h = struct.unpack('>HHIIIIIHHHHHH', d[o + 16:o + 52])
    if h[1] != 23: continue
    ph = [struct.unpack('>8I', d[o + h[4] + 32 * i:o + h[4] + 32 * i + 32]) for i in range(h[9])]; sh = [struct.unpack('>10I', d[o + h[5] + 40 * i:o + h[5] + 40 * i + 40]) for i in range(h[11])]
    end = max([p[1] + p[4] for p in ph] + [h[5] + 40 * h[11], h[4] + 32 * h[9]] + [s[4] + s[5] for s in sh if s[1] != 8]); name = ''
    if sh:
        st = sh[h[12]]
        for s in sh:
            if d[o + st[4] + s[0]:o + st[4] + s[0] + 14] == b'.note.spu_name': name = d[o + s[4] + 20:o + s[4] + s[5]].split(b'\0')[0].decode()
    progs.append(dict(kind='elf', file=o, va=va(o), size=end, entry=h[3], name=name, loads=[dict(at=p[2], file=p[1], bytes=p[4], memory=p[5], code=bool(p[6] & 1)) for p in ph if p[0] == 1]))
for m in re.finditer(rb'JOBCRT Ver13', d):
    o = m.start() - 0x30; i = d.find(b'%SPURS JOB INFO%', o)
    if W(o + 0x20) != 0xA5A5A5A5 or i < 0: sys.exit(f'job at {o:X} looks different')
    progs.append(dict(kind='job', file=o, va=va(o), size=i + 0x20 - o, header=[W(o + 0x3C + 4 * k) for k in range(9)], info=[W(i + 16 + 4 * k) for k in range(8)]))
# The SPURS job queue's policy module has no header: it stands behind the last ELF and one pointer in the data refers to it
last = max((p for p in progs if p['kind'] == 'elf'), key=lambda p: p['file']); lo = last['file'] + last['size']; hi = seg[0][5]
to = sorted({W(o) for o in range(seg[1][2], seg[1][2] + seg[1][5], 4) if seg[0][3] + lo <= W(o) < seg[0][3] + hi})
note = next(s for s in seg if s[0] == 0x60000001)[2]                       # the next thing after it
if not to or entry == 0xF13170 and len(to) != 1: sys.exit(f'{len(to)} pointers behind the last ELF, expected the policy module only')      # the others have numbers that look like pointers into the middle of it
o = to[0] - seg[0][3]; progs.append(dict(kind='policy', file=o, va=to[0], size=note - o))
progs.sort(key=lambda p: p['file'])
for a, b in zip(progs, progs[1:]):
    if a['file'] + a['size'] > b['file']: sys.exit(f"{a['file']:X} and {b['file']:X} overlap")
inside = lambda o: any(p['file'] <= o < p['file'] + p['size'] for p in progs)
left = [o for o in range(seg[1][2], seg[1][2] + seg[1][5], 4) if W(o) == 0x35000000 and not inside(o)] + [o for o in range(text_end - 0x10000, seg[0][5], 4) if W(o) == 0x35000000 and not inside(o)]
groups = []
for o in sorted(set(left)):
    if groups and o - groups[-1][-1] < 0x2000 and not any(groups[-1][-1] < p['file'] < o for p in progs): groups[-1].append(o)
    else: groups.append([o])
for k, p in enumerate(progs):
    b = d[p['file']:p['file'] + p['size']]; p['file'] += up; p['va'] += up; p['image'] = f"{k:02}_{p['kind']}_{p['file']:X}.{'elf' if p['kind'] == 'elf' else 'bin'}"; (out / p['image']).write_bytes(b)
json.dump(dict(programs=progs, returns_outside=[dict(first=g[0], last=g[-1], count=len(g)) for g in groups]), open(out / 'index.json', 'w'), indent=1)
print(f"{len(progs)} programs: {sum(p['kind'] == 'elf' for p in progs)} ELFs, {sum(p['kind'] == 'job' for p in progs)} jobs, {sum(p['kind'] == 'policy' for p in progs)} policy module, {sum(p['size'] for p in progs if p['kind'] == 'job'):,} bytes of jobs")
print('returns outside:', [(hex(g[0]), hex(g[-1]), len(g)) for g in groups])
for p in progs:
    if p['kind'] == 'job': print(p['image'], hex(p['size']), [hex(x) for x in p['header'][:4]], [hex(x) for x in p['info'][:6]])
