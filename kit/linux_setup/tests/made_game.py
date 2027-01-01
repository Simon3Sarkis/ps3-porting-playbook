"""A made-up game for the tests of the whole setup: its description (as game.py), a made-up RPCS3, small sources for the real compiler, and the player's files. Nothing of a real game"""
import base64, hashlib, os, sys, zlib
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path[:0] = [str(H.parent / 'engine'), str(H)]
import made_up as M
sha = lambda b: hashlib.sha1(b).hexdigest(); lock = lambda b: b'SCE\0' + bytes(x ^ 0x33 for x in b)
PLAIN = {'1.00': b'program of the disc ' * 50, '1.02': b'program of the update ' * 50, 'cfg': b'settings ' * 30, 'lib': b'a library ' * 60, 'x': b'program for the maps ' * 51}
class G:
    TITLE, TITLE_ID, PROGRAM, FOLDER, CODE, VERSION, EDITION, SOUNDS_LIKE = 'Made Up', 'ABCD12345', 'made-up', 'MadeUp', 'code.so', '1.0.0', 'Made Up', ('madeup',); SAMPLE = (('PS3_GAME/USRDIR/EBOOT.BIN', len(lock(PLAIN['1.00']))),); SYSTEMS, SYSTEMS_TEXT = ('4.93',), '4.93'; UPDATE = '1.02'; UPDATE_SAMPLE = (('USRDIR/EBOOT.BIN', len(lock(PLAIN['1.02']))),); PACKAGES = (('01.01', 0, ''), ('01.02', 0, ''))
    WHAT_TO_BRING = UPDATE_HELP = staticmethod(lambda: ''); DISC_FILES, DISC_BYTES = 14, 5_000_000; EBOOT = {v: sha(PLAIN[v]) for v in ('1.00', '1.02', 'x')}; CHANGES = {'1.00': 'a.txt', '1.02': 'b.txt', 'x': 'b.txt'}; FLAGS = '-O1 -fPIC -nostdinc -fvisibility=hidden'.split(); GROUPS = (('g', 'generated/*.cpp', []), ('s', 'code/module.cpp', [])); INCLUDES = ('{clang}', 'include', 'code'); LINK = '-shared --build-id=sha1 -soname code.so --strip-all'.split()
    PROFILE = staticmethod(lambda v: None); LEAST_FILES, LEAST_BYTES, MARK = 6, 500, b'the mark'; KEEP = ('exe',); SECONDS = dict(rpcs3=1, update=1, decrypt=1, translate=1, compile=2, disc=2, finish=1, shaders=1); WORK_ROOM = 10_000_000; version_of = staticmethod(lambda u: '1.02' if u else '1.00')
    @staticmethod
    def encrypted(v): return [(('extra', 'P.elf'), '', '', 'exe/vx/EBOOT.elf', sha(PLAIN['x']), 'data') if v == 'x' else (('update', 'USRDIR/EBOOT.BIN') if v == '1.02' else ('disc', 'PS3_GAME/USRDIR/EBOOT.BIN'), 'EBOOT.BIN', 'EBOOT.elf', f'exe/v{v}/EBOOT.elf', sha(PLAIN[v]), 'program'), (('disc', 'PS3_GAME/USRDIR/cfg.sdat'), 'cfg.sdat', 'cfg.sdat.unedat', 'exe/cfg', sha(PLAIN['cfg']), 'program'), (('system', 'sys/external/libsre.sprx'), 'libsre.sprx', 'libsre.prx', 'exe/fw/libsre.prx', sha(PLAIN['lib']), 'library')]
    @staticmethod
    def rounds(v): return [[['{py}', 'tools/scan/make.py', f'exe/v{v}/EBOOT.elf', G.CHANGES[v]]]]
