"""Program files that are unlocked already. Three kinds need no key and no RPCS3: an ELF, a "debug" SELF (the maker's own kind, never encrypted), and what another tool has made of a locked one. Nothing here opens a locked file, and nothing looks for a key.
The same rules as in the Windows setup (launcher/src/opened.cpp). A game gives them: encrypted(version), and FRAMES = {SHA-1 of a program: the text that tools/program_frame.py made of it} (optional)"""
import hashlib, os, struct, zlib
from pathlib import Path
import ps3
MOST = 64 << 20; ELF, DEBUG, LOCKED, NONE = 'elf', 'debug', 'locked', ''
def head_of(b): return ELF if b[:4] == b'\x7fELF' else NONE if b[:4] != b'SCE\0' else DEBUG if len(b) >= 32 and b[8] & 0x80 and b[10:12] == b'\0\1' else LOCKED
def is_open(b): return head_of(b) in (ELF, DEBUG)
def open_data(g, disc, name, q):                                       # a data file (SDAT) of the disc that is unlocked already is no program: it is known by its sum
    if not hasattr(g, 'encrypted'): return False
    sums = {x[4] for v in (True, None) for x in g.encrypted(g.version_of(v)) if tuple(x[0]) == ('disc', name)}; return bool(sums) and disc.bytes(q) <= 1 << 26 and hashlib.sha1(disc.read(q, 1 << 26)).hexdigest() in sums
def pieces(e):                                                         # the lines of the first table: (kind, flags, place in the file, address, other, bytes, room, step)
    if len(e) < 64 or e[:7] != b'\x7fELF\2\2\1': return None
    at, (each, n) = struct.unpack_from('>Q', e, 32)[0], struct.unpack_from('>HH', e, 54); return [struct.unpack_from('>IIQQQQQQ', e, at + 56 * i) for i in range(n)] if each == 56 and 0 < n <= 64 and at + 56 * n <= len(e) else None
def sections(e): at, (each, n) = struct.unpack_from('>Q', e, 40)[0], struct.unpack_from('>HH', e, 58); return (at, n * 64) if at and each == 64 else (at, 0)
def whole(e): P = pieces(e); return P is not None and all(not p[5] or p[2] + p[5] <= len(e) for p in P)
def from_pieces(f):                                                    # (the ELF, whether it lies behind the head as it was), or None
    if len(f) < 0x50: return None
    head, _n, three, _i, elf, table, second, where = struct.unpack_from('>8Q', f, 16); e = bytearray(f[elf:elf + 64])
    if three != 3 or len(e) < 64 or e[:7] != b'\x7fELF\2\2\1': return None
    at, (each, n) = struct.unpack_from('>Q', e, 32)[0], struct.unpack_from('>HH', e, 54); at2, n2 = sections(e)
    if each != 56 or not 0 < n <= 64 or at > MOST or table + n * 56 > len(f) or where + n * 32 > len(f): return None
    if not second or second + n2 > len(f): n2 = 0
    def lay(to, b):
        if to + len(b) > MOST: return False
        if len(e) < to + len(b): e.extend(bytes(to + len(b) - len(e)))
        e[to:to + len(b)] = b; return True
    if not lay(at, f[table:table + n * 56]) or (P := pieces(e)) is None: return None
    as_it_was = True
    for i, p in enumerate(P):
        if not p[5]: continue
        start, k, how = struct.unpack_from('>QQI', f, where + 32 * i); b = f[start:start + k]
        if start + k > len(f) or p[5] > MOST: return None
        as_it_was = as_it_was and how != 2 and start == head + p[2]
        if how == 2:
            try: b = zlib.decompressobj().decompress(b, p[5] + 1)
            except zlib.error: return None
        if len(b) != p[5] or not lay(p[2], b): return None
    if n2 and not lay(at2, f[second:second + n2]): return None
    if not n2: e[40:48] = bytes(8); e[60:64] = bytes(4)
    return bytes(e), as_it_was
def unwrap(f):                                                         # a debug SELF becomes the ELF in it, an ELF stays. None: neither, or it is damaged
    h = head_of(f)
    if h == ELF: return f
    if h != DEBUG or len(f) > MOST: return None
    r = from_pieces(f)
    if r and not r[1]: return r[0]
    all_ = f[struct.unpack_from('>Q', f, 16)[0]:]; return all_ if whole(all_) else r[0] if r else None
def tables(t):                                                         # (head, first table, second table) of the text of program_frame.py
    r = dict(elf=b'', piece=b'', section=b'')
    for l in t.splitlines():
        k, _s, x = l.partition(' ')
        if l and l[0] != ';': r[k] += bytes.fromhex(x)
    return tuple(r.values())
