"""The desktop's own window for choosing a file or a folder: xdg-desktop-portal, else kdialog, else zenity. choose() blocks (call it on a thread) and gives back a Path, None = the player has closed it; Missing = there is no such window here, and the setup's own page does it.
The portal is spoken to over the session bus directly (its answer comes as a signal to the one who asked, so a helper program that has ended would not hear it)."""
import os, shutil, socket, struct, subprocess, time, urllib.parse
from pathlib import Path
import desk
class Missing(Exception): pass
def there(): return not desk.gaming_mode() and not os.environ.get('PORT_NO_PICKER') and bool(os.environ.get('WAYLAND_DISPLAY') or os.environ.get('DISPLAY'))      # with a controller on a television nobody can use it
# ---- as much of D-Bus as this needs (little endian, no introspection)
def pad(b, n): return b + bytes(-len(b) % n)
def text(s): s = s.encode(); return struct.pack('<I', len(s)) + s + b'\0'
def sign(s): return bytes([len(s)]) + s.encode() + b'\0'
def variant(b, sig, value):                                            # b so far -> b with the variant
    b += sign(sig)
    if sig == 'b': return pad(b, 4) + struct.pack('<I', value)
    if sig in 'so': return pad(b, 4) + text(value)
    if sig == 'ay': b = pad(b, 4); return b + struct.pack('<I', len(value)) + value
    if sig == 'a(sa(us))':
        b = pad(b, 4); at = len(b); b = pad(b + bytes(4), 8); from_ = len(b)
        for name, globs in value:
            b = pad(pad(b, 8) + text(name), 4); q = len(b); b = pad(b + bytes(4), 8); f = len(b)
            for g in globs: b = pad(b, 8) + struct.pack('<I', 0) + text(g)
            b = b[:q] + struct.pack('<I', len(b) - f) + b[q + 4:]
        return b[:at] + struct.pack('<I', len(b) - from_) + b[at + 4:]
    raise ValueError(sig)
def dictionary(b, d):                                                  # a{sv}
    b = pad(b, 4); at = len(b); b = pad(b + bytes(4), 8); from_ = len(b)
    for k, (sig, v) in d.items(): b = variant(pad(b, 8) + text(k), sig, v)
    return b[:at] + struct.pack('<I', len(b) - from_) + b[at + 4:]
class Read:                                                            # values out of a message
    def __init__(self, b, at=0): self.b, self.at = b, at
    def align(self, n): self.at += -self.at % n
    def u32(self): self.align(4); self.at += 4; return struct.unpack_from('<I', self.b, self.at - 4)[0]
    def text(self): n = self.u32(); self.at += n + 1; return self.b[self.at - n - 1:self.at - 1].decode('utf8', 'replace')
    def sign(self): n = self.b[self.at]; self.at += n + 2; return self.b[self.at - n - 1:self.at - 1].decode()
    def value(self, s):
        """the first type of signature s -> (value, rest of s)"""
        c = s[0]; F = dict(y=(1, 'B'), n=(2, 'h'), q=(2, 'H'), i=(4, 'i'), u=(4, 'I'), b=(4, 'I'), h=(4, 'I'), x=(8, 'q'), t=(8, 'Q'), d=(8, 'd'))
        if c in F: n, f = F[c]; self.align(n); self.at += n; return struct.unpack_from('<' + f, self.b, self.at - n)[0], s[1:]
        if c in 'so': return self.text(), s[1:]
        if c == 'g': return self.sign(), s[1:]
        if c == 'v': return self.value(self.sign())[0], s[1:]
        if c in '({':
            self.align(8); s = s[1:]; r = []
            while s[0] not in ')}': v, s = self.value(s); r.append(v)
            return tuple(r), s[1:]
        if c == 'a':
            n = self.u32(); self.align(8 if s[1] in '({xtd' else 4 if s[1] in 'aiubsoh' else 2 if s[1] in 'nq' else 1); end = self.at + n; r = []; rest = skip(s[1:])
            while self.at < end: r.append(self.value(s[1:])[0])
            self.at = end; return (dict(r) if s[1] == '{' else r), rest
        raise ValueError(s)
def skip(s):                                                           # what follows the first type
    if s[0] == 'a': return skip(s[1:])
    if s[0] not in '({': return s[1:]
    n = 0
    for i, c in enumerate(s):
        n += (c in '({') - (c in ')}')
        if not n: return s[i + 1:]
