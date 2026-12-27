"""Extracts every SPU program of an EBOOT: python -I tools/scan/spu_programs.py exe/game/EBOOT.elf exe/game/spu [--images LIST]

Four kinds are known and translated: ELF files, SPURS jobs (raw images with a JOBCRT header at +0x30 and an info block at the end), SPURS policy modules (raw images for address 0xA00;
there may be none, one or several) and modules (raw images with a header that says for which place of local store they are linked). Writes the images and index.json.

What looks like an SPU program and is none of these is listed with its place, on the screen and in index.json under "unknown": it is NOT translated, somebody has to look at it. These are
images with the signature of the SPU's compiler (four `ila $2`) in the open, jobs with another header, and ELF files that are not whole. Under "returns_outside" stands where SPU returns (bi $0)
lie outside of all that: mostly numbers that happen to look like one, but a program without a signature would show up there.

LIST: raw images without a header, for example the jobs of a game's own scheduler. Nothing in them says where they belong, so somebody has to read that in the code that loads them. A line:
  ADDRESS BYTES SHA-1 module|policy PLACE ENTRY ; why        hexadecimal; ADDRESS: in the program; PLACE and ENTRY: in local store
An image that is not the one that the line was written for, or one that overlaps another program, stops everything."""
import hashlib, json, re, struct, sys
from pathlib import Path
d = open(sys.argv[1], 'rb').read(); out = Path(sys.argv[2]); W = lambda o: struct.unpack_from('>I', d, o)[0]
if d[:6] != b'\x7fELF\2\2' or struct.unpack_from('>H', d, 18)[0] != 21: sys.exit(f'{sys.argv[1]} is not a PPC64 ELF (still encrypted?)')
po, so = struct.unpack_from('>QQ', d, 32); seg = [struct.unpack_from('>IIQQQQQQ', d, po + 56 * i) for i in range(struct.unpack_from('>H', d, 56)[0])]
load = [s for s in seg if s[0] == 1 and s[5]]                                   # type, flags, place in the file, address, -, bytes in the file
sections = [struct.unpack_from('>IIQQQQIIQQ', d, so + 64 * i) for i in range(struct.unpack_from('>H', d, 60)[0])]; code = [(s[4], s[4] + s[5]) for s in sections if s[1] == 1 and s[2] & 4 and s[5]]      # the PPU's code
if not code: sys.exit(f'{sys.argv[1]} has no sections with code')
def segment(o): return next((s for s in load if s[2] <= o < s[2] + s[5]), None)
def va(o): s = segment(o); return s and s[3] + o - s[2]
text = {s[2]: max([b for a, b in code if s[2] <= a < s[2] + s[5]], default=s[2]) for s in load}      # by segment: where the PPU's code ends, everything behind it is data
data = [o for s in load for o in range(text[s[2]] + 3 & ~3, s[2] + s[5] - 3, 4)]
progs = []; unknown = []
def odd(o, size, what, **more): unknown.append(dict(file=o, va=va(o), size=size, what=what, **more))

# ---- ELF files
for m in re.finditer(rb'\x7fELF\x01\x02\x01', d):
    o = m.start()
    if o + 52 > len(d) or struct.unpack_from('>H', d, o + 18)[0] != 23: continue
    h = struct.unpack_from('>HHIIIIIHHHHHH', d, o + 16)
    try:
        ph = [struct.unpack_from('>8I', d, o + h[4] + 32 * i) for i in range(h[9])]; sh = [struct.unpack_from('>10I', d, o + h[5] + 40 * i) for i in range(h[11])]
        end = max([p[1] + p[4] for p in ph] + [h[5] + 40 * h[11], h[4] + 32 * h[9]] + [s[4] + s[5] for s in sh if s[1] != 8]); name = ''
        if not ph or o + end > len(d): raise struct.error
    except struct.error: odd(o, 52, 'an ELF file that is not whole'); continue
    if sh:
        st = sh[h[12]]
        for s in sh:
            if d[o + st[4] + s[0]:o + st[4] + s[0] + 14] == b'.note.spu_name': name = d[o + s[4] + 20:o + s[4] + s[5]].split(b'\0')[0].decode()
    progs.append(dict(kind='elf', file=o, va=va(o), size=end, entry=h[3], name=name, loads=[dict(at=p[2], file=p[1], bytes=p[4], memory=p[5], code=bool(p[6] & 1)) for p in ph if p[0] == 1]))