def laid(e, frame):
    """What the console would have in its memory, out of the ELF e, laid into the file as RPCS3 makes it: then everything behind it can go by one sum. frame: the tables of that file; '': those of e itself. None: it is another program (patched, another version) or none"""
    have = pieces(e)
    if not have or not whole(e): return None
    if frame:
        head, first, second = tables(frame)
        if head[24:32] != e[24:32] or head[16:20] != e[16:20]: return None      # it begins at another place, or is of another kind
        at = struct.unpack_from('>Q', head, 32)[0]; want = pieces(head.ljust(at, b'\0') + first)
    else:
        head = e[:64]; at = struct.unpack_from('>Q', e, 32)[0]; first = e[at:at + 56 * len(have)]; s, n = sections(e); second = e[s:s + n]; want = have
        if not n or len(second) != n: return None
    if not want: return None
    at2 = struct.unpack_from('>Q', head, 40)[0]; end = max([at + len(first), at2 + len(second) if second else 0] + [p[2] + p[5] for p in want if p[5]]); loaded = lambda p: p[0] == 1 and p[6]
    if end > MOST or sum(map(bool, map(loaded, have))) != sum(map(bool, map(loaded, want))): return None      # something was put in, or is gone
    o = bytearray(end)
    for p in want:
        if not loaded(p):
            if not frame: o[p[2]:p[2] + p[5]] = e[p[2]:p[2] + p[5]]
            continue
        h = next((x for x in have if loaded(x) and x[3] == p[3] and x[6] == p[6]), None)
        if h is None or any(e[h[2] + p[5]:h[2] + h[5]]): return None   # what the file does not bring the console fills with zeros
        n = min(p[5], h[5]); o[p[2]:p[2] + n] = e[h[2]:h[2] + n]
    o[:64] = head; o[at:at + len(first)] = first
    if second: o[at2:at2 + len(second)] = second
    return bytes(o)
# ---- a file of the player against a line of game.encrypted: (from, the name for RPCS3, the name it gives, where to, SHA-1 of the right one, kind)
YES, OTHER, CHANGED, GONE = 'yes', 'other', 'changed', 'gone'          # OTHER: a library of a system software that was not tested. LOCKED: RPCS3 has to unlock it
def ready(g, x, b):                                                    # (YES | OTHER, the right bytes), or (LOCKED | CHANGED, b)
    sha, kind = x[4], x[5]; right = lambda t: hashlib.sha1(t).hexdigest() == sha; h = head_of(b)
    if right(b): return YES, b
    if h not in (ELF, DEBUG): return LOCKED, b
    e = unwrap(b)
    if e is None: return CHANGED, b
    if kind == 'library': k, t = ps3.library(e, sha); return {'same': YES, 'other': OTHER}.get(k, CHANGED), t
    if right(e): return YES, e
    for f in ('', getattr(g, 'FRAMES', {}).get(sha)):
        if f is not None and (t := laid(e, f)) and right(t): return YES, t
    return CHANGED, b
SEEN = {}
def at(g, x, p):                                                       # the same for a file on the drive: only the word. The page asks after every press
    try:
        s = os.stat(p); k = (str(p), s.st_size, s.st_mtime_ns, x[4])
        if k not in SEEN:
            with open(p, 'rb') as f: b = f.read(32); b += f.read() if s.st_size <= MOST and b[:4] not in (b'NPD\0', b'SCE\0') or is_open(b) and s.st_size <= MOST else b''
            SEEN[k] = CHANGED if is_open(b) and s.st_size > MOST else ready(g, x, b)[0] if len(b) == s.st_size else LOCKED
        return SEEN[k]
    except OSError: return GONE
def all_of(g):                                                         # every file that some version of the game needs unlocked, each once
    r = {}
    if hasattr(g, 'encrypted'): [r.setdefault(x[4], x) for v in g.EBOOT for x in g.encrypted(v) if x[0][0] != 'extra']
    return list(r.values())
def inside(g, where, read):                                            # of the disc or of the update. read(name, most): bytes, or None. ({SHA-1 of what is open}, the line of the first one that was changed)
    r = set()
    for x in all_of(g):
        if x[0][0] != where: continue
        b = read(x[0][1], 32)
        if b is None or not is_open(b) and b[:4] in (b'NPD\0', b'SCE\0', b''): continue
        b = read(x[0][1], MOST); s = CHANGED if b is None else ready(g, x, b)[0]      # None: longer than any program of the console
        if s == CHANGED: return r, x
        if s == YES: r.add(x[4])
    return r, None
def place(g, disc, name):                                              # where a file of the disc lies: as ps3.instead says, and in the second place too when that one is unlocked already and right, and the first is not. None: nowhere
    q = ps3.instead(disc, g, name); size_, other = getattr(g, 'INSTEAD', {}).get(name, (0, '')); first, o = disc.find(name), disc.find(other) if other else None
    if not o or first and disc.bytes(first) == size_ and not is_open(disc.read(first, 32)): return q
    good = lambda n: n and is_open(disc.read(n, 32)) and disc.bytes(n) <= MOST and any(ready(g, x, b)[0] == YES for b in [disc.read(n, MOST)] for x in all_of(g) if x[0] == ('disc', name)); return first if good(first) else o if good(o) else q
def names(g):                                                          # {name in small letters: the lines}: as RPCS3 calls them, as we do, and as on the disc
    r = {}
    for x in all_of(g):
        for n in {x[1].lower(), x[2].lower(), x[3].rpartition('/')[2].lower()}: r.setdefault(n, []).append(x)
    return r
