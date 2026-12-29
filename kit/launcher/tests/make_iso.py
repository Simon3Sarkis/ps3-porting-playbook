"""A small disc image for the tests of Image (src/sources.cpp): python tests/make_iso.py GAME_DISC_FOLDER OUT.iso [--whole]
Only the files the check looks at, a folder of more than one sector, a file in two pieces (as files over 4 GB are on real discs) and PS3_UPDATE, which must not be unpacked.
--pc: as a program on a PC makes one: a first list with cut names, and a second one (Joliet) with the true ones. --loose: with one of these, only long names are cut. --cut: with the first one only. --same: with --cut, names that are cut to the same stay the same
--whole: every file of the folder, 13 GB, for release_proof.py (a minute or two)"""
import re, struct, sys
from pathlib import Path
src, out = Path(sys.argv[1]), Path(sys.argv[2]); keep = ['PS3_DISC.SFB', 'PS3_GAME/PARAM.SFO', 'PS3_GAME/ICON0.PNG', 'PS3_GAME/USRDIR/EBOOT.BIN', 'PS3_GAME/USRDIR/audio/globals/weapons.bnk', 'PS3_GAME/USRDIR/audio/globals/global.bnk', 'PS3_GAME/USRDIR/tmxconfig.sdat', 'PS3_GAME/TROPDIR/NPWR00295_00/TROPHY.TRP']
tree = {}
def put(path, data):
    d = tree
    *folders, name = path.split('/')
    for f in folders: d = d.setdefault(f, {})
    d[name] = data
whole = '--whole' in sys.argv
leave = next((x.partition('=')[2] for x in sys.argv if x.startswith('--without=')), '')      # --without=REGEX: files that are not in it
for k in keep if not whole else []: put(k, (src / k).read_bytes())
for f in src.rglob('*') if whole else []:
    if f.is_file() and not (leave and re.search(leave, f.as_posix())): put(f.relative_to(src).as_posix(), f)
for i in range(0 if whole else 90): put(f'PS3_GAME/USRDIR/many/a_file_with_a_long_name_{i:03}.dat', bytes([i]) * (i * 50))
if not whole: put('PS3_GAME/USRDIR/many/empty', b''); put('PS3_GAME/USRDIR/pieces.bin', [bytes(range(256)) * 400, b'second piece' * 1000]); put('PS3_UPDATE/PS3UPDAT.PUP', b'x' * 5000)
parts, count = [], 20                                                 # (first sector, bytes or a file); the first 20 sectors are the head
size_of = lambda x: x.stat().st_size if isinstance(x, Path) else len(x)
def add(data): global count; at = count; parts.append((at, data)); count += max(1, -(-size_of(data) // 2048)); return at
both = lambda f, v: struct.pack('<' + f, v) + struct.pack('>' + f, v)
def entry(name, at, size, flags): e = b'\0' + both('I', at) + both('I', size) + bytes(7) + bytes([flags, 0, 0]) + both('H', 1) + bytes([len(name)]) + name; e += b'\0' * (len(e) % 2 == 0); return bytes([len(e) + 1]) + e
UPPER = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_'
def cut(name, taken, is_folder):                                       # as mkisofs does it: capitals, _ for every other sign, one dot, 31 letters at most
    if '--loose' in sys.argv and not is_folder:                        # another program: letters and dots stay, only what is longer than 20 is cut
        r, k, (base, _dot, end) = name, 0, name.rpartition('.')
        while (len(r) > 20 or r in taken) and len(name) > 20: r = f'{base[:16 - len(end)]}{k:03}.{end}'; k += 1
        taken.add(r); return r
    base, dot, end = name.upper().rpartition('.') if not is_folder else (name.upper(), '', '')
    if not dot: base, end = name.upper(), ''
    clean = lambda s: ''.join(c if c in UPPER else '_' for c in s); base, end = clean(base), clean(end)[:3]; r = f'{base[:30 - len(end)]}' + ('' if is_folder else '.' + end); k = 0
    while r in taken and '--same' not in sys.argv: r = f'{base[:27 - len(end)]}{k:03}' + ('' if is_folder else '.' + end); k += 1
    taken.add(r); return r
placed = {}
def put_once(p):
    if id(p) not in placed: placed[id(p)] = add(p)
    return placed[id(p)]
def folder(d, kind=''):                                                # kind: '' true names, 'cut', 'wide'
    if kind:
        entries = []; taken = set()
        for name, x in sorted(d.items()):
            shown = cut(name, taken, isinstance(x, dict)) if kind == 'cut' else name; code = lambda s: s.encode('ascii' if kind == 'cut' else 'utf-16-be')
            if isinstance(x, dict): at, size = folder(x, kind); entries.append(entry(code(shown), at, size, 2)); continue
            pieces = x if isinstance(x, list) else [x]
            for i, p in enumerate(pieces): entries.append(entry(code(shown + ';1'), put_once(p), size_of(p), 0x80 if i + 1 < len(pieces) else 0))
        data = b''
        for e in [entry(b'\0', 0, 2048, 2), entry(b'\1', 0, 2048, 2)] + entries:
            if len(data) % 2048 + len(e) > 2048: data += b'\0' * (-len(data) % 2048)
            data += e
        data += b'\0' * (-len(data) % 2048); return add(data), len(data)
    entries = []
    for name, x in sorted(d.items()):
        if isinstance(x, dict): at, size = folder(x); entries.append(entry(name.encode(), at, size, 2))
        else:
            pieces = x if isinstance(x, list) else [x]
            for i, p in enumerate(pieces): entries.append(entry((name + ';1').encode(), add(p), size_of(p), 0x80 if i + 1 < len(pieces) else 0))
    data = b''
    for e in [entry(b'\0', 0, 2048, 2), entry(b'\1', 0, 2048, 2)] + entries:
        if len(data) % 2048 + len(e) > 2048: data += b'\0' * (-len(data) % 2048)
        data += e
    data += b'\0' * (-len(data) % 2048); return add(data), len(data)
def descriptor(what, kind):
    at, size = folder(tree, kind); head = bytearray(2048); head[0:7] = bytes([what]) + b'CD001\1'; root = entry(b'\0', at, size, 2); head[156:156 + len(root)] = root
    if what == 2: head[88:91] = b'%/@'
    return bytes(head)
pc = '--pc' in sys.argv; heads = [descriptor(1, 'cut' if pc or '--cut' in sys.argv else '')] + ([descriptor(2, 'wide')] if pc else []) + [b'\xffCD001\1']; parts += [(16 + i, h) for i, h in enumerate(heads)]
with open(out, 'wb') as f:
    f.truncate(count * 2048)
    for at, x in parts:
        f.seek(at * 2048)
        if isinstance(x, Path):
            with open(x, 'rb') as g:
                while b := g.read(16 << 20): f.write(b)
        else: f.write(x)
print(count * 2048, 'bytes')
