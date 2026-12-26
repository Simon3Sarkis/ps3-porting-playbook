"""Small made-up files with the open headers of PlayStation 3 files, for the tests: nothing of a real game is in them"""
import hashlib, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'engine')); import ps3
def iso(tree, cut=0, hide=False):                                      # tree: {'A/B.BIN': bytes}. An ISO 9660 image with one list of files for each folder
    S = 2048; dirs = {''}
    for n in tree:
        p = n.split('/')[:-1]
        for i in range(len(p)): dirs.add('/'.join(p[:i + 1]))
    dirs = sorted(dirs); kids = {d: [] for d in dirs}
    for d in dirs[1:]: kids[d.rpartition('/')[0]].append((d, True))
    for n in tree: kids[n.rpartition('/')[0]].append((n, False))
    entry = lambda name, at, size, flag: (lambda e: bytes([len(e) + 1]) + e)(b'\0' + struct.pack('<I', at) + struct.pack('>I', at) + struct.pack('<I', size) + struct.pack('>I', size) + bytes(7) + bytes([flag, 0, 0]) + struct.pack('<H', 1) + struct.pack('>H', 1) + bytes([len(name)]) + name + (b'' if len(name) % 2 else b'\0'))
    def listing(d, at):
        out = b''; own = at.get(d, 0)
        for e in [entry(b'\0', own, S, 2), entry(b'\1', own, S, 2)] + [entry((n.rpartition('/')[2] + ('' if is_dir else ';1')).encode(), at.get(n, 0), at.get('#' + n, S), 2 if is_dir else 0) for n, is_dir in sorted(kids[d])]:
            if len(out) % S + len(e) > S: out += bytes(S - len(out) % S)
            out += e
        return out + bytes(-len(out) % S)
    at, place = {}, 18
    for d in dirs: at[d] = place; at['#' + d] = len(listing(d, {})); place += at['#' + d] // S
    for n in sorted(tree): at[n] = place; at['#' + n] = len(tree[n]); place += (len(tree[n]) + S - 1) // S
    root = entry(b'\0', at[''], at['#'], 2); v = bytearray(S); v[:6] = b'\1CD001'; v[156:156 + len(root)] = root; img = bytearray(place * S); img[16 * S:17 * S] = v
    for d in dirs: b = listing(d, at); img[at[d] * S:at[d] * S + len(b)] = b
    for n, b in tree.items(): img[at[n] * S:at[n] * S + len(b)] = b if not hide or n == 'PS3_DISC.SFB' else bytes(x ^ 0x5A for x in b)
    return bytes(img[:len(img) - cut])
def sfo(**k): return ps3.make_sfo(sorted(k.items()))
def sfb(title): b = bytearray(0x600); b[:4] = b'.SFB'; t = f'{title[:4]}-{title[4:]}'.encode(); b[0x220:0x220 + len(t)] = t; return bytes(b)
def pkg(title, version, needs='', size=0x5000, label='UPDATE0000000001'):
    v = bytes(int(x) for x in version.split('.')); name = f'UP0001-{title}_00-{label}'.encode(); meta = struct.pack('>II', 8, 8) + bytes(6) + v + (struct.pack('>II', 11, 8) + bytes(int(x) for x in needs.split('.')) + bytes(6) if needs else b''); b = bytearray(size - 32); b[:4] = b'\x7fPKG'; b[4:8] = b'\x80\0\0\1'; struct.pack_into('>II', b, 8, 0xC0, 2 if needs else 1); struct.pack_into('>Q', b, 0x18, size); b[0x30:0x30 + len(name)] = name; b[0xC0:0xC0 + len(meta)] = meta; return bytes(b) + hashlib.sha1(b).digest() + bytes(12)
def pup(version, size=0x2000): b = bytearray(size); b[:8] = b'SCEUF\0\0\0'; struct.pack_into('>QQQ', b, 24, 1, 0x300, size - 0x300); struct.pack_into('>QQQQ', b, 48, 0x100, 0x200, 4, 0); b[0x200:0x204] = version.encode(); return bytes(b)
def appimage(size=4096): b = bytearray(size); b[:4] = b'\x7fELF'; b[4] = 2; b[8:11] = b'AI\2'; struct.pack_into('<Q', b, 40, 64); struct.pack_into('<HH', b, 58, 64, 1); b[128:132] = b'hsqs'; struct.pack_into('<Q', b, 128 + 40, size - 128); return bytes(b)