# ---- images that the game's list describes
listed = []
if '--images' in sys.argv:
    for n, line in enumerate(open(sys.argv[sys.argv.index('--images') + 1], encoding='utf8'), 1):
        if not (line := line.split(';')[0].split()): continue
        try: at, size, sha, kind, place, entry = int(line[0], 16), int(line[1], 16), line[2].lower(), line[3], int(line[4], 16), int(line[5], 16); right = len(line) == 6
        except (ValueError, IndexError): right = False
        if not right or kind not in ('module', 'policy') or kind == 'policy' and (place, entry) != (0xA00, 0xA00) or place % 16 or entry % 4 or not 0 <= place <= entry < place + size or place + size > 0x40000: sys.exit(f'images, line {n}: this makes no sense')
        o = next((at - s[3] + s[2] for s in load if s[3] <= at and at + size <= s[3] + s[5]), None)
        if o is None or hashlib.sha1(d[o:o + size]).hexdigest() != sha: sys.exit(f'images, line {n}: at {at:X} does not stand the image that this line was written for')
        progs.append(dict(kind=kind, file=o, va=at, size=size, **(dict(entry=entry, loads=[dict(at=place, file=0, bytes=size, memory=size, code=True)]) if kind == 'module' else {}))); listed.append((n, progs[-1]))
# ---- jobs
inside = lambda o: any(p['file'] <= o < p['file'] + p['size'] for p in progs)
for m in re.finditer(rb'JOBCRT Ver(\d+)', d):
    o = m.start() - 0x30; i = d.find(b'%SPURS JOB INFO%', o); following = d.find(b'JOBCRT Ver', m.end())
    while following >= 0 and not d[following + 10:following + 11].isdigit(): following = d.find(b'JOBCRT Ver', following + 1)      # the bare words are a text of the header's owner
    why = f'a job with the header {m[0].decode()}, only Ver13 is known' if m[1] != b'13' else 'a job whose header looks different' if o < 0 or W(o + 0x20) != 0xA5A5A5A5 else 'a job without an info block' if i < 0 or 0 <= following < i else ''
    if why: odd(max(o, 0), 0x60, why); continue
    progs.append(dict(kind='job', file=o, va=va(o), size=i + 0x20 - o, header=[W(o + 0x3C + 4 * k) for k in range(9)], info=[W(i + 16 + 4 * k) for k in range(8)]))
# ---- raw images with a signature. A policy module works with what the SPURS kernel keeps at 1C0 and 1D0: all of Sony's own do, and no job does
signed = [m.start() for m in re.finditer(rb'(?s)(?=(?:[\x42\x43]..[\x02\x82]){4})', d) if not m.start() % 16 and all(W(m.start() + 4 * k) & 0xFE00007F == 0x42000002 for k in range(4))]
# Some modules that are loaded by hand (DEADDEAD twice at +28, see below) have other words in place of the signature, the first equal to the fourth: they are known by the header alone
for m in re.finditer(rb'(?=(?:\xde\xad){4})', d):
    o = m.start() - 0x28
    if o >= 0 and o % 128 == 0 and W(o) == W(o + 12) and o not in signed and W(o + 0x1C) % 16 == W(o + 0x10) % 4 == 0 and 48 <= W(o + 0x1C) <= W(o + 0x10) < 0x40000: signed.append(o)
signed = sorted(o for o in signed if not inside(o) and segment(o) and o >= text[segment(o)[2]] and all(u['file'] != o for u in unknown))
address = {}                                                                   # who points where
wanted = {va(o) for o in signed}
for o in data:
    if W(o) in wanted: address.setdefault(W(o), []).append(o)
notes = [s[2] for s in seg if s[0] == 0x60000001 and s[5]]
def until(o, starts): s = segment(o); return min([s[2] + s[5]] + [x for x in (*starts, *notes, *(p['file'] for p in progs)) if x > o])      # up to the next thing
# A module: a raw image with a header behind its signature, linked for one place of local store. Two forms are known; both have the entry at +10, the end of what is loaded at +14 (where its empty memory begins) and the size of
# that at +18. The mark C0DEC0DE at +20: +10 and +14 count from the image, +28 is where the image goes (a module that a job manager on the SPU loads). DEADDEAD twice at +28: all of them are places in local store, and +1C is
# that of the text at +30 (loaded by hand, for example into a raw SPU). The length: the word behind a pointer to the image, if it fits; else up to +14 or the next thing, without the zeros at the end
# (A policy module is also known by its first words: lqa $1; ai $2,$1,32; il $5,0; stqd $2,0($1). Some small ones read only one of the two places below)
def module(o, end):
    h = [W(o + 16 + 4 * k) for k in range(8)] if o + 48 <= end else None
    if h and h[4] == 0xC0DEC0DE: at, entry, stop = h[6], h[6] + h[0], h[1]
    elif h and h[6] == h[7] == 0xDEADDEAD: at, entry, stop = h[3] - 0x30, h[0], h[1] - (h[3] - 0x30)
    else: return None
    room = end - o; size = next((s for a in address.get(va(o), []) if a + 8 <= len(d) for s in [W(a + 4)] if 0 <= room - s < 0x100 and s % 16 == 0 and s >= 48), 0)
    if not size and stop <= 48 and at + room > 0x40000: room = min([W(a) - va(o) for a in data if 48 < W(a) - va(o) < room] + [room])      # nothing says how long it is, and up to the next program is more than local store: up to the next thing that something points to
    if not size: size = min(room, stop) if stop > 48 else room; size = max(48, len(d[o:o + size].rstrip(b'\0')) + 15 & ~15)
    if at % 16 or entry % 4 or not at <= entry < at + size or at + size > 0x40000: return None      # no place or entry that makes sense: listed as unknown
    return dict(kind='module', file=o, va=va(o), size=size, entry=entry, loads=[dict(at=at, file=0, bytes=size, memory=size, code=True)])
