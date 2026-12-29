"""What the files of a PlayStation 3 game say about themselves: PARAM.SFO, disc images (.iso), update packages (.pkg), the system software (PS3UPDAT.PUP), trophies. Only reads; only what is open (nothing here has a key)."""
import hashlib, os, struct
from pathlib import Path
class Stopped(Exception): pass
BLOCK = 1 << 20
def sfo(b):                                                            # {name: text or number}
    r = {}
    try:
        if b[:4] != b'\0PSF': return r
        keys, data, n = struct.unpack_from('<III', b, 8)
        for i in range(min(n, 200)):
            k, kind, size, _room, at = struct.unpack_from('<HHIII', b, 20 + 16 * i); name = b[keys + k:b.index(b'\0', keys + k)].decode('ascii', 'replace'); v = b[data + at:data + at + size]
            r[name] = struct.unpack('<I', v)[0] if kind == 0x404 and size == 4 else v.split(b'\0')[0].decode('utf8', 'replace')
    except (struct.error, ValueError): pass
    return r
def make_sfo(v):                                                       # [(name, text or number)], sorted by name as they have to be
    keys = data = table = b''
    for k, x in v:
        n = isinstance(x, int); b = struct.pack('<I', x) if n else x.encode() + b'\0'; size = len(b); b += bytes(-size % 4); table += struct.pack('<HHIII', len(keys), 0x404 if n else 0x204, size, len(b), len(data)); keys += k.encode() + b'\0'; data += b
    keys += bytes(-len(keys) % 4); return b'\0PSF' + struct.pack('<IIII', 0x101, 20 + len(table), 20 + len(table) + len(keys), len(v)) + table + keys + data
def digest(p, kind='sha1', step=lambda n: None, without=0):            # of a file, small letters. without: so many bytes at the end are left out
    h = hashlib.new(kind); left = os.path.getsize(p) - without
    with open(p, 'rb') as f:
        while left > 0 and (b := f.read(min(BLOCK, left))): h.update(b); left -= len(b); step(len(b))
    return h.hexdigest()
def short(v): return v[1:] if len(v) == 5 and v[0] == '0' else v        # "01.06" -> "1.06"
class NotRight(Exception): pass                                        # the file is not what it should be; the words are a key for the page: encrypted, cut, damaged, no_image, no_ps3
def true_names(have, wanted):
    """have: {name: bytes}, wanted: [(bytes, name)] of the whole disc. {name here: name on the disc} for files that a program which copies discs has renamed (long names cut, _ for a dot, capitals), and the names that are not there at all.
    Same folder, same length to the byte, and it begins with the same letters. The same rule stands in the Windows setup (launcher/src/sources.cpp)"""
    letters = lambda n: ''.join(c for c in n.rpartition('/')[2].lower() if c.isascii() and c.isalnum()); folder = lambda n: n.rpartition('/')[0].lower(); there = {n.lower(): n for n in have}; r = {}; gone = []; right = set()
    for n, name in wanted:
        if (h := there.get(name.lower())) is None: gone.append((n, name)); continue
        right.add(h)
        if h != name: r[h] = name                                      # large and small letters: here the game would not find it
    if not gone: return r, []
    free = {}; [free.setdefault((folder(h), n), []).append(h) for h, n in have.items() if n and h not in right]; pairs = []
    for n, name in gone:
        for h in free.get((folder(name), n), ()):
            x, y = letters(name), letters(h); k = len(os.path.commonprefix([x, y]))
            if k and k >= min(6, len(x), len(y)): pairs.append((-k, len(pairs), name, h))
    done, used = set(), set()
    for _k, _i, name, h in sorted(pairs):
        if name not in done and h not in used: done.add(name); used.add(h); r[h] = name
    return r, [name for n, name in gone if n and name not in done]      # an empty file is no loss