class G2(G): TITLE, TITLE_ID, PROGRAM, FOLDER, EDITION = 'Other One', 'EFGH12345', 'other-one', 'OtherOne', 'Other One'      # another game with the same setup
FAKE = r'''#!/usr/bin/env python3
import os, sys, struct
from pathlib import Path
a = sys.argv[1:]; own = Path(os.environ['HOME']); c = own / 'rpcs3'; assert own.name == 'own' and os.environ['XDG_CONFIG_HOME'] == str(own) and 'APPDIR' not in os.environ
print('RPCS3 v0.0.44-20783-made up')
if a[0] == '--decrypt':
    for f in a[1:]: b = Path(f).read_bytes(); out = {'EBOOT.BIN': 'EBOOT.elf', 'cfg.sdat': 'cfg.sdat.unedat', 'libsre.sprx': 'libsre.prx'}[f]; b[:4] == b'SCE\0' and Path(out).write_bytes(bytes(x ^ 0x33 for x in b[4:]))
elif '--installfw' in a:
    if (own.parent / 'too_old').exists(): print('Cannot perform installation in headless mode!'); sys.exit(134)
    assert Path(a[-1]).read_bytes()[:5] == b'SCEUF'; d = c / 'dev_flash'; (d / 'sys/external').mkdir(parents=True); (d / 'vsh/etc').mkdir(parents=True); (d / 'vsh/etc/version.txt').write_text('release:04.9300:\n')
    for n in ('libsre', 'libspurs_jq'): (d / f'sys/external/{n}.sprx').write_bytes(b'SCE\0' + bytes(x ^ 0x33 for x in b'a library ' * 60))
else:
    p = Path('disc/PS3_GAME/PKGDIR/PKG00/INSTALL.PKG').read_bytes()
    if b'MAPS' in p[:99]: g = c / 'dev_hdd0/game/ABCD12345/USRDIR'; g.mkdir(parents=True, exist_ok=True); b'bad' in p or (g / f'map{p[0x5F - 0x0C:][:1].decode()}.bin').write_bytes(p); sys.exit(0)
    at = p.index(b'ABCD12345'); x = 0xC0 + 8; v = f'{p[x + 6]:02x}.{p[x + 7]:02x}'; g = c / 'dev_hdd0/game/ABCD12345'; (g / 'USRDIR').mkdir(parents=True, exist_ok=True); import base64; (g / 'PARAM.SFO').write_bytes(base64.b64decode(SFO[v])); (g / 'USRDIR/EBOOT.BIN').write_bytes(b'SCE\0' + bytes(q ^ 0x33 for q in (b'program of the update ' * 50 if v == '01.02' else b'between'))); sys.exit(1)
'''
FAKE = FAKE.replace('a = sys.argv', 'SFO = ' + repr({v: base64.b64encode(M.sfo(TITLE_ID='ABCD12345', APP_VER=v)).decode() for v in ('01.01', '01.02')}) + '; a = sys.argv', 1)
MAKE = "import sys, zlib; from pathlib import Path\nb = Path(sys.argv[1]).read_bytes(); t = (Path(__file__).parents[1] / 'ppu' / sys.argv[2]).read_text().strip(); Path('generated').mkdir(exist_ok=True); Path('exe/fw/made').mkdir(parents=True, exist_ok=True); Path('exe/fw/libsre.elf').write_bytes(b[::-1]); Path('exe/fw/made/one.bin').write_bytes(b[:9])\nfor i in range(12): Path(f'generated/g{i}.cpp').write_text(f'#include \"a.h\"\\nextern \"C\" __attribute__((visibility(\"default\"))) int g{i}() {{ return {zlib.crc32(b) % 9999} + {t} + {i} + A; }}\\n')\n"
def write(p, b): p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b if isinstance(b, bytes) else b.encode())
def lay_bin(R, llvm):                                                  # our folder with tools, as the setup expects it
    B = R / 'bin'
    write(B / 'tools/scan/make.py', MAKE)
    write(B / 'tools/ppu/a.txt', '1')
    write(B / 'tools/ppu/b.txt', '2')
    write(B / 'tools/spu/x.py', '')
    write(B / 'include/a.h', '#define A 5\n')
    write(B / 'code/module.cpp', 'extern "C" __attribute__((visibility("default"), used)) const char mark[] = "the mark";\n')
    write(B / 'files/start.sh', '#!/bin/bash\nexit 0\n')
    write(B / 'files/made-up', b'\x7fELF program 1')
    write(B / 'files/icon.png', b'png')
    write(B / 'engine/app.py', 'pass')
    os.symlink(llvm, B / 'llvm')
    write(B / 'lib/empty/x', b'')
    return B
disc = {'PS3_DISC.SFB': M.sfb('ABCD12345'), 'PS3_GAME/PARAM.SFO': M.sfo(TITLE_ID='ABCD12345', TITLE='Made Up'), 'PS3_GAME/USRDIR/EBOOT.BIN': lock(PLAIN['1.00']), 'PS3_GAME/USRDIR/cfg.sdat': lock(PLAIN['cfg']), 'PS3_UPDATE/PS3UPDAT.PUP': b'x' * 99} | {f'PS3_GAME/USRDIR/D{i}/BIG{i}.DAT': bytes([i]) * (70000 * i + 3) for i in range(10)}
def lay_files(F, FOLDER):                                              # what the player has: an image and packages in F, the same copy as a folder in FOLDER
    write(F / 'Made Up.iso', M.iso(disc))
    write(F / 'rpcs3-v0.0.44-20783-x', FAKE)
    (F / 'rpcs3-v0.0.44-20783-x').chmod(0o755)
    write(F / 'PS3UPDAT.PUP', M.pup('4.93'))
    write(F / 'u1.pkg', M.pkg('ABCD12345', '01.01'))
    write(F / 'u2.pkg', M.pkg('ABCD12345', '01.02', '01.01'))
    for k, v in disc.items(): write(FOLDER / 'copy' / k, v)