class Bus:
    def __init__(self):
        a = next((x for x in os.environ.get('DBUS_SESSION_BUS_ADDRESS', '').split(';') if x.startswith('unix:')), '') or (f'unix:path=/run/user/{os.getuid()}/bus' if Path(f'/run/user/{os.getuid()}/bus').exists() else ''); k = dict(x.split('=', 1) for x in a[5:].split(',') if '=' in x); at = urllib.parse.unquote(k['path']) if 'path' in k else '\0' + urllib.parse.unquote(k['abstract']) if 'abstract' in k else ''
        if not at: raise Missing('no session bus')
        self.s = socket.socket(socket.AF_UNIX); self.s.settimeout(10); self.s.connect(at); self.s.sendall(b'\0AUTH EXTERNAL ' + str(os.getuid()).encode().hex().encode() + b'\r\n'); line = b''
        while not line.endswith(b'\r\n'):
            c = self.s.recv(1)
            if not c: raise Missing('the bus hung up')
            line += c
        if not line.startswith(b'OK'): raise Missing('the bus refuses')
        self.s.sendall(b'BEGIN\r\n'); self.n = 0; self.name = self.call('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'Hello')[0]
    def send(self, to, path, face, member, sig='', body=b''):
        self.n += 1; b = b''
        for code, s, v in ((1, 'o', path), (2, 's', face), (3, 's', member), (6, 's', to), *(((8, 'g', sig),) if sig else ())): b = pad(b, 8) + bytes([code]) + sign(s); b = pad(b, 4) + text(v) if s != 'g' else b + sign(v)
        self.s.sendall(pad(struct.pack('<BBBBIII', 108, 1, 0, 1, len(body), self.n, len(b)) + b, 8) + body); return self.n
    def take(self, n):
        b = b''
        while len(b) < n:
            c = self.s.recv(n - len(b))
            if not c: raise Missing('the bus hung up')
            b += c
        return b
    def next(self):                                                    # -> (kind, fields, values)
        h = self.take(16)
        if h[0] != 108: raise Missing('a bus of the other byte order')
        body, _n, f = struct.unpack_from('<III', h, 4); b = h + self.take(f + -f % 8); r = Read(b, 12); F = dict(r.value('a(yv)')[0]); data = Read(self.take(body)); s = F.get(8, ''); v = []
        while s: x, s = data.value(s); v.append(x)
        return h[1], F, v
    def call(self, *a, **k):
        n = self.send(*a, **k)
        while True:
            kind, F, v = self.next()
            if kind in (2, 3) and F.get(5) == n:
                if kind == 3: raise Missing(F.get(4, 'refused'))
                return v
def portal(title, folder, at, kinds):
    b = Bus()
    try:
        token = f'setup{os.getpid()}_{time.monotonic_ns()}'; path = f'/org/freedesktop/portal/desktop/request/{b.name[1:].replace(".", "_")}/{token}'; b.call('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'AddMatch', 's', text("type='signal',interface='org.freedesktop.portal.Request',member='Response'"))
        d = dict(handle_token=('s', token), modal=('b', 1)); folder and d.update(directory=('b', 1)); at and d.update(current_folder=('ay', os.fsencode(at) + b'\0'))
        if kinds: d['filters'] = ('a(sa(us))', [(kinds, [''.join(f'[{c}{c.upper()}]' if c.isalpha() else c for c in g) for g in kinds.split()])])
        got = b.call('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.FileChooser', 'OpenFile', 'ssa{sv}', dictionary(pad(text(''), 4) + text(title), d)); b.s.settimeout(None)
        while True:
            kind, F, v = b.next()
            if kind == 4 and F.get(3) == 'Response' and F.get(1) in (path, *got):
                if v[0] == 1: return None
                u = v[1].get('uris') if v[0] == 0 else None
                if not u or not u[0].startswith('file://'): raise Missing('no answer')
                return Path(urllib.parse.unquote(u[0][7:]))
    finally: b.s.close()
def program(title, folder, at, kinds):
    at = str(at or desk.HOME).rstrip('/') + '/'
    for c in (['kdialog', '--title', title, *(['--getexistingdirectory', at] if folder else ['--getopenfilename', at, *([f'{kinds} {kinds.upper()}|{kinds}'] if kinds else [])])], ['zenity', '--file-selection', f'--title={title}', f'--filename={at}', *(['--directory'] if folder else []), *([f'--file-filter={kinds} | {kinds} {kinds.upper()}'] if kinds and not folder else [])]):
        if not shutil.which(c[0], path=os.environ.get('PATH')): continue
        r = subprocess.run(c, capture_output=True, text=True, env=desk.outside()); p = r.stdout.strip('\n')
        if r.returncode == 0 and p.startswith('/'): return Path(p)
        if r.returncode == 1: return None                              # closed by the player
    raise Missing('none')
def choose(title, folder=False, at=None, kinds=''):                    # kinds: "*.iso"
    for f in (portal, program):
        try: return f(title, folder, at, kinds)
        except (Missing, OSError, ValueError, KeyError, IndexError, struct.error): continue
    raise Missing('none')