class Iso:
    """A disc image, ISO 9660, files in several pieces as PS3 discs have them. files: {path: [(place, bytes), ..]}. only_head: just what lies directly on the disc and in PS3_GAME"""
    def __init__(self, path, only_head=False):
        self.path, self.head, self.files, self.end, self.more = Path(path), only_head, {}, 0, None; self.f = open(path, 'rb')
        try:
            self.size = os.fstat(self.f.fileno()).st_size; v = self.raw(16 * 2048, 2048)
            if len(v) < 2048 or v[:6] != b'\1CD001': raise NotRight('no_image')
            self.wide = False; bad = None
            try: self.folder(*struct.unpack_from('<I4xI', v, 158), '', 0)
            except NotRight as e: bad = e
            for k in range(17, 32):                                    # a second list of the same files (Joliet): in an image that a program on a PC made, names of the first are cut to about 30 letters, in capitals, with one dot at most. The list that says more is taken
                w = self.raw(k * 2048, 2048)
                if len(w) < 2048 or w[1:6] != b'CD001' or w[0] == 255: break
                if w[0] != 2 or w[88:91] not in (b'%/@', b'%/C', b'%/E'): continue
                one, self.files, end, self.end, self.wide = self.files, {}, self.end, 0, True; says = lambda l: (sum(map(len, l)), sum(c.islower() for n in l for c in n))
                try: self.folder(*struct.unpack_from('<I4xI', w, 158), '', 0); ok = bad or len(self.files) >= len(one) and says(self.files) > says(one)
                except NotRight: ok = False
                if ok: bad = None
                else: self.files, self.end = one, end
                break
            if bad: raise bad
        except BaseException: self.f.close(); raise
    def close(self): self.f.close()
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def raw(self, at, n): return os.pread(self.f.fileno(), n, at)
    def folder(self, sector, size, path, deep):
        if deep > 12 or size > 64 << 20: raise NotRight('damaged')
        d = self.raw(sector * 2048, size); at = 0
        if len(d) != size: raise NotRight('cut')
        while at + 33 < size:
            n = d[at]
            if not n: at = (at // 2048 + 1) * 2048; continue
            if n < 34 or at + n > size or 33 + d[at + 32] > n: raise NotRight('damaged')
            e = d[at:at + n]; at += n; where, length = struct.unpack_from('<I4xI', e, 2); flags = e[25]; name = e[33:33 + e[32]]
            if name in (b'\0', b'\1'): continue
            name = name.decode('utf-16-be' if self.wide else 'latin1', 'replace').partition(';')[0]; name = name[:-1] if name.endswith('.') and not flags & 2 else name
            if any(c in name for c in '/\\:') or name in ('', '.', '..'): raise NotRight('damaged')
            full = path + name
            if flags & 2:
                if not self.head or full == 'PS3_GAME': self.folder(where, length, full + '/', deep + 1)
                continue
            if not full.startswith('PS3_UPDATE/'): self.end = max(self.end, where * 2048 + length)
            if full in self.files and not (self.more == full or self.files[full][-1][1] >= 0xFFFFF800): k = 2 + sum(n.startswith(full + '~') for n in self.files); self.files[f'{full}~{k}'] = [(where * 2048, length)]      # another file whose name was cut to the same: told apart, and the list of the disc says by the length which it is
            else: self.files.setdefault(full, []).append((where * 2048, length))      # the next piece of a large file
            self.more = full if flags & 0x80 else None
    def name_rightly(self, wanted):                                    # from now on find() and files have the names of the disc; what is absent is given back
        r, absent = true_names({n: self.bytes(n) for n in self.files}, wanted); self.files = {r.get(n, n): v for n, v in self.files.items()}; return absent
    def bytes(self, name): return sum(n for _a, n in self.files[name])
    def find(self, name): return next((n for n in self.files if n.lower() == name.lower()), None)
    def blocks(self, name):                                            # what is in a file, piece by piece
        for at, n in self.files[name]:
            while n:
                b = self.raw(at, min(n, BLOCK))
                if not b: raise NotRight('cut')
                yield b; at += len(b); n -= len(b)
    def read(self, name, most=BLOCK):
        r = b''
        for b in self.blocks(name):
            r += b
            if len(r) >= most: break
        return r[:most]
class Folder:                                                          # a copy of the disc as a folder, with the same words as Iso
    def __init__(self, path):
        self.path = Path(path); self.end = self.size = 0; self.files = {}; self.own = {}
        for d, sub, names in os.walk(self.path):
            r = os.path.relpath(d, self.path).replace(os.sep, '/')
            if r == '.': sub[:] = [s for s in sub if s == 'PS3_GAME']; names = [n for n in names if n == 'PS3_DISC.SFB']      # only the disc itself, not what somebody has put beside it
            for n in names: p = os.path.join(d, n); self.files[(n if r == '.' else f'{r}/{n}')] = [(0, os.path.getsize(p))]
    def close(self): pass
    def __enter__(self): return self
    def __exit__(self, *a): pass
    def name_rightly(self, wanted):                                    # nothing is renamed in the player's folder: own says how a file is called there
        r, absent = true_names({n: self.bytes(n) for n in self.files}, wanted); self.files = {r.get(n, n): v for n, v in self.files.items()}; self.own = {v: k for k, v in r.items()}; return absent
    def at(self, name): return self.path / self.own.get(name, name)
    def bytes(self, name): return self.files[name][0][1]
    def find(self, name): return next((n for n in self.files if n.lower() == name.lower()), None)
    def blocks(self, name):
        with open(self.at(name), 'rb') as f:
            while b := f.read(BLOCK): yield b
    def read(self, name, most=BLOCK):
        with open(self.at(name), 'rb') as f: return f.read(most)
def lacking(disc, game):                                               # (name, whether it is there with another size) of the first file that the game cannot do without, or None. game.DISC_NEEDED: names. game.DISC_FORMS: for a file that a copy may hold in one piece or in several, every form as ((name, bytes), ..): one of them has to be there, all of it
    for n in getattr(game, 'DISC_NEEDED', ()):
        if not disc.find(n): return n, False
    for forms in getattr(game, 'DISC_FORMS', ()):
        state = [[(n, q is not None) for n, size in form if (q := disc.find(n)) is None or disc.bytes(q) != size] for form in forms]
        if all(state): k = max(range(len(forms)), key=lambda i: sum(disc.find(n) is not None for n, _s in forms[i])); return state[k][0]      # the form of which the most is there says what is wrong
    return None
def disc_id(disc):                                                     # PS3_DISC.SFB can be read even on an encrypted disc: "BCUS-98106" stands in it
    n = disc.find('PS3_DISC.SFB'); b = disc.read(n, 0x230) if n else b''; v = b[0x220:0x230].split(b'\0')[0].decode('latin1').replace('-', '') if b[:4] == b'.SFB' and len(b) == 0x230 else ''; return v if len(v) == 9 else ''
class Package:
    """An update package: the open header says whose it is, which version it brings and which one has to be there before"""
    def __init__(self, path):
        self.at = Path(path); self.bytes = os.path.getsize(path); self.version = self.needs = ''
        with open(path, 'rb') as f: b = f.read(0x4000); f.seek(max(0, self.bytes - 32)); end = f.read(32)
        if len(b) < 0x80 or b[:4] != b'\x7fPKG' or b[6:8] != b'\0\1' or len(end) < 32: raise NotRight('no_package')
        self.should, = struct.unpack_from('>Q', b, 0x18); label = b[0x30:0x60].split(b'\0')[0].decode('latin1')
        if len(label) < 16 or label[6] != '-': raise NotRight('no_package')
        self.title, self.label, self.content, self.sum = label[7:16], label[20:], label, end[:20].hex(); x, many = struct.unpack_from('>II', b, 8)
        for _i in range(min(many, 64)):
            if x + 8 > len(b): break
            what, n = struct.unpack_from('>II', b, x); q = b[x + 8:x + 8 + n]
            if len(q) < n: break
            if what == 8 and n >= 8: self.version = f'{q[6]:02x}.{q[7]:02x}'
            elif what == 11 and n >= 2 and any(q[:2]): self.needs = f'{q[0]:02x}.{q[1]:02x}'
            x += 8 + n
    def whole(self): return self.bytes == self.should
    def right(self, step=lambda n: None): return digest(self.at, step=step, without=32) == self.sum
def system_version(path):                                              # of PS3UPDAT.PUP: "4.93"
    size = os.path.getsize(path)
    with open(path, 'rb') as f: b = f.read(0x400)
    if len(b) < 0x400 or b[:7] != b'SCEUF\0\0': raise NotRight('no_system')
    parts, head, rest = struct.unpack_from('>QQQ', b, 24)
    if size != head + rest: raise NotRight('cut' if size < head + rest else 'damaged')
    for i in range(min(parts, 29)):
        n, at = struct.unpack_from('>QQ', b, 48 + 32 * i)
        if n == 0x100 and at + 4 <= len(b): v = b[at:at + 4].decode('latin1'); return v if v[1] == '.' else ''
    return ''
def library(b, sha):
    """A library of the system software: ('same', bytes) if it is the tested one, or differs only in the number of its version, which is then put right; ('other', bytes) for another make; (None, b) if it is no decrypted library"""
    if hashlib.sha1(b).hexdigest() == sha: return 'same', b
    if len(b) < 0x1000 or b[:7] != b'\x7fELF\2\2\1' or b[16:20] != b'\xff\xa4\0\x15': return None, b
    made, high = {}, {}                                                # the version is a number like 0x493000, made by lis R, 0x49 and ori R, R, 0x3000: the one that is made most often
    for i, (w,) in enumerate(struct.iter_unpack('>I', b[:len(b) & ~3])):
        d, a, n = w >> 21 & 31, w >> 16 & 31, w & 0xFFFF
        if w >> 26 == 15 and not a: high[d] = (i * 4, n)
        elif w >> 26 == 24 and d == a and a in high and 0x30 <= high[a][1] < 0x100 and not n & 0xFFF and i * 4 - high[a][0] < 256: made.setdefault((high[a][1], n), []).append((high[a][0], i * 4))
    if not made: return 'other', b
    c = bytearray(b)
    for h, l in max(made.values(), key=len): c[h + 2:h + 4] = b'\0\x49'; c[l + 2:l + 4] = b'\x20\0'
    return ('same', bytes(c)) if hashlib.sha1(c).hexdigest() == sha else ('other', b)
def won_trophies(b):                                                   # of TROPUSR.DAT: {number: when, in millionths of a second since the year 1}
    r = {}
    if len(b) < 0x50 or b[:4] != b'\x81\x8f\x54\xad': return r
    tables, = struct.unpack_from('>I', b, 8)
    for t in range(0x30, min(0x30 + 32 * min(tables, 16), len(b) - 31), 32):
        kind, step, _u, n, at = struct.unpack_from('>IIIIQ', b, t); step += 16
        if kind != 6: continue
        if not 0x30 <= step <= 0x1000 or n > 128 or at + n * step > len(b): return {}
        for i in range(n):
            q = at + i * step; number, _k, _z, got = struct.unpack_from('>IIII', b, q + 8)
            if got == 1 and number < 128: r[number] = struct.unpack_from('>Q', b, q + 0x20)[0]
    return r
