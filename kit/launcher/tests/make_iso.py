"""A small disc image for the tests of Image (src/sources.cpp): python tests/make_iso.py GAME_DISC_FOLDER OUT.iso [--whole]
Only the files the check looks at, a folder of more than one sector, a file in two pieces (as files over 4 GB are on real discs) and PS3_UPDATE, which must not be unpacked.
--whole: every file of the folder, 13 GB, for release_proof.py (a minute or two)"""
import struct, sys
from pathlib import Path
src, out = Path(sys.argv[1]), Path(sys.argv[2]); keep = ['PS3_DISC.SFB', 'PS3_GAME/PARAM.SFO', 'PS3_GAME/ICON0.PNG', 'PS3_GAME/USRDIR/EBOOT.BIN', 'PS3_GAME/USRDIR/audio/globals/weapons.bnk', 'PS3_GAME/USRDIR/audio/globals/global.bnk', 'PS3_GAME/USRDIR/tmxconfig.sdat', 'PS3_GAME/TROPDIR/NPWR00295_00/TROPHY.TRP']
tree = {}
def put(path, data):
    d = tree
    *folders, name = path.split('/')
    for f in folders: d = d.setdefault(f, {})
    d[name] = data
whole = '--whole' in sys.argv
for k in keep if not whole else []: put(k, (src / k).read_bytes())
for f in src.rglob('*') if whole else []:
    if f.is_file(): put(f.relative_to(src).as_posix(), f)
for i in range(0 if whole else 90): put(f'PS3_GAME/USRDIR/many/a_file_with_a_long_name_{i:03}.dat', bytes([i]) * (i * 50))
if not whole: put('PS3_GAME/USRDIR/many/empty', b''); put('PS3_GAME/USRDIR/pieces.bin', [bytes(range(256)) * 400, b'second piece' * 1000]); put('PS3_UPDATE/PS3UPDAT.PUP', b'x' * 5000)
parts, count = [], 20                                                 # (first sector, bytes or a file); the first 20 sectors are the head
size_of = lambda x: x.stat().st_size if isinstance(x, Path) else len(x)
def add(data): global count; at = count; parts.append((at, data)); count += max(1, -(-size_of(data) // 2048)); return at
both = lambda f, v: struct.pack('<' + f, v) + struct.pack('>' + f, v)
def entry(name, at, size, flags): e = b'\0' + both('I', at) + both('I', size) + bytes(7) + bytes([flags, 0, 0]) + both('H', 1) + bytes([len(name)]) + name; e += b'\0' * (len(e) % 2 == 0); return bytes([len(e) + 1]) + e
def folder(d):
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
at, size = folder(tree); head = bytearray(2048); head[0:7] = b'\1CD001\1'; root = entry(b'\0', at, size, 2); head[156:156 + len(root)] = root; parts += [(16, bytes(head)), (17, b'\xffCD001\1')]
with open(out, 'wb') as f:
    f.truncate(count * 2048)
    for at, x in parts:
        f.seek(at * 2048)
        if isinstance(x, Path):
            with open(x, 'rb') as g:
                while b := g.read(16 << 20): f.write(b)
        else: f.write(x)
print(count * 2048, 'bytes')
