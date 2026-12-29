"""find_test.py      what the search says about right, wrong, missing and odd files. A made-up game, files of some KB; in Linux, some seconds"""
import os, shutil, sys, tempfile, time
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path[:0] = [str(H.parent / 'engine'), str(H)]
import made_up as M, find, ps3, rpcs3, words; words.GAME['GAME'] = 'Made Up'
class G:
    TITLE, TITLE_ID, PROGRAM, FOLDER, EDITION, SOUNDS_LIKE = 'Made Up', 'ABCD12345', 'made-up', 'MadeUp', 'Made Up, edition ABCD12345', ('madeup',); SAMPLE = (('PS3_GAME/USRDIR/EBOOT.BIN', 5000), ('PS3_GAME/USRDIR/BIG.DAT', 9000)); SYSTEMS, SYSTEMS_TEXT = ('4.92', '4.93'), '4.92 / 4.93'; UPDATE = '1.02'; UPDATE_SAMPLE = (('USRDIR/EBOOT.BIN', 77),); PACKAGES = (('01.01', 0, ''), ('01.02', 0, ''))
    WHAT_TO_BRING = UPDATE_HELP = staticmethod(lambda: 'help')
disc = lambda title='ABCD12345', name='Made Up', eboot=None: {'PS3_DISC.SFB': M.sfb(title), 'PS3_GAME/PARAM.SFO': M.sfo(TITLE_ID=title, TITLE=name), 'PS3_GAME/USRDIR/EBOOT.BIN': eboot or b'SCE\0' + bytes(4996), 'PS3_GAME/USRDIR/BIG.DAT': bytes(range(256)) * 35 + bytes(40), 'PS3_UPDATE/PS3UPDAT.PUP': b'x' * 100}
R = Path(tempfile.mkdtemp(prefix='find_')); n = bad = 0
def lay(d, files):
    for name, b in files.items(): p = R / d / name; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b)
def look(d, home='nobody', only=True): return find.Finder(G, R / d, R / home, only_here=only).look()
def check(what, f, **want):
    global n, bad
    for k, (state, text) in want.items():
        n += 1; l = f[k]
        if l.state != state or text not in l.text + ' ' + l.more: bad += 1; print('WRONG', what, k, ':', l.state, l.text, '| wanted', state, text)
