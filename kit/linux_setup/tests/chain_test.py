"""chain_test.py LLVM      the whole way from the player's files to the installed game, with a made-up game, a made-up RPCS3 and the real compiler on some small files. Some seconds.
Looked at: all of it from nothing, stopped at every step and gone on with, damaged files and repair, the next version over an older one, over an installation by the add-on, without the update, a full drive, wrong files; saves stay in all of them"""
import hashlib, json, os, shutil, sys, tempfile, time, zlib
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path[:0] = [str(H.parent / 'engine'), str(H)]
import made_up as M, build, find, ps3, words, limit; words.GAME['GAME'] = 'Made Up'
if __name__ == '__main__' and 'CHAIN_FOLDER' not in os.environ:          # the test itself runs in a child, under a limit
    R = tempfile.mkdtemp(prefix='chain test ü ')
    sys.exit(limit.run([sys.executable, '-B', str(Path(__file__).resolve()), *sys.argv[1:]], R, float(os.environ.get('CHAIN_BYTES', 5e9)), float(os.environ.get('CHAIN_SECONDS', 900)), os.environ | dict(CHAIN_FOLDER=R), keep='--keep' in sys.argv))
LLVM = Path(sys.argv[1]).resolve(); R = Path(os.environ['CHAIN_FOLDER']); n = bad = 0
def ok(what, x, more=''):
    global n, bad
    n += 1
    if not x: bad += 1; print('WRONG', what, more)
import made_game; from made_game import *; B = lay_bin(R, LLVM); F, FOLDER = R / 'my files', R / 'as folder'; lay_files(F, FOLDER)
def parts(f=F, update=True): l = find.Finder(G, f, R / 'nobody', only_here=True).look(); l['rpcs3'] = find.Line(find.OK, '', F / 'rpcs3-v0.0.44-20783-x', build=20783); return {k: l[k] or None for k in ('game', 'rpcs3', 'system')} | dict(update=l['update'] or None if update else None)
said = []; real_mountish = None
def install(to, p=None, stop=lambda: False, shaders=False, bin_=B, repair=False): i = build.Install(G, bin_, to, parts() if p is None else p, lambda *a: said.append(a), stop, lambda t: LOG.append(t), 4, shaders); i.repair = repair; i.run(); return i
LOG = []
def tree(d): return {p.relative_to(d).as_posix(): p.read_bytes() for p in sorted(Path(d).rglob('*')) if p.is_file() and p.name not in ('files.json', 'busy') and 'player' not in p.parts and '~setup' not in p.parts and 'llvm' not in p.parts}
def whole(what, to, version='1.02', of=None):
    L = build.listed(to); T = tree(to); ok(what + ': version', L.get('game') == version, L.get('game')); ok(what + ': list', set(L['files']) >= set(T) and not build.wrong(to), sorted(set(T) ^ set(k for k in L['files'] if 'llvm' not in k))[:5] + build.wrong(to)[:5])
    ok(what + ': disc', all(T.get('data/game/disc/' + k) == v for k, v in disc.items() if not k.startswith('PS3_UPDATE')) and 'data/game/disc/PS3_UPDATE/PS3UPDAT.PUP' not in T); ok(what + ': program', T.get(f'data/exe/v{version}/EBOOT.elf') == PLAIN[version] and T.get('data/exe/fw/libsre.prx') == PLAIN['lib']); ok(what + ': what the translator lays beside it', T.get('data/exe/fw/libsre.elf') == PLAIN[version][::-1] and 'data/exe/fw/made/one.bin' in T); ok(what + ': update', ('data/game/update/USRDIR/EBOOT.BIN' in T) == (version == '1.02')); ok(what + ': nothing left', not (to / '~setup').exists() and not [p for p in T if '~' in p], sorted((to / '~setup').glob('*')))
    if of: ok(what + ': the same bytes', T == of, [k for k in T.keys() | of.keys() if T.get(k) != of.get(k)][:5])
    return T
