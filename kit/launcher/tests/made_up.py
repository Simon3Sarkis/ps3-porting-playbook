"""Made-up copies of the game for the tests of the setup's first page: right in name, length and head, and empty inside. Nothing of the game is in them.   python tests/made_up.py EMPTY_FOLDER [CASE ...]
Used by page_test.py; every case is one function that fills one folder."""
import ctypes, hashlib, msvcrt, struct, sys
from pathlib import Path
ID = 'BCUS98106'; STEPS = {'01.01': 87218192, '01.02': 16464752, '01.04': 24379904, '01.05': 17679360, '01.06': 19434944}
SOME = {'PS3_GAME/USRDIR/EBOOT.BIN': 16309120, 'PS3_GAME/USRDIR/audio/globals/weapons.bnk': 9869579, 'PS3_GAME/USRDIR/audio/globals/global.bnk': 3053440, 'PS3_GAME/USRDIR/tmxconfig.sdat': 22080, 'PS3_GAME/TROPDIR/NPWR00295_00/TROPHY.TRP': 4793392}
def far(p): s = str(Path(p).absolute()); return s if s.startswith('\\\\') else '\\\\?\\' + s
def put(p, data=b'', size=None):                                      # size: so long, but it takes no room on the drive
    import os; os.makedirs(far(Path(p).parent), exist_ok=True)
    with open(far(p), 'wb') as f:
        f.write(data)
        if size: f.flush(); n = ctypes.c_ulong(); ctypes.windll.kernel32.DeviceIoControl(ctypes.c_void_p(msvcrt.get_osfhandle(f.fileno())), 0x900C4, None, 0, None, 0, ctypes.byref(n), None); f.seek(size - 1); f.write(b'\0')      # truncate() would write all the zeros
def sfo(**v):
    keys = data = table = b''
    for k, x in sorted(v.items()): b = x.encode() + b'\0'; table += struct.pack('<HHIII', len(keys), 0x204, len(b), len(b), len(data)); keys += k.encode() + b'\0'; data += b
    return struct.pack('<4sIIII', b'\0PSF', 0x101, 20 + len(table), 20 + len(table) + len(keys), len(v)) + table + keys + data