modules = []; second = []
for k, o in enumerate(signed):
    if modules and o < modules[-1]['file'] + modules[-1]['size']: second.append((o, modules[-1])); continue      # nothing points to it: a part of the module
    if m := module(o, until(o, signed[k + 1:k + 2])): modules.append(m); continue
    e = until(o, signed[k + 1:k + 2]); reads = {(W(a) >> 7 & 0xFFFF) * 4 for a in range(o + 16, e - 3, 4) if W(a) >> 23 == 0x61}      # lqa: what it loads from fixed places
    if o % 128 == 0 and ({0x1C0, 0x1D0} <= reads or W(o + 16) >> 23 == 0x61 and [W(o + 20), W(o + 24), W(o + 28)] == [0x1C080082, 0x40800005, 0x24000082]): modules.append(dict(kind='policy', file=o, va=va(o), size=until(o, [x for x in signed[k + 1:] if va(x) in address or module(x, until(x, []))]) - o)); continue
    odd(o, e - o, 'a raw image with a signature', signature=d[o:o + 16].hex(), then=[W(o + 16 + 4 * k) for k in range(4)], pointers=address.get(va(o), [])[:4])
progs += modules; progs.sort(key=lambda p: p['file'])
for n, a in listed:                                                             # only now are all programs known. Below, one of the two would be dropped, and a wrong line could take away a program that was found without it
    if b := next((b for b in progs if b is not a and a['file'] < b['file'] + b['size'] and b['file'] < a['file'] + a['size']), None): sys.exit(f"images, line {n}: {a['va']:X} overlaps another program ({b['kind']}), at {b['va'] or b['file']:X}")
for a, b in list(zip(progs, progs[1:])):
    if a['file'] + a['size'] > b['file']: odd(b['file'], b['size'], f"a program ({b['kind']}) that begins inside another one, at {a['file']:X}"); progs.remove(b)
unknown.sort(key=lambda u: u['file'])
# ---- returns that belong to nobody
left = [o for o in data if W(o) == 0x35000000 and not inside(o) and not any(u['file'] <= o < u['file'] + u['size'] for u in unknown)]; groups = []
for o in left:
    if groups and o - groups[-1][-1] < 0x2000 and not any(groups[-1][-1] < p['file'] < o for p in progs): groups[-1].append(o)
    else: groups.append([o])
out.mkdir(parents=True, exist_ok=True)
for k, p in enumerate(progs):
    p['image'] = f"{k:02}_{p['kind']}_{p['file']:X}.{'elf' if p['kind'] == 'elf' else 'bin'}"; (out / p['image']).write_bytes(d[p['file']:p['file'] + p['size']])
json.dump(dict(programs=progs, returns_outside=[dict(first=g[0], last=g[-1], count=len(g)) for g in groups], **(dict(unknown=unknown) if unknown else {})), open(out / 'index.json', 'w'), indent=1)
count = lambda kind: sum(p['kind'] == kind for p in progs)
print(f"{len(progs)} programs: {count('elf')} ELFs, {count('job')} jobs, {count('policy')} policy module{'' if count('policy') == 1 else 's'}, {f"{count('module')} modules, " if count('module') else ''}{sum(p['size'] for p in progs if p['kind'] == 'job'):,} bytes of jobs")
print('returns outside:', [(hex(g[0]), hex(g[-1]), len(g)) for g in groups])
for p in progs:
    if p['kind'] == 'job': print(p['image'], hex(p['size']), [hex(x) for x in p['header'][:4]], [hex(x) for x in p['info'][:6]])
for o, p in second: print(f"{p['image']}: at +{o - p['file']:X} stands a second signature; no pointer leads there, so it was taken as a part of this module")
if unknown:
    print(f'UNKNOWN: {len(unknown)} things that look like SPU programs and are NOT translated:'); place = lambda x: '-' if x is None else f'{x:08X}'
    for u in unknown: print(f"  file {u['file']:08X}, address {place(u['va'])}, up to {u['size']:X} bytes: {u['what']}" + (f", then {' '.join(f'{x:08X}' for x in u['then'])}, " + ('pointers at ' + ' '.join(place(va(x)) for x in u['pointers']) if u['pointers'] else 'no pointer in the data') if 'then' in u else ''))