try:
    A = R / 'one'; t0 = time.time(); install(A); first = whole('from nothing', A); ok('the bar goes up to the end', all(a[1] <= b[1] + 1e-9 for a, b in zip(said, said[1:])) and said[-1][1] == 1, [(a[0], a[1], b[0], b[1]) for a, b in zip(said, said[1:]) if a[1] > b[1]][:3]); ok('the program may be started', os.access(A / 'start.sh', os.X_OK) and os.access(A / 'made-up', os.X_OK)); whole_time = time.time() - t0
    ok('nothing of this device in the code', str(R).encode() not in first['code.so'] and b'chain test' not in first['code.so']); ok('no folder of ours is left in /tmp', not list(Path('/tmp').glob('port_rpcs3_*/app/x')))
    # stopped at every step, again and again, and gone on with
    C = R / 'stopped'; steps = set(); k = 0
    for at in ('rpcs3', 'update', 'decrypt', 'translate', 'compile', 'disc', 'finish'):
        seen = [0]
        def stop(): return bool(said) and said[-1][0] == at and said[-1][1] >= 0 and (seen.__setitem__(0, seen[0] + 1) or seen[0] > (6 if at in ('compile', 'disc') else 1))
        said.clear()
        try: install(C, stop=stop); ok(f'stopped at {at}', False)
        except build.Stopped: steps.add(at); ok(f'stopped at {at}: counts as not installed', not (C / 'files.json').exists())
    said.clear(); LOG.clear(); install(C); whole('stopped seven times', C, of=first); ok('nothing is compiled twice', '13 files, 13 of them were compiled already' in LOG, [x for x in LOG if 'compiled' in x])
    # saves stay, damaged files are made again
    write(A / 'player/dev_hdd0/save', b'my save'); write(A / 'player/settings.ini', b'mine'); p = A / 'data/game/disc/PS3_GAME/USRDIR/D7/BIG7.DAT'; b = bytearray(p.read_bytes()); b[1000] ^= 1; p.write_bytes(b); (A / 'code.so').write_bytes(first['code.so'][:-1] + b'?'); (A / 'icon.png').unlink(); w = build.wrong(A); ok('damage is found', sorted(w) == ['code.so', 'data/game/disc/PS3_GAME/USRDIR/D7/BIG7.DAT', 'icon.png'], w)
    install(A, repair=True); whole('repaired', A, of=first); install(A); whole('installed again', A, of=first)
    # an update that changes only a list of ours has to make the code anew (29 December 2026: hooks.txt did not count); the list of changes of another version of the game does not count
    recipe = lambda: build.Install(G, B, A, parts(), lambda *a: None, lambda: False, LOG.append, 4, False).recipe(); one = recipe(); other = next(v for v in G.CHANGES.values() if v != G.CHANGES['1.02'])
    for name, counts in (('hooks.txt', True), (G.CHANGES['1.02'], True), (other, False)):
        q = B / 'tools/ppu' / name; was = q.read_bytes() if q.exists() else None; write(q, (was or b'') + b'# more'); ok(f'another {name}: the code is made {"anew" if counts else "no second time"}', (recipe() != one) == counts); q.unlink() if was is None else q.write_bytes(was)
    ok('and as before it is the same again', recipe() == one)
    # an installation from before the names of a copy were looked at: files under cut names get the right ones in place, also when that was stopped in the middle
    D = A / 'data/game/disc'; G.DISC_NAMES = [(len(v), n) for n, v in disc.items() if not n.startswith('PS3_UPDATE')]; two = [n for n in sorted(disc) if '/USRDIR/D' in n and len([1 for m in disc if len(disc[m]) == len(disc[n])]) == 1][:3]; cut = {n: n.rpartition('.')[0] + '_D' for n in two}
    def cut_names():
        L = build.listed(A)
        for i, (k_, c) in enumerate(cut.items()): v = L['files'].pop('data/game/disc/' + k_); L['files']['data/game/disc/' + c] = v; i and os.rename(D / k_, D / c)      # the first one has its name on the drive already, only the list does not know
        write(A / 'files.json', json.dumps(L).encode()); LOG.clear()
    cut_names(); install(A, dict(game=None, rpcs3=None, system=None, update=None)); whole('cut names in an old installation, no copy at hand', A, of=first); ok('three files were named rightly', len(two) == 3 and any(x.startswith('3 files of the disc') for x in LOG), LOG[:4])
    cut_names(); q = D / cut[two[1]]; b = bytearray(q.read_bytes()); b[len(b) // 2] ^= 1; q.write_bytes(b); install(A, repair=True); whole('cut names and one of them damaged', A, of=first); del G.DISC_NAMES
    import desk; desk.HOME = R; DK = desk.Desk(G)
    def damage(*names):
        for x in names: b = bytearray((A / x).read_bytes()); b[len(b) // 2] ^= 1; t = (A / x).stat(); (A / x).unlink(); (A / x).write_bytes(b); os.utime(A / x, ns=(t.st_atime_ns, t.st_mtime_ns)); (A / x).chmod(t.st_mode)
    none = dict(game=None, rpcs3=None, system=None, update=None); damage('data/exe/fw/libsre.elf', 'icon.png'); i = install(A, none, repair=True); whole('repaired without the disc: what the translator made', A, of=first); ok('the compiler did not run for it', i.plan['compile'] == 0)
    D7 = 'data/game/disc/PS3_GAME/USRDIR/D7/BIG7.DAT'; damage(D7); broken = (A / D7).read_bytes()
    try: install(A, none, repair=True); ok('repair without the disc', False)
    except build.No as e: ok('repair without the disc: says what it needs, deletes nothing', 'BIG7' in str(e) and (A / D7).read_bytes() == broken and (A / 'files.json').is_file(), e)
    install(A, repair=True); whole('and with the disc', A, of=first); inside = A / 'setup'; damage('setup/files/icon.png'); install(A, none, bin_=inside, repair=True); whole('repaired by the installed setup itself', A, of=first); damage('setup/engine/app.py')
    try: install(A, none, bin_=inside, repair=True); ok('a file of the setup itself', False)
    except build.No as e: ok('a file of the setup itself: says so, deletes nothing', 'setup/engine/app.py' in str(e) and (A / 'setup/engine/app.py').is_file(), e)
    install(A, none, repair=True); whole('and by a new download', A, of=first); ok('saves stay', (A / 'player/dev_hdd0/save').read_bytes() == b'my save' and (A / 'player/settings.ini').read_bytes() == b'mine')
    # the next version of the port: other files of ours, one goes away; the player has nothing but the installation
    B2 = R / 'bin2'; shutil.copytree(B, B2, symlinks=True); write(B2 / 'files/made-up', b'\x7fELF program 2'); (B2 / 'files/icon.png').unlink(); write(B2 / 'files/new/x.txt', b'new'); G.VERSION = '1.0.1'; LOG.clear(); i = install(A, none, bin_=B2); T = whole('the next version, without the disc', A); ok('its files', T['made-up'] == b'\x7fELF program 2' and 'icon.png' not in T and T['new/x.txt'] == b'new'); ok('the compiler did not run again', not (A / '~setup/objects').exists() and i.plan['compile'] == 0); ok('its number', build.listed(A)['version'] == '1.0.1')
    write(B2 / 'include/a.h', '#define A 6\n'); i = install(A, none, bin_=B2); T = whole('another header, without the disc', A); ok('compiled again', T['code.so'] != first['code.so'] and i.plan['compile'] > 0); ok('saves stay', (A / 'player/dev_hdd0/save').read_bytes() == b'my save'); G.VERSION = '1.0.0'
    # switched off while the new files take their places, at every one of them; the player has nothing but the installation and the new download
    B3 = R / 'bin3'; shutil.copytree(B, B3, symlinks=True); write(B3 / 'files/made-up', b'\x7fELF program 3'); write(B3 / 'files/new/y.txt', b'new'); real, step = os.replace, 0; W = R / 'power'; install(W); write(W / 'player/save', b'my save'); (W / 'files/x').parent.mkdir(exist_ok=True); shutil.copytree(W, R / 'power0', symlinks=True)
    while True:
        shutil.rmtree(W); shutil.copytree(R / 'power0', W, symlinks=True); left = [step]
        def breaks(a, b):
            if '/~setup/new/' in str(a):
                left[0] -= 1
                if left[0] < 0: raise KeyboardInterrupt
            return real(a, b)
        os.replace = breaks; whole_way = False
        try: install(W, none, bin_=B3); whole_way = True
        except KeyboardInterrupt: pass
        finally: os.replace = real
        if whole_way: break
        lost = not (W / 'files.json').exists(); i = build.Install(G, B3, W, none); T = tree(W); ok(f'switched off at file {step}', lost and i.lacks() == [] and i.have_disc() and build.wrong(W) == [] and T['made-up'] == b'\x7fELF program 3' and T['new/y.txt'] == b'new' and (W / 'player/save').read_bytes() == b'my save', (lost, i.lacks(), build.wrong(W)[:3])); step += 1
    ok('it was tried at many files', step > 10, step); shutil.rmtree(W); shutil.rmtree(R / 'power0')
    # over an installation of the add-on: another recipe, no setup in it, the times of its files as a third number, a saved game of the PC
    D = R / 'addon'; shutil.copytree(A, D, symlinks=True); shutil.rmtree(D / 'setup'); write(D / 'from_pc/dev_hdd0/save', b'pc'); write(D / 'player/dev_hdd0/save', b'deck'); L = build.listed(A); files = {k: v for k, v in L['files'].items() if not k.startswith('setup/')}; files['from_pc/dev_hdd0/save'] = [2, zlib.crc32(b'pc')]; files['old.txt'] = files['installer/deep/old.py'] = [1, 0]; write(D / 'old.txt', b'x'); write(D / 'installer/deep/old.py', b'x'); write(D / 'files.json', json.dumps(dict(version='1.0.0', game='1.02', pc='1.0.0', recipe='deadbeef', files=files))); install(D, none); whole('over the add-on, without the disc', D, of=first | {'from_pc/dev_hdd0/save': b'pc'}); ok('its save stays', (D / 'player/dev_hdd0/save').read_bytes() == b'deck' and not (D / 'old.txt').exists() and not (D / 'installer').exists())
    shutil.rmtree(D)
    # without the update, and the update later
    E = R / 'plain'; install(E, parts(update=False)); whole('without the update', E, '1.00'); install(E); whole('the update later', E, of=first | {k: v for k, v in tree(E).items() if k.startswith('data/exe/v1.00')})
    # what the player may bring besides: with it at once, added later, stopped, the next version, and what is missing is said
    ids = {f'UP0001-ABCD12345_00-MAPS00000000000{i}': f'Maps {i}' for i in (1, 2)}; G.EXTRA = dict(version='x', title=lambda: 'Maps', about=lambda: 'all of it', kept='P.elf', bytes=len(PLAIN['x']), sha1=sha(PLAIN['x']), packages=ids); X = R / 'more'
    for i, k in enumerate(ids, 1): write(X / f'deep/{i}.pkg', M.pkg('ABCD12345', '01.00', size=0x3000 + i * 0x100, label=k[20:])); write(X / f'{k}.rap', bytes(16))
    def more(d): return find.Finder(G, d, R / 'nobody', only_here=True).look()['extra']
    l = more(X); ok('without the program', not l and 'program' in l.text, l.text); write(X / 'any name.bin', PLAIN['x'][:-1] + b'?'); l = more(X); ok('another program', not l and 'another version' in l.text, l.text); write(X / 'any name.bin', PLAIN['x']); l = more(X); ok('all of it is found', l and l.text == 'Maps 1, Maps 2' and len(l.packages) == 2, l.text); (X / f'{list(ids)[1]}.rap').rename(R / 'aside'); l = more(X); ok('one licence is missing', l and len(l.packages) == 1 and 'Maps 2' in l.text, l.text); (R / 'aside').rename(X / f'{list(ids)[1]}.rap'); l = more(F); ok('nothing of it', not l and 'Not found' in l.text, l.text)
    def with_(update=False): return parts(update=update) | dict(extra=more(X))
    V = R / 'maps'; install(V, with_()); T = whole('with the maps', V, 'x'); P = V / 'player'; ok('they lie with the player\'s things', sorted(p.name for p in (P / 'dev_hdd0/game/ABCD12345/USRDIR').iterdir()) == ['map1.bin', 'map2.bin'] and len(list((P / 'dev_hdd0/home/00000001/exdata').glob('*.rap'))) == 2 and (P / 'extra/P.elf').read_bytes() == PLAIN['x'], sorted(p.name for p in P.rglob('*')))
    i = install(V, none); whole('the next setup keeps them, without anything of the player', V, 'x', of=T); ok('nothing is unpacked again', i.packs_to_do() == [] and i.plan['compile'] == 0)
    write(V / 'player/extra/P.elf', PLAIN['x'][:-1] + b'?'); install(V); whole('the kept program damaged: the one of the update again', V); install(V, with_()); whole('and brought once more', V, 'x', of=T)
    U = R / 'later'; install(U, parts(update=False)); whole('first without', U, '1.00'); i = build.Install(G, B, U, none | dict(extra=more(X), rpcs3=parts()['rpcs3'])); ok('to add them only RPCS3 is needed', i.lacks() == [] and build.Install(G, B, U, none | dict(extra=more(X))).lacks() == ['rpcs3'], (i.lacks(), build.Install(G, B, U, none | dict(extra=more(X))).lacks())); install(U, none | dict(extra=more(X), rpcs3=parts()['rpcs3'])); whole('and added later', U, 'x', of={k: v for k, v in T.items()})
    lost = V / 'player/dev_hdd0/game/ABCD12345/USRDIR/map2.bin'; lost.unlink(); i = install(V, with_()); ok('a file that was lost comes back', lost.is_file() and i.packs_to_do() == [])
    b = (X / 'deep/2.pkg').read_bytes(); write(X / 'deep/2.pkg', b[:-900]); l = more(X); ok('half a package does not count', l and len(l.packages) == 1 and 'Not complete' in l.text, l.text); write(X / 'deep/2.pkg', b[:-40] + b'bad' + b[-37:]); Z = R / 'bad maps'
    try: install(Z, with_()); ok('a damaged package', False)
    except build.No as e: ok('a damaged package: is named, and half of it does not count', 'Maps 2' in str(e) and not (Z / 'player/extra/P.elf').exists() and not (Z / 'files.json').exists(), e)
    del G.EXTRA; [shutil.rmtree(q) for q in (V, U, Z)]
    # a copy as a folder: a second name for the same file, and the player's files stay
    before = {k: v for k, v in tree(FOLDER).items()}; Q = R / 'folder'; p = parts(); p['game'] = parts(FOLDER)['game']; install(Q, p); whole('from a folder', Q, of=first); ok('no second copy', (Q / 'data/game/disc/PS3_GAME/PARAM.SFO').stat().st_ino == (FOLDER / 'copy/PS3_GAME/PARAM.SFO').stat().st_ino); ok('the player\'s files stay', tree(FOLDER) == before); same = Q / 'data/game/disc/PS3_GAME/USRDIR/D5/BIG5.DAT'; b = bytearray(same.read_bytes()); b[7] ^= 1; open(same, 'r+b').write(b)      # one file with two names: both are damaged
    try: install(Q, p, repair=True); ok('the same file damaged in both places', False)
    except build.No as e: ok('the same file damaged in both places: is not taken for right', 'BIG5' in str(e), e)
    ok('and not after a second look', build.wrong(Q) == ['data/game/disc/PS3_GAME/USRDIR/D5/BIG5.DAT'], build.wrong(Q)); install(Q, repair=True); whole('repaired from the image', Q, of=first)
    # an image and a copy whose names another program has cut, and an installation that was made of one by an older setup: every file gets the name that it has on the disc
    long = {k: v for k, v in disc.items() if not k.startswith('PS3_UPDATE')} | {f'PS3_GAME/USRDIR/D5/a_very_long_name_of_a_sound_number_{i}_of_all.xvag': bytes([i]) * (900 + i // 2) for i in range(6)} | {f'PS3_GAME/USRDIR/audio/streams/vo/voice_{i}.xvag': bytes([40 + i]) * (700 + i) for i in range(5)} | {'PS3_GAME/USRDIR/movies/intro.avi': b'film' * 300}; few = dict(long); cut = {}
    write(R / 'Letters', b''); ok('this drive tells large letters from small ones: else the test proves nothing', not (R / 'letters').exists())
    for k, v in long.items(): d_, _, n_ = k.rpartition('/'); cut[k.upper() if 'audio' in k or 'movies' in k else k if len(n_) < 32 else f'{d_}/{n_[:20]}{len(cut):03}.xva'] = v      # folders in capitals too, as in a real image
    ends = lambda b: ps3.ends_sum(b[:65536], b[-65536:]); G.DISC_NAMES = [(len(v), k, ends(v)) for k, v in long.items()]; G.DISC_FILES = len(long); right = {'data/game/disc/' + k: v for k, v in long.items()}; has = lambda to: {k: v for k, v in tree(to).items() if k.startswith('data/game/disc/')} == right
    write(R / 'cut/Made Up.iso', M.iso(cut)); [write(R / 'cut folder/copy' / k, v) for k, v in cut.items()]; ok('names are cut in it', len([k for k in cut if k not in long]) == 12)
    for w, f in (('image', R / 'cut'), ('folder', R / 'cut folder')): p = parts(); p['game'] = parts(f)['game']; to = R / f'of cut {w}'; before = tree(f); install(to, p); ok(f'cut names, {w}: installed with the true ones', has(to) and not build.wrong(to)); ok(f'cut names, {w}: the player\'s own files keep theirs', tree(f) == before)
    names_, G.DISC_NAMES = G.DISC_NAMES, (); older = R / 'older'; p = parts(); p['game'] = parts(R / 'cut')['game']; install(older, p); ok('an older setup left the cut names', not has(older)); G.DISC_NAMES = names_; write(older / 'player/save', b'mine'); real = os.rename; U = 'data/game/disc/PS3_GAME/USRDIR/'; ok('its folders are in capitals', (older / U / 'AUDIO/STREAMS').is_dir() and not (older / U / 'audio').exists())
    clean = lambda to: not any((to / U / x).exists() for x in ('AUDIO', 'MOVIES')) and not (to / '~setup/names.json').exists()
    for stops in (0, 2, 5, 8, 11, 99):                                        # switched off in the middle, then again
        to = R / f'mended {stops}'; shutil.copytree(older, to, symlinks=True); left = [stops]
        def breaks(a, b):
            if '/data/game/disc/' in str(a):
                left[0] -= 1
                if left[0] < 0: raise KeyboardInterrupt
            return real(a, b)
        os.rename = breaks
        try: install(to, none)
        except KeyboardInterrupt: pass
        finally: os.rename = real
        if stops == 8: ok('there is a plan', (to / '~setup/names.json').is_file())
        ok(f'nothing is asked for, stopped after {stops}', build.Install(G, B, to, none, lambda *a: 0, lambda: False, LOG.append, 4, False).lacks() == [])      # what the first page of the setup asks
        LOG.clear(); install(to, none); ok(f'put right by an update, stopped after {stops}: folders', clean(to)); ok(f'put right by an update, stopped after {stops}', has(to) and not build.wrong(to) and (to / 'player/save').read_bytes() == b'mine', build.wrong(to)[:4])
    install(to, none, repair=True); ok('and repair finds nothing wrong', has(to) and not build.wrong(to))
    look = lambda to: {p.relative_to(to).as_posix(): (p.stat().st_ino, p.stat().st_mtime_ns) for p in (to / 'data/game/disc').rglob('*')}; was = look(to); install(to, none); ok('a healthy installation: nothing of the disc is touched', look(to) == was and clean(to))
    def spoiled(name, how, repair=False):
        to = R / name; shutil.copytree(older, to, symlinks=True); how(to); install(to, none, repair=repair); ok(name, has(to) and clean(to) and not build.wrong(to), build.wrong(to)[:4])
    spoiled('repair instead of an update', lambda to: None, True)
    spoiled('both folders side by side, one empty', lambda to: (to / U / 'audio/streams').mkdir(parents=True))
    spoiled('the player has put the right file there: ours goes', lambda to: write(to / U / 'audio/streams/vo/voice_1.xvag', long['PS3_GAME/USRDIR/audio/streams/vo/voice_1.xvag']))
    for what, own in (('of another length', b'my own voice'), ('of the same length', b'x' * 701)):       # a file of the player's under the true name is never replaced: it stays, ours stays beside it, and everything else is put right
        to = R / f'own file {what}'; shutil.copytree(older, to, symlinks=True); q = U + 'audio/streams/vo/voice_1.xvag'; c = U + 'AUDIO/STREAMS/VO/VOICE_1.XVAG'; write(to / q, own)
        for again in (0, 1): install(to, none, repair=bool(again)); T = {k: v for k, v in tree(to).items() if k.startswith('data/game/disc/')}; ok(f'the player\'s own file {what}, {again}', T == right | {q: own, c: right[q]} and not build.wrong(to) and not (to / '~setup/names.json').exists(), sorted(k for k in T.keys() ^ right.keys())[:4])
    spoiled('a plan of another installation', lambda to: write(to / '~setup/names.json', json.dumps({'PS3_GAME/X': 'PS3_GAME/x', 'PS3_GAME/USRDIR/a': 'PS3_GAME/USRDIR/b', 'n': 5}).encode()))
    spoiled('a plan that cannot be read', lambda to: write(to / '~setup/names.json', b'{"a'))
    spoiled('a plan that is no list of names', lambda to: write(to / '~setup/names.json', b'[1]'))
    to = R / 'no right to write'; shutil.copytree(older, to, symlinks=True); (to / U / 'MOVIES').chmod(0o555)      # one that cannot be moved holds up nothing and is done the next time
    if os.geteuid():
        try: install(to, none)
        except build.No: pass
        finally: (to / U / 'MOVIES').chmod(0o755)
        ok('one could not be moved: the others are right', (to / U / 'audio/streams/vo/voice_4.xvag').is_file() and (to / U / 'MOVIES/INTRO.AVI').is_file()); install(to, none); ok('and it is done the next time', has(to) and clean(to) and not build.wrong(to), build.wrong(to)[:4])
    G.DISC_NAMES = (); G.DISC_FILES = 14
    # any list of the translator counts for the recipe; only the one of the game's other version does not
    B4 = R / 'bin4'; shutil.copytree(B, B4, symlinks=True); recipe = lambda: build.Install(G, B4, R / 'nowhere', parts()).recipe(); one_ = recipe(); write(B4 / 'tools/ppu/a.txt', '1 changed'); ok('the list of another version changes nothing', recipe() == one_); write(B4 / 'tools/ppu/hooks.txt', '3'); two_ = recipe(); write(B4 / 'tools/ppu/hooks.txt', '4'); ok('every other list does', len({one_, two_, recipe()}) == 3)
    # stopped while copying: the folder is known again, wherever it is
    desk.BIN = B; H1 = R / 'MadeUp'; said.clear()
    try: install(H1, stop=lambda: bool(said) and said[-1][0] == 'disc' and said[-1][1] > .7)
    except build.Stopped: pass
    ok('stopped in the disc: found again', H1 in DK.found() and DK.place(R) == H1 and not (H1 / 'files.json').exists(), (DK.found(), DK.place(R))); far = R / 'some/where/else'; far.mkdir(parents=True); (far / '~setup').mkdir(); (far / '~setup/busy').write_text(''); DK.remember(far); ok('a place of one\'s own is remembered', far in DK.found()); (B / 'place.txt').unlink(); need = build.Install(G, B, H1, parts()).need(); ok('less room is needed for the rest', need < build.Install(G, B, R / 'new', parts()).need()); install(H1); whole('gone on with', H1, of=first)
    # another game with the same setup (30 December 2026: one was installed over another one, whose program and data were deleted). A folder of it stays as it is, byte for byte, whichever way it was chosen
    import whose; import made_game; G2 = made_game.G2; O = R / 'others'; O.mkdir(); every = lambda d: {p.relative_to(d).as_posix(): (os.readlink(p) if p.is_symlink() else p.read_bytes() if p.is_file() else None) for p in sorted(Path(d).rglob('*'))}
    ok('a finished installation leaves no mark', not (A / '~setup').exists() and not (H1 / '~setup').exists()); ok('its list says whose it is', build.listed(A).get('program') == 'made-up'); ok('and it is known', whose.whose(A, G) == whose.OURS and whose.whose(A, G2) == whose.OTHER)
    def make_other(name, g, marks, busy='', from_=A):                  # an installation of game g; marks: as from today on, or as before it
        d = O / name; shutil.copytree(from_, d, symlinks=True); L = build.listed(d); shutil.rmtree(d / 'player', ignore_errors=True); shutil.rmtree(d / '~setup', ignore_errors=True)
        if g.PROGRAM != 'made-up': os.rename(d / 'made-up', d / g.PROGRAM); L['files'][g.PROGRAM] = L['files'].pop('made-up')
        write(d / 'only of this one.dat', name); L['files']['only of this one.dat'] = [len(name), zlib.crc32(name.encode())]; L['program'] = g.PROGRAM
        if not marks: del L['program']; write(d / '~setup/busy', busy)
        write(d / 'files.json', json.dumps(L)); write(d / 'player/dev_hdd0/save', 'saves of ' + name); write(d / 'player/setup.txt', f'10:00:00 SteamOS\n10:00:01 {g.TITLE} 1.0.0: version 1.02, into X; over nothing, 4 jobs, plan {{}}\n'); return d
    def steam(*folders): f = R / '.local/share/Steam/userdata/1/config/shortcuts.vdf'; write(f, b'\0shortcuts\0' + b''.join(b'\0%d\0\x01Exe\0"%s/start.sh"\0\x08' % (i, os.fsencode(str(d))) for i, d in enumerate(folders)) + b'\x08\x08')
    def safe(what, d, g):
        k, was = desk.Desk(g), every(d); steam(d); k.remember(d); ok(what + ': not found as ours', d not in k.found() and not k.installed_at(d) and d in [*k.from_steam()] and d in [*k.remembered()], k.found()); ok(what + ': said when it is chosen', 'Another game' in k.not_here(d), k.not_here(d))
        for how in ('install', 'repair'):
            try: build.Install(g, B, d, parts(), lambda *a: None, lambda: False, LOG.append, 4, False); i = build.Install(g, B, d, parts(), lambda *a: None, lambda: False, LOG.append, 4, False); i.repair = how == 'repair'; i.run(); ok(f'{what}: {how} is refused', False, 'it went through')
            except build.No as e: ok(f'{what}: {how} is refused', 'Another game' in str(e), e)
        ok(what + ': nothing of its list is taken over', build.Install(g, B, d, none).had == {}); ok(what + ': byte for byte as before', every(d) == was, sorted(set(every(d).items()) ^ set(was.items()))[:3]); (B / 'place.txt').unlink(); return d
    for me, it in ((G, G2), (G2, G)):
        n_ = f'{it.TITLE} by {me.TITLE}'; safe(n_ + ', old', make_other(n_ + ' old', it, False), me); safe(n_ + ', new', make_other(n_ + ' new', it, True), me)
        d = make_other(n_ + ' no list', it, False); (d / 'files.json').unlink(); safe(n_ + ', its list is gone', d, me)
        d = make_other(n_ + ' broken', it, False); write(d / 'files.json', '{"version'); safe(n_ + ', its list is broken', d, me)
        d = make_other(n_ + ' moving', it, False); L = build.listed(d); (d / 'files.json').unlink(); (d / 'start.sh').unlink(); (d / it.PROGRAM).unlink(); (d / 'player/setup.txt').unlink(); write(d / '~setup/moving.json', json.dumps(dict(put=['start.sh'], links={}, gone=['only of this one.dat'], list=L))); write(d / '~setup/new/start.sh', b'x'); safe(n_ + ', switched off while its files were moved', d, me)
        d = make_other(n_ + ' list only', it, False); (d / 'start.sh').unlink(); (d / it.PROGRAM).unlink(); (d / 'player/setup.txt').unlink(); safe(n_ + ', only its list is left', d, me)
        d = O / (n_ + ' begun'); write(d / '~setup/at work', it.PROGRAM + '\n'); write(d / '~setup/objects/x.o', b'x'); safe(n_ + ', begun', d, me)
        d = O / (n_ + ' begun old'); write(d / '~setup/busy', b''); write(d / 'player/setup.txt', f'10:00:01 {it.TITLE} 1.0.0: version 1.02, into X; over nothing\n'); safe(n_ + ', begun by an old setup', d, me)
        d = O / me.FOLDER; shutil.copytree(make_other(n_ + ' name', it, False), d, symlinks=True); k = desk.Desk(me); ok(n_ + ', in a folder with our name: beside it', k.place(O) == O / (me.FOLDER + '-2') and d not in k.found()); safe(n_ + ', in a folder with our name', d, me); shutil.rmtree(d)
    # the check is asked again directly before anything is replaced: another game that comes there meanwhile
    d = O / 'meanwhile'; o = make_other('meanwhile one', G2, True); put = []
    def in_between(at, *a):
        if at == 'disc' and not put: put.append(1); [shutil.copy2(o / x, d / x) for x in ('files.json', 'other-one', 'only of this one.dat')]
    try: build.Install(G, B, d, parts(), in_between, lambda: False, LOG.append, 4, False).run(); ok('another game comes meanwhile', False, 'it went through')
    except build.No as e: ok('another game comes meanwhile', 'Another game' in str(e) and all((d / x).read_bytes() == (o / x).read_bytes() for x in ('files.json', 'other-one', 'only of this one.dat')) and not (d / 'made-up').exists(), e)
    ok('refused: our mark does not stay in the folder of the other game', not (d / '~setup/at work').exists() and not (d / '~setup/busy').exists()); i = build.Install(G2, B, d, none); i.finished = False; i.work.mkdir(exist_ok=True); i.lock(); i.unlock(); ok('and the other game can go on there', whose.whose(d, G2) == whose.OURS)
    (d / '~setup/at work').write_text('made-up\n'); i.lock(); ok('a foreign mark closes nobody out of their own folder', (d / '~setup/at work').read_text() == 'other-one\n'); i.finished = True; i.unlock()
    # the original loss from start to end: a setup before 30 December 2026 was at work over a finished other game and was cut off at any point of its last step: its list is gone, "gone" has the other game's files. The new setup looks, and then installs: nothing of the other game is deleted
    for cut, me, it in ((0, G, G2), (2, G, G2), (99, G, G2), (2, G2, G)):
        d = make_other(f'loss {cut} {me.PROGRAM}', it, False); theirs = build.listed(d); src = make_other(f'loss new {cut} {me.PROGRAM}', me, False); L = build.listed(src); del L['files']['only of this one.dat']; w = d / '~setup'; put = ['start.sh', me.PROGRAM, 'code.so', 'data/exe/cfg']
        for x in put: (w / 'new' / x).parent.mkdir(parents=True, exist_ok=True); shutil.copy2(src / x, w / 'new' / x)
        gone = [x for x in theirs['files'] if x not in L['files']] + ['data/game/disc/of the other.dat']; write(d / gone[-1], b'theirs'); write(w / 'moving.json', json.dumps(dict(put=put, links={}, gone=gone, list=L))); (d / 'files.json').unlink(); [os.replace(w / 'new' / x, d / x) for x in put[:cut]]
        rest = lambda: all((d / x).is_file() for x in [it.PROGRAM, 'only of this one.dat', gone[-1]]) and it.PROGRAM in gone and (d / 'player/dev_hdd0/save').is_file(); ok(f'{d.name}: before', rest(), gone)
        for _again in (0, 1): build.Install(me, B, d, none); ok(f'{d.name}: looked at, nothing deleted', rest() and build.listed(d).get('files', {}).keys() == L['files'].keys() and not (w / 'at work').exists(), os.listdir(w))
        ok(f'{d.name}: a setup of old in this folder finds nothing to delete', json.loads((w / 'moving.json').read_text())['gone'] == [])
        if me is G and cut == 2:                                       # stopped after the look: the next one still says it
            said.clear()
            try: install(d, repair=True, stop=lambda: bool(said) and said[-1][0] == 'finish')
            except build.Stopped: pass
            ok(f'{d.name}: stopped, nothing deleted', rest() and (w / 'left.json').is_file(), os.listdir(w))
        LOG.clear()
        if me is G: i = install(d, repair=True); ok(f'{d.name}: installed, nothing of the other game deleted, and it is said', rest() and len(i.left) == len(gone) and any('may be of another game' in x for x in LOG) and str(len(gone)) in i.left_words() and not build.wrong(d) and not w.exists(), (i.left, os.listdir(d)))
    # cut off before the other game's own setup was replaced: the folder is still that game's, and not a byte changes
    d = make_other('loss at the very beginning', G2, False); write(d / 'setup/game/game.py', "PROGRAM = 'other-one'\n"); src = make_other('loss at the very beginning new', G, False); L = build.listed(src); write(d / '~setup/new/start.sh', b'new'); write(d / '~setup/moving.json', json.dumps(dict(put=['start.sh'], links={}, gone=['other-one', 'only of this one.dat'], list=L))); (d / 'files.json').unlink(); safe('cut off at the very beginning', d, G); ok('and its owner may go on there', whose.whose(d, G2) == whose.OURS and desk.Desk(G2).installed_at(d))
    # and the whole way with nothing cut off: the other game stands in Steam's list with its old mark; ours is brought up to date in its own folder, with files to delete; the loop deletes ours and only ours
    d = make_other('finished other game', G2, False); own = make_other('ours with an old file', G, True); steam(d, own); was = every(d); at = DK.found()[0]; ok('of the two ours is found', at == own); install(at); ok('ours deleted its own old file, the other game is as it was', not (own / 'only of this one.dat').exists() and every(d) == was and not build.wrong(own)); (R / '.local/share/Steam/userdata/1/config/shortcuts.vdf').unlink()
    # a new setup was cut off in its last step: a look puts the files into their places and deletes nothing; the next installation does the deleting
    d = make_other('cut off by a new one', G, True); L = build.listed(d); del L['files']['only of this one.dat']; write(d / '~setup/at work', 'made-up\n'); write(d / '~setup/new/code.so', (d / 'code.so').read_bytes()); write(d / '~setup/moving.json', json.dumps(dict(put=['code.so'], links={}, gone=['only of this one.dat'], list=L))); (d / 'files.json').unlink(); build.Install(G, B, d, none); ok('only looked: nothing is deleted', (d / 'only of this one.dat').is_file() and (d / 'files.json').is_file()); i = install(d); ok('installed: now it is deleted', not (d / 'only of this one.dat').exists() and not i.left and not (d / '~setup').exists())
    # ours without the new marks, as every installation before today: found, brought up to date, its old file goes, and the mark of old goes too
    d = make_other('ours of old', G, False); steam(d); ok('ours of old: found', DK.found()[:1] == [d] and DK.installed_at(d) and not DK.not_here(d), DK.found()); install(d); whole('ours of old, brought up to date', d); ok('ours of old: its own old file goes, the save stays', not (d / 'only of this one.dat').exists() and (d / 'player/dev_hdd0/save').read_bytes() == b'saves of ours of old' and not (d / '~setup').exists()); (R / '.local/share/Steam/userdata/1/config/shortcuts.vdf').unlink()
    # stopped ones of ours: with the name, and without it as by an old setup; both are gone on with
    for old_ in (False, True):
        d = O / f'stopped {old_}'; said.clear()
        try: install(d, stop=lambda: bool(said) and said[-1][0] == 'disc' and said[-1][1] > .7)
        except build.Stopped: pass
        ok(f'stopped, {old_}: says whose it is', (d / '~setup/at work').read_text() == 'made-up\n' and DK.installed_at(d) and not desk.Desk(G2).installed_at(d))
        if old_: (d / '~setup/at work').unlink(); (d / '~setup/busy').write_text(''); ok('stopped by an old setup: still ours', DK.installed_at(d) and not DK.not_here(d)); said.clear()
        if old_:
            try: install(d, stop=lambda: bool(said) and said[-1][0] == 'disc' and said[-1][1] > .8)
            except build.Stopped: pass
            ok('stopped again: the mark of old is gone, setups of old do not take it for theirs', (d / '~setup/at work').is_file() and not (d / '~setup/busy').exists())
        LOG.clear(); install(d); whole(f'stopped, {old_}: gone on with', d, of=first); ok(f'stopped, {old_}: nothing compiled twice, no mark left', '13 files, 13 of them were compiled already' in LOG and not (d / '~setup').exists(), [x for x in LOG if 'compiled' in x])
    # what the independent reader found: each of them once
    d = make_other('ours without its program', G, True); (d / 'made-up').unlink(); ok('ours without its program: found by its list', DK.installed_at(d)); install(d); whole('ours without its program, installed again', d)
    d = make_other('ours, list and program lost', G, True); (d / 'made-up').unlink(); (d / 'files.json').unlink(); write(d / 'setup/game/game.py', "PROGRAM = 'made-up'\n"); ok('ours, list and program lost: its own setup says it', whose.whose(d, G) == whose.OURS and whose.whose(d, G2) == whose.OTHER)
    class GX(G2): TITLE_ID = G2.TITLE_ID
    d = O / 'only data'; shutil.copytree(A / 'data', d / 'data', symlinks=True); write(d / 'player/dev_hdd0/save', b's'); ok('data and saves without any word: the number of the disc says it', whose.whose(d, GX) == whose.OTHER and 'Another game' in desk.Desk(GX).not_here(d) and whose.whose(d, G) == whose.OURS)
    d = O / 'data of nobody'; write(d / 'data/x', b's'); ok('a folder data is no reason to go there', 'other files' in DK.not_here(d))
    d = O / 'home of a player'; write(d / 'start.sh', b'mine'); ok('a start.sh of the player\'s own is no game', whose.whose(d, G) == whose.NOBODY and DK.place(d) == d / 'MadeUp' and not DK.not_here(DK.place(d)) and 'other files' in DK.not_here(d))
    for t in ('[]', '5', '{"files": 3}', 'null'): d = O / 'odd'; write(d / 'files.json', t); write(d / 'start.sh', b''); write(d / 'made-up', b''); write(d / '~setup/moving.json', t); ok(f'a list that says {t}', build.Install(G, B, d, none).had == {} and DK.installed_at(d)); shutil.rmtree(d)
    if os.geteuid(): d = make_other('nobody may look', G, True); steam(d); d.chmod(0); ok('a folder that cannot be looked into ends no search', d not in DK.found()); d.chmod(0o755); (R / '.local/share/Steam/userdata/1/config/shortcuts.vdf').unlink()
    d = O / 'both at work'; i = build.Install(G, B, d, parts(), lambda *a: None, lambda: False, LOG.append, 4, False); i.finished = False; i.work.mkdir(parents=True); i.lock()      # as setups before 30 December 2026 take it: open(busy, 'w'), and is_file() to know it
    try: open(d / '~setup/busy', 'w').close(); ok('a setup of old does not begin beside us', False)
    except IsADirectoryError: ok('a setup of old does not begin beside us, nor takes it for its own', not (d / '~setup/busy').is_file())
    i.unlock(); ok('stopped: only the name stays', sorted(p.name for p in (d / '~setup').iterdir()) == ['at work']); (d / '~setup/at work').write_text('other-one\n')
    try: i.lock(); ok("another one's name in the mark", False)
    except build.No: ok("another one's name in the mark stays", (d / '~setup/at work').read_text() == 'other-one\n')
    # an old mark beside things that are nobody's: no installation of ours, and nothing is written there
    d = O / 'a folder of the player'; write(d / '~setup/busy', b''); write(d / 'holiday.jpg', b'x'); ok('an old mark alone is not enough', not DK.installed_at(d) and 'other files' in DK.not_here(d))
    # a file that cannot be read does not end the search
    bad_ = R / 'closed'; write(bad_ / 'x/PS3_GAME/PARAM.SFO', disc['PS3_GAME/PARAM.SFO']); (bad_ / 'x/PS3_GAME/PARAM.SFO').chmod(0); l = parts(bad_); (bad_ / 'x/PS3_GAME/PARAM.SFO').chmod(0o644); ok('a closed file', l['game'] is None)
    # what is wrong is said, and nothing counts as installed
    def fails(what, words_, p, to=None, **k):
        to = to or R / f'fail{n}'
        try: install(to, p, **k); ok(what, False, 'it went through')
        except build.No as e: ok(what, words_ in str(e), str(e)); ok(what + ': not installed', not (to / 'files.json').exists())
    fails('nothing there', 'missing', none); b = bytearray((F / 'u2.pkg').read_bytes()); b[0x2000] ^= 1; write(R / 'x/u2.pkg', bytes(b)); p = parts(); p['update'].packages[1].at = R / 'x/u2.pkg'; fails('a damaged package', 'checksum', p)
    d = dict(disc); d['PS3_GAME/USRDIR/EBOOT.BIN'] = lock(PLAIN['1.00'][:-1] + b'?'); write(R / 'y/Made Up.iso', M.iso(d)); p = parts(R / 'y'); p |= dict(system=parts()['system'], update=None); fails('another program', 'not what this port was made from', p); d = dict(disc); del d['PS3_GAME/USRDIR/D3/BIG3.DAT']; write(R / 'z/Made Up.iso', M.iso(d)); p = parts(); p['game'] = parts(R / 'z')['game']; fails('a file is missing on the disc', '13 of 14', p)
    old = R / 'old rpcs3'; old.mkdir(); (old / '~setup/rpcs3').mkdir(parents=True); write(old / '~setup/rpcs3/too_old', b''); fails('an old RPCS3', 'too old', parts(), old); write(B2 / 'include/a.h', '#define A (\n'); fails('the compiler says no', 'did not work', parts(), bin_=B2)
    room = shutil.disk_usage; shutil.disk_usage = lambda p: type('U', (), dict(free=1000))(); fails('no room', 'not enough room', parts()); shutil.disk_usage = room
    Z = R / 'two at once'; Z.mkdir(); (Z / '~setup').mkdir(); import fcntl; f = open(Z / '~setup/busy', 'w'); fcntl.flock(f, fcntl.LOCK_EX); fails('two at once', 'already', parts(), Z); f.close(); f = open(Z / '~setup/at work', 'w'); fcntl.flock(f, fcntl.LOCK_EX); fails('two at once, by name', 'already', parts(), Z); f.close(); install(Z); whole('and then alone', Z, of=first)
    # a copy of the disc without a file nothing needs (copying tools add such files, so copies differ in their number): a game that names what it needs takes it
    class N(G): DISC_NEEDED = ('PS3_GAME/PARAM.SFO', 'PS3_GAME/USRDIR/EBOOT.BIN', 'PS3_GAME/USRDIR/cfg.sdat')
    less = {k: v for k, v in disc.items() if k != 'PS3_GAME/USRDIR/D3/BIG3.DAT'}; write(R / 'less/Made Up.iso', M.iso(less)); p = parts(); p['game'] = find.Finder(N, R / 'less', R / 'nobody', only_here=True).look()['game']; J = R / 'fewer files'
    try: build.Install(N, B, J, p, lambda *a: None, lambda: False, LOG.append, 4, False).run(); ok('a copy with a file less that nothing needs', (J / 'files.json').exists() and build.Install(N, B, J, none).have_disc())
    except build.No as e: ok('a copy with a file less that nothing needs', False, e)
    gone = {k: v for k, v in disc.items() if k != 'PS3_GAME/USRDIR/cfg.sdat'}; write(R / 'gone/Made Up.iso', M.iso(gone)); line = find.Finder(N, R / 'gone', R / 'nobody', only_here=True).look()['game']; ok('a needed file is missing: said when looked at', line.state == find.BAD and 'cfg.sdat' in line.text, (line.state, line.text))
    # and at the copying itself, when the disc was looked at by other rules
    class N2(G): DISC_NEEDED = ('PS3_GAME/USRDIR/D3/BIG3.DAT',)
    p = parts(); p['game'] = parts(R / 'less')['game']; J = R / 'needed gone'
    try: build.Install(N2, B, J, p, lambda *a: None, lambda: False, LOG.append, 4, False).run(); ok('a needed file is missing: not installed', False, 'it went through')
    except build.No as e: ok('a needed file is missing: not installed', 'BIG3' in str(e) and not (J / 'files.json').exists(), str(e))
    # one file that a copy may hold in one piece or in two: either form will do, half of one will not, nor a wrong size; the message names the file
    big, whole_ = 'PS3_GAME/USRDIR/D3/BIG3.DAT', disc['PS3_GAME/USRDIR/D3/BIG3.DAT']; h = len(whole_) // 2; two = {big + '.66600': whole_[:h], big + '.66601': whole_[h:]}
    class N3(G): DISC_FORMS = (((big, len(whole_)),), tuple((k, len(v)) for k, v in two.items())),
    for i, (what, more, says) in enumerate([('in one piece', {big: whole_}, ''), ('in two pieces', two, ''), ('not there', {}, 'BIG3.DAT is missing'), ('a piece is missing', {big + '.66600': whole_[:h]}, 'BIG3.DAT.66601 is missing'), ('cut off', {big: whole_[:-1]}, 'BIG3.DAT has another size'), ('a piece is cut off', two | {big + '.66601': whole_[h:-1]}, 'BIG3.DAT.66601 has another size'), ('small letters', {big.replace('BIG3.DAT', 'big3.dat'): whole_}, '')]):
        w = R / f'forms{i}'; write(w / 'i/Made Up.iso', M.iso(less | more)); [write(w / 'f/copy' / k, v) for k, v in (less | more).items()]
        for kind in 'if': line = find.Finder(N3, w / kind, R / 'nobody', only_here=True).look()['game']; ok(f'a file {what}, {"image" if kind == "i" else "folder"}', line.state == (find.BAD if says else find.OK) and says in line.text, (line.state, line.text))
        p = parts(); p['game'] = find.Finder(G, w / 'f', R / 'nobody', only_here=True).look()['game']; J = w / 'to'
        if says:
            try: build.Install(N3, B, J, p, lambda *a: None, lambda: False, LOG.append, 4, False).run(); ok(f'a file {what}: not installed', False, 'it went through')
            except build.No as e: ok(f'a file {what}: not installed', says in str(e) and not (J / 'files.json').exists(), str(e))
finally: pass                                                          # the folder is deleted by the parent (limit.py), also when this is ended
print(n, 'checked,', bad, f'wrong, {time.time() - t0:.0f} s; one installation {whole_time:.1f} s'); sys.exit(bool(bad))
