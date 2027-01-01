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
# ---- programs of our own in the formats of the console's (as launcher/tests/easy_made.py makes them for the Windows setup)
def noise(seed, n): return b''.join(hashlib.sha1(f'{seed} {i}'.encode()).digest() for i in range(n // 20 + 1))[:n]
def write_elf(pieces, sections, entry, tail=b'', kind=2, flags=0):      # pieces: (type, flags, place in the file, address, other, bytes, room, step)
    end = max(at + len(b) for _, _, at, _, _, b, _, _ in pieces); so = (end + 7) // 8 * 8 if sections else 0; f = bytearray(max(end, so + 64 * len(sections)))
    for _, _, at, _, _, b, _, _ in pieces: f[at:at + len(b)] = b
    f[:64] = struct.pack('>4s5B7xHHIQQQIHHHHHH', b'\x7fELF', 2, 2, 1, 0x66, 0, kind, 21, 1, entry, 64, so, flags, 64, 56, len(pieces), 64, len(sections), max(0, len(sections) - 1))
    for i, (t, fl, at, va, pa, b, room, step) in enumerate(pieces): f[64 + 56 * i:120 + 56 * i] = struct.pack('>IIQQQQQQ', t, fl, at, va, pa, len(b), room, step)
    for i, s in enumerate(sections): f[so + 64 * i:so + 64 * i + 64] = struct.pack('>IIQQQQIIQQ', *s)
    return bytes(f) + tail
def program(seed='one', shift=0, no_sections=False, zeros=0, tail=b'', change=None, more=b''):      # as RPCS3 makes it. shift, no_sections, zeros, tail: as another tool may write the same program. change: a place in the code that is another one; more: data that the disc's has not
    text = bytearray(noise(seed, 0x6000)); data = noise(seed + 'd', 0x1800) + b'\1'
    if change is not None: text[change] ^= 0x40
    head = 64 + 56 * 4; text[:head] = bytes(head); data = data + more + bytes(zeros); at = 0x10000 + shift; sections = [] if no_sections else [(0,) * 10, (11, 1, 6, 0x10200, 0x200, 0x5E00, 0, 0, 4, 0), (17, 1, 3, 0x20000, at, 0x1801, 0, 0, 16, 0), (1, 3, 0, 0, at + 0x1801, 0x20, 0, 0, 1, 0)]
    return write_elf([(1, 0x400005, 0, 0x10000, 0x10000, bytes(text), 0x6000, 0x10000), (1, 0x600006, at, 0x20000, 0x20000, data, 0x4000, 0x10000), (1, 4, at + 0x1801, 0, 0, b'', 0, 0x10000), (7, 4, at + 0x100, 0x20100, 0x20100, data[0x100:0x110], 0x40, 8)], sections, 0x20010, tail=tail)
def library(number=0x492000, change=False):                             # with the number of its version in it, as ps3.library looks for it
    code = bytearray(noise('library', 0x3000))
    for i in range(0, len(code), 4): code[i] = 0x38                     # no instruction that looks like one of the two
    for k in range(5): code[0x400 + 64 * k:0x408 + 64 * k] = struct.pack('>II', 0x3C600000 | number >> 16, 0x60630000 | number & 0xFFFF)
    if change: code[0x2000] ^= 1
    b = bytearray(write_elf([(1, 0x400005, 0x100, 0, 0x2E000, bytes(code), 0x4000, 0x80)], [], 0, kind=0xFFA4, flags=0x1000000)); return bytes(b)
def debug_self(elf, apart=False, packed=False):                         # the maker's own unencrypted wrapper; apart: without the whole ELF in it
    import zlib; pn, sn = struct.unpack_from('>H', elf, 56)[0], struct.unpack_from('>H', elf, 60)[0]; so = struct.unpack_from('>Q', elf, 40)[0]; P = [struct.unpack_from('>IIQQQQQQ', elf, 64 + 56 * i) for i in range(pn)]; head = 0x900
    h = bytearray(head); h[0x90:0xD0] = elf[:64]; h[0xD0:0xD0 + 56 * pn] = elf[64:64 + 56 * pn]; body = b''; table = 0x400
    if apart:
        for i, p in enumerate(P): b = elf[p[2]:p[2] + p[5]]; z = zlib.compress(b) if packed and b else b; h[table + 32 * i:table + 32 * i + 32] = struct.pack('>QQIIII', head + len(body), len(z), 2 if packed and b else 1, 0, 0, 0); body += z + bytes(-len(z) % 16)
        at = head + len(body) if sn else 0; body += elf[so:so + 64 * sn]
    else: body = elf; at = head + so if sn else 0
    h[:0x50] = struct.pack('>4sIHHIQQQQQQQQ', b'SCE\0', 2, 0x8000, 1, 0x400, head, len(elf), 3, 0x70, 0x90, 0xD0, at, table); return bytes(h) + body