def picture():                                                        # an ICON0.PNG of our own: 320 x 176
    import zlib; row = lambda y: b'\0' + b''.join(bytes((200 - y // 2, 60 + (x // 40 + y // 44) % 2 * 40, 30)) for x in range(320)); part = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', 320, 176, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(b''.join(map(row, range(176))))) + part(b'IEND', b'')
def game(d, title='Twisted Metal', id=ID, leave=(), inside=None):           # inside: path -> bytes, in the place of the empty files
    d = Path(d); put(d / 'PS3_DISC.SFB', (b'.SFB' + bytes(0x21c) + f'{id[:4]}-{id[4:]}'.encode()).ljust(0x600, b'\0')); put(d / 'PS3_GAME/PARAM.SFO', sfo(TITLE=title, TITLE_ID=id, APP_VER='01.00', CATEGORY='DG')); put(d / 'PS3_GAME/ICON0.PNG', picture())
    for f, n in SOME.items():
        if f not in leave and f not in (inside or {}): put(d / f, b'SCE\0' if f.endswith('EBOOT.BIN') else b'', n)
    for f, b in (inside or {}).items(): put(d / f, b)
def image(p, title='Twisted Metal', id=ID, encrypted=False, cut=0, films=0, inside=None):   # an ISO 9660 image with the same files
    files = {'PS3_DISC.SFB': ((b'.SFB' + bytes(0x21c) + f'{id[:4]}-{id[4:]}'.encode()).ljust(0x600, b'\0'), 0), 'PS3_GAME/PARAM.SFO': (sfo(TITLE=title, TITLE_ID=id, CATEGORY='DG') if not encrypted else bytes(range(7, 207)), 0), 'PS3_GAME/ICON0.PNG': (picture(), 0)}; files.update({f: (b'SCE\0' if f.endswith('EBOOT.BIN') and not encrypted else b'\x5a\x91\x07\x33', n) for f, n in SOME.items()})
    files.update({f: (b, 0) for f, b in (inside or {}).items()})
    files.update({f'PS3_GAME/USRDIR/movies/film_{i}.pam': (b'', 1 << 30) for i in range(films)}); tree = {}      # films: so many files of 1 GB, for pictures that show the space a real disc needs; they take no room
    for f, x in files.items():
        t = tree; *up, name = f.split('/')
        for u in up: t = t.setdefault(u, {})
        t[name] = x
    parts, count = [], 20; both = lambda f, v: struct.pack('<' + f, v) + struct.pack('>' + f, v)
    def entry(name, at, size, flags): e = b'\0' + both('I', at) + both('I', size) + bytes(7) + bytes([flags, 0, 0]) + both('H', 1) + bytes([len(name)]) + name; e += b'\0' * (len(e) % 2 == 0); return bytes([len(e) + 1]) + e
    def add(data, n): nonlocal count; at = count; parts.append((at, data)); count += max(1, -(-max(n, len(data)) // 2048)); return at
    def folder(t):
        nonlocal count; here = count; count += 1; v = [entry(b'\0', 0, 2048, 2), entry(b'\1', 0, 2048, 2)]      # the lists stand before the files, as on a real disc
        for name, x in sorted(t.items()):
            if isinstance(x, dict): at, n = folder(x); v.append(entry(name.encode(), at, n, 2))
            else: n = max(x[1], len(x[0])); v.append(entry((name + ';1').encode(), add(x[0], n), n, 0))
        parts.append((here, b''.join(v).ljust(2048, b'\0'))); return here, 2048
    at, n = folder(tree); head = bytearray(2048); head[:7] = b'\1CD001\1'; root = entry(b'\0', at, n, 2); head[156:156 + len(root)] = root; put(p, b'', count * 2048 - cut)
    with open(far(p), 'r+b') as f:
        for at, x in parts + [(16, bytes(head)), (17, b'\xffCD001\1')]:
            if at * 2048 + len(x) <= count * 2048 - cut: f.seek(at * 2048); f.write(x)
def installed(d, version='01.06', leave=()):
    put(d / 'PARAM.SFO', sfo(TITLE='Twisted Metal', TITLE_ID=ID, APP_VER=version, CATEGORY='GD'))
    for f, n in (('USRDIR/EBOOT.BIN', 16375792), ('USRDIR/globals/globals.psarc', 18315335)):
        if f not in leave: put(d / f, b'', n)
def package(d, version, id=ID, name=None, needs='', cut=0, wrong_sum=False, body=b'made up'):      # the open header as the real ones have it, and their checksum at the end
    v = lambda x: bytes.fromhex(x.replace('.', '')); meta = [(1, bytes(4)), (2, struct.pack('>I', 4)), (8, b'\2\2\x40\0\1\0' + v(version))] + ([(11, v(needs) + bytes(6))] if needs else []); m = b''.join(struct.pack('>II', t, len(x)) + x for t, x in meta)
    data = 0xC0 + len(m); whole = data + len(body) + 32; h = struct.pack('>4sHHIIIIQQQ', b'\x7fPKG', 0x8000, 1, 0xC0, len(meta), len(m), 1, whole, data, len(body)) + f'UP9000-{id}_00-TWISTEDMETAL{version.replace(".", "")}'.encode().ljust(48, b'\0'); b = h.ljust(0xC0, b'\0') + m + body; s = hashlib.sha1(b).digest(); b += (bytes(20) if wrong_sum else s) + bytes(12)
    put(d / (name or f'UP9000-{id}_00-TWISTEDMETAL{version.replace(".", "")}-A{version.replace(".", "")}-V0101-PE.pkg'), b[:len(b) - cut])
def packages(d, *versions, **more):
    before = ''
    for v in versions or STEPS: package(d, v, needs=before, **more); before = v
def rpcs3(d, firmware='04.9200', games=''):
    put(d / 'rpcs3.exe', b'MZ made up, RPCS3_CONFIG_DIR'); put(d / 'config/games.yml', games.encode('utf8'))
    if firmware:
        for f in ('libsre.sprx', 'libspurs_jq.sprx'): put(d / 'dev_flash/sys/external' / f, b'x')
        put(d / 'dev_flash/vsh/etc/version.txt', f'release:{firmware}:\n'.encode())
RPCS3_7Z = 'rpcs3-v0.0.44-20783-127867be_win64_msvc.7z'
def archive7(p, size=36659823, cut=0): put(p, b"7z\xbc\xaf'\x1c\0\4" + bytes(4) + struct.pack('<QQ', size - 32 - 1000, 1000) + bytes(4), size - cut)      # only its head is right: where the end should be
def system(p, version='4.93', cut=0):                                 # Sony's file: the open head, and the version as text
    text = f'{version}\n'.encode(); size = 206197916; put(p, struct.pack('>8sQQQQQ', b'SCEUF\0\0\0', 1, 0x10b94, 2, 656, size - 656) + struct.pack('>QQQQ', 0x100, 0x290, len(text), 0) + struct.pack('>QQQQ', 0x300, 0x2A0, size - 0x2A0, 0) + bytes(0x290 - 112) + text, size - cut)
# ---- the cases: what the player may have
def all_folder(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID); rpcs3(d / 'RPCS3')
def iso_packages(d): image(d / 'Twisted Metal (USA).iso'); packages(d / 'Update'); rpcs3(d / 'RPCS3')
def no_update(d): game(d / 'Twisted Metal'); rpcs3(d / 'RPCS3')
def firmware_493(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID); rpcs3(d / 'RPCS3', '04.9300')
def firmware_other(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID); rpcs3(d / 'RPCS3', '04.9500')
def old_update(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID, '01.04'); rpcs3(d / 'RPCS3')
def old_and_packages(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID, '01.04'); packages(d / 'Update'); rpcs3(d / 'RPCS3')
def unknown_update(d): game(d / 'Twisted Metal'); installed(d / 'RPCS3/dev_hdd0/game' / ID, '01.07'); rpcs3(d / 'RPCS3')
def half_update(d): game(d / 'Twisted Metal'); packages(d / 'Update', '01.01', '01.04', '01.06'); rpcs3(d / 'RPCS3')
def cut_package(d): game(d / 'Twisted Metal'); packages(d / 'Update'); package(d / 'Update', '01.05', needs='01.04', body=bytes(20 << 20), cut=9 << 20); rpcs3(d / 'RPCS3')
def leftover(d): game(d / 'Twisted Metal'); packages(d / 'Update', '01.01', '01.02', '01.05', '01.06'); put(d / 'Update/UP9000-BCUS98106_00-TWISTEDMETAL0104-A0104-V0100-PE.pkg', b'\x7fPKG' + bytes(56)); rpcs3(d / 'RPCS3')      # a download that broke off at once
def plain_beside(d): game(d / 'Twisted Metal'); packages(d / 'Update'); rpcs3(d / 'tools/more/RPCS3')      # finder_test puts a folder with decrypted files nearer than RPCS3
def other_package(d): game(d / 'Twisted Metal'); package(d, '01.28', id='BCES00081', name='EP9000-BCES00081_00-SOMEOTHERGAME001-A0128-V0100-PE.pkg'); rpcs3(d / 'RPCS3')
def two_copies(d): game(d / 'Twisted Metal'); image(d / 'Twisted Metal (USA).iso'); installed(d / ID); rpcs3(d / 'RPCS3')
def encrypted(d): image(d / 'Twisted Metal (USA).iso', encrypted=True); packages(d); rpcs3(d / 'RPCS3')
def encrypted_folder(d): game(d / 'Twisted Metal', leave=('PS3_GAME/USRDIR/EBOOT.BIN',)); put(d / 'Twisted Metal/PS3_GAME/USRDIR/EBOOT.BIN', b'\x5a\x11\x90\x3c', SOME['PS3_GAME/USRDIR/EBOOT.BIN']); packages(d); rpcs3(d / 'RPCS3')      # taken out of an encrypted image: names and lengths are right
def split(d): put(d / 'BCUS98106.iso.0', b'', 4 << 20); put(d / 'BCUS98106.iso.1', b'', 1 << 20); packages(d); rpcs3(d / 'RPCS3')
def split_66600(d): put(d / 'Twisted Metal.66600', b'', 4 << 20); put(d / 'Twisted Metal.66601', b'', 1 << 20); packages(d); rpcs3(d / 'RPCS3')
def archive(d): put(d / 'Twisted.Metal.USA.PS3.7z', b"7z\xbc\xaf'\x1c"); put(d / 'holiday.zip', b'PK'); packages(d); rpcs3(d / 'RPCS3')
def edition(d): game(d / 'Twisted Metal Europe', id='BCES01010'); game(d / 'Other Game', 'Other Game', 'BCUS98119'); packages(d); rpcs3(d / 'RPCS3')
def other_games(d): game(d / 'Other Game', 'Other Game', 'BCUS98119'); image(d / 'Third Game.iso', 'Third Game', 'BCES00081'); put(d / 'windows.iso', b'', 1 << 20); rpcs3(d / 'RPCS3')
def incomplete(d): game(d / 'Twisted Metal', leave=('PS3_GAME/USRDIR/audio/globals/weapons.bnk',)); installed(d / ID); rpcs3(d / 'RPCS3')
def broken_and_edition(d): game(d / 'Twisted Metal', leave=('PS3_GAME/USRDIR/audio/globals/weapons.bnk',)); game(d / 'A Europe', id='BCES01010'); image(d / 'B Twisted Metal.iso', encrypted=True); installed(d / ID); rpcs3(d / 'RPCS3')      # the one that is nearly right has the most to say
def cut_image(d): image(d / 'Twisted Metal (USA).iso', cut=2 << 20); installed(d / ID); rpcs3(d / 'RPCS3')
def better_copy(d): game(d / 'Twisted Metal', leave=('PS3_GAME/USRDIR/EBOOT.BIN',)); image(d / 'more/deeper/Twisted Metal.iso'); game(d / 'EU', id='BCES01010'); installed(d / ID); rpcs3(d / 'RPCS3')
def no_firmware(d): game(d / 'Twisted Metal'); installed(d / ID); rpcs3(d / 'RPCS3', None)
def as_downloaded(d): image(d / 'Twisted Metal (USA).iso'); packages(d / 'Update'); archive7(d / RPCS3_7Z); system(d / 'PS3UPDAT.PUP')      # everything as it comes, nothing unpacked
def in_one_heap(d): image(d / 'Twisted Metal (USA).iso'); packages(d); archive7(d / RPCS3_7Z); system(d / 'PS3UPDAT.PUP')
def bare_and_system(d): game(d / 'Twisted Metal'); rpcs3(d / 'RPCS3', None); installed(d / 'RPCS3/dev_hdd0/game' / ID); system(d / 'more/PS3UPDAT.PUP')
def archive_alone(d): game(d / 'Twisted Metal'); archive7(d / RPCS3_7Z)
def system_alone(d): game(d / 'Twisted Metal'); system(d / 'PS3UPDAT.PUP')
def half_archive(d): game(d / 'Twisted Metal'); archive7(d / RPCS3_7Z, cut=20 << 20); system(d / 'PS3UPDAT.PUP')
def half_system(d): game(d / 'Twisted Metal'); archive7(d / RPCS3_7Z); system(d / 'PS3UPDAT.PUP', cut=100 << 20)
def old_system(d): game(d / 'Twisted Metal'); archive7(d / RPCS3_7Z); system(d / 'PS3UPDAT.PUP', '4.89')
def untested_and_system(d): game(d / 'Twisted Metal'); rpcs3(d / 'RPCS3', '04.8900'); system(d / 'PS3UPDAT.PUP')
def zipped_rpcs3(d): game(d / 'Twisted Metal'); put(d / 'rpcs3-windows.zip', b'PK'); system(d / 'PS3UPDAT.PUP')
def store_installed(d, id='NPUA80535', title='Twisted Metal', category='HG'): put(d / 'PARAM.SFO', sfo(TITLE=title, TITLE_ID=id, APP_VER='01.00', CATEGORY=category)); put(d / 'USRDIR/EBOOT.BIN', b'SCE\0', 9 << 20)      # as RPCS3 installs a game of the PlayStation Store
def store_folder(d): store_installed(d / 'NPUA80535'); rpcs3(d / 'RPCS3')
def store_in_rpcs3(d): rpcs3(d / 'RPCS3'); g = d / 'RPCS3/dev_hdd0/game'; store_installed(g / 'NPUA80535'); store_installed(g / 'NPUA80001', 'NPUA80001', 'Another Game'); store_installed(g / 'BCES01010', 'BCES01010', category='GD')
def store_and_disc(d): game(d / 'Twisted Metal'); store_in_rpcs3(d)
def store_edition(d): package(d, '01.00', id='NPUA80535', name='UP9000-NPUA80535_00-TWISTEDMETAL0001.pkg'); rpcs3(d / 'RPCS3')
def bare_known(d): rpcs3(d / 'RPCS3', None); game(d / 'Twisted Metal')
def only_game(d): game(d / 'Twisted Metal')
def no_rpcs3(d): game(d / 'Twisted Metal'); packages(d)
def letters(d): game(d / 'Игры/ツイステッド メタル/Größe 1'); packages(d / 'Обновление'); rpcs3(d / 'エミュレータ')
def deep(d): image(d / 'a/b/c/d/e/f/Twisted Metal.iso'); packages(d / 'x/1'); rpcs3(d / 'a/RPCS3')
def known(d): rpcs3(d / 'RPCS3', games=f'BCES00081: X:/no/\n{ID}: {(d / "elsewhere/TM").as_posix()}/\n'); game(d / 'elsewhere/TM'); installed(d / 'RPCS3/dev_hdd0/game' / ID); put(d / 'empty/read me.txt', b'x')
def packages_beside(d): game(d); packages(d); put(d / 'PARAM.SFO', sfo(TITLE='Twisted Metal', TITLE_ID=ID, APP_VER='01.00', CATEGORY='DG')); put(d / 'USRDIR/x'); rpcs3(d / 'RPCS3')      # packages beside PS3_GAME, and an old PARAM.SFO there too
def empty(d): put(d / 'read me.txt', b'x')
CASES = {k: v for k, v in list(globals().items()) if callable(v) and getattr(v, '__code__', None) and v.__code__.co_varnames[:v.__code__.co_argcount] == ('d',)}
if __name__ == '__main__':
    root = Path(sys.argv[1]).resolve(); sys.stdout.reconfigure(encoding='utf8')
    for c in sys.argv[2:] or CASES: CASES[c](root / c); print(c)