good = {'x/Made Up.iso': M.iso(disc()), 'rpcs3-v0.0.44-20783-127867be_linux64.AppImage': M.appimage(), 'sub/PS3UPDAT.PUP': M.pup('4.93'), 'a/one.pkg': M.pkg('ABCD12345', '01.01'), 'b/two.pkg': M.pkg('ABCD12345', '01.02', '01.01')}
lay('good', good); f = look('good'); check('good', f, game=('ok', 'disc image'), rpcs3=('ok', 'decrypts'), system=('ok', '4.93'), update=('ok', '1.02')); assert f['rpcs3'].build == 20783 and [k.version for k in f['update'].packages] == ['01.01', '01.02'] and f['game'].bytes == sum(len(b) for k, b in disc().items() if not k.startswith('PS3_UPDATE'))
lay('folder', {f'My copy/{k}': v for k, v in disc().items()}); check('a folder', look('folder'), game=('ok', 'folder'), rpcs3=('none', 'RPCS3'), system=('none', ''), update=('none', '1.02'))
lay('inside', disc()); check('the folder itself is the disc', look('inside'), game=('ok', 'folder'))
lay('cut', {'Made Up.iso': M.iso(disc(), cut=6000), 'PS3UPDAT.PUP': M.pup('4.93')[:-9], 'rpcs3.AppImage': M.appimage()[:3000], 'MADE_ABCD12345.pkg': b'nothing', 'one.pkg': M.pkg('ABCD12345', '01.01')[:-700], 'two.pkg': M.pkg('ABCD12345', '01.02')}); check('cut off', look('cut'), game=('bad', 'too early'), rpcs3=('bad', 'to the end'), system=('bad', 'not complete'), update=('bad', '1.01 is not complete'))
lay('locked', {'Made Up.iso': M.iso(disc(), hide=True)}); check('encrypted', look('locked'), game=('bad', 'encrypted'))
lay('locked2', {'Made Up.iso': M.iso(disc(eboot=b'abcd' + bytes(4996)))}); check('encrypted program', look('locked2'), game=('bad', 'encrypted'))
lay('no iso', {'made up.iso': b'?' * 50000, 'other.iso': b'!' * 50000}); check('no image', look('no iso'), game=('bad', 'not a disc image'))
G.SAME_DISCS = ('ABCD54321',); lay('sister', disc('ABCD54321')); check('the same game with the number of another region', look('sister'), game=('ok', 'ABCD54321')); G.SAME_DISCS = (); check('without the word for it', look('sister'), game=('bad', 'another edition'))
lay('others', {'a.iso': M.iso(disc('WXYZ00001', 'Another Game')), 'b.pkg': M.pkg('WXYZ00001', '01.01')}); check('another game', look('others'), game=('none', 'Another Game'), update=('none', 'not found'))
lay('edition', {'a.iso': M.iso(disc('ABCE99999', 'Made Up'))}); check('another edition', look('edition'), game=('bad', 'another edition'))
d = disc(); del d['PS3_GAME/USRDIR/BIG.DAT']; lay('hole', {f'c/{k}': v for k, v in d.items()}); check('a file is missing', look('hole'), game=('bad', 'BIG.DAT is missing')); d = disc(); d['PS3_GAME/USRDIR/BIG.DAT'] += b'1'; lay('hole2', {'c.iso': M.iso(d)}); check('a file is longer', look('hole2'), game=('bad', 'another size'))
lay('two', good | {'z.iso': M.iso(disc(), cut=6000), 'y/PS3UPDAT.PUP': M.pup('4.80')}); check('a good and a bad one', look('two'), game=('ok', ''), system=('ok', '4.93')); lay('old', {'PS3UPDAT.PUP': M.pup('4.80')}); check('an old system', look('old'), system=('warn', '4.80'))
lay('pieces', {'Made.Up.iso.001': b'1', 'x.7z': b'2'}); check('pieces', look('pieces'), game=('bad', 'pieces')); lay('zip', {'Made Up.zip': b'1', 'rpcs3-v0.0.44-20783-127867be_win64_msvc.7z': b'2'}); check('packed, and for Windows', look('zip'), game=('bad', 'archive'), rpcs3=('bad', 'for Windows'))
lay('part', {'one.pkg': M.pkg('ABCD12345', '01.01')}); check('a package is missing', look('part'), update=('bad', '1.02')); check('nothing', look('part2'), game=('none', 'not there')); (R / 'empty').mkdir(); check('empty', look('empty'), game=('none', 'not found'), rpcs3=('none', 'not found'), system=('none', 'not found'), update=('none', 'not found'))
# the player's own RPCS3 elsewhere on this device
c = 'home/.config/rpcs3'; lay('home/Applications', {'rpcs3.AppImage': M.appimage()}); lay('home/drive/dev_hdd0/game/ABCD12345', {'PARAM.SFO': M.sfo(TITLE_ID='ABCD12345', APP_VER='01.02'), 'USRDIR/EBOOT.BIN': bytes(77)}); lay('home/drive/dev_flash', {'sys/external/libsre.sprx': b'1', 'sys/external/libspurs_jq.sprx': b'2', 'vsh/etc/version.txt': b'release:04.9300:\n'}); lay('home/games', {f'mine/{k}': v for k, v in disc().items()})
(R / c).mkdir(parents=True); (R / c / 'vfs.yml').write_text(f'$(EmulatorDir): ""\n/dev_hdd0/: {R}/home/drive/dev_hdd0/\n/dev_flash/: "{R}/home/drive/dev_flash/"\n'); (R / c / 'games.yml').write_text(f'ABCD12345: {R}/home/games/mine/\n')
f = look('empty', 'home', False); check('from RPCS3', f, game=('ok', 'knows where'), rpcs3=('ok', 'found on this device'), system=('ok', 'already installed'), update=('ok', 'installed')); assert f['update'].folder and not f['system'].pup
(R / 'link').mkdir(); os.symlink(R / 'link', R / 'link/again'); os.symlink(R / 'good', R / 'link/there'); check('links in a circle', look('link'), game=('ok', ''))
lay('mine', good); lay('mine/MadeUp', {'start.sh': b'', 'made-up': b'', 'files.json': b'{}', 'data/game/disc/PS3_GAME/PARAM.SFO': b''}); f = look('mine'); n += 1; bad += f['installed'] != [R / 'mine/MadeUp']
import random; r = random.Random(5)                                    # damaged files of every kind never end the search
for k, b in list(good.items()):
    for i in range(60): x = bytearray(b); [x.__setitem__(r.randrange(min(len(x), 45000)), r.randrange(256)) for _j in range(r.choice((1, 4, 40)))]; p = R / 'fuzz' / Path(k).name; p.parent.mkdir(exist_ok=True); p.write_bytes(x[:r.choice((len(x), r.randrange(len(x))))]); look('fuzz'); n += 1
b = M.sfo(A='text', B=7); n += 1; bad += ps3.sfo(b) != {'A': 'text', 'B': 7}
shutil.rmtree(R); print(n, 'checked,', bad, 'wrong'); sys.exit(bool(bad))
