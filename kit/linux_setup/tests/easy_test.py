"""easy_test.py LLVM [--only WORD]     the easy setup: copies that are unlocked already, as a folder, an image and in every way that tools write them; locked and changed ones; what is missing and how it comes; no internet, half a download; another of our games on the same device. A made-up game whose programs have the
formats of the console's, a made-up RPCS3 that counts its starts, the real compiler on some small files, and a server on this device. For each part easy_mutants.py puts mistakes in"""
import hashlib, http.server, json, os, shutil, subprocess, sys, tempfile, threading, time
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path[:0] = [str(H.parent / 'engine'), str(H)]
import made_up as M, made_game as MG
LLVM = Path(sys.argv[1]).resolve(); only = sys.argv[sys.argv.index('--only') + 1] if '--only' in sys.argv else ''; R = Path(tempfile.mkdtemp(prefix='easy test ')); n = bad = 0; PARTS = []
def ok(what, x, more=''):
    global n, bad
    n += 1
    if not x: bad += 1; print('WRONG', what, '|', str(more)[-700:])
def part(f): PARTS.append(f); return f
# ---- the game: two programs of the disc, a library. Locked as made_game.FAKE locks; the made-up RPCS3 undoes that
sys.path.insert(0, str(H.parents[1] / 'tools')); from program_frame import frame
MAIN, SECOND, LIB = M.program('one'), M.program('two'), M.library(); sha = lambda b: hashlib.sha1(b).hexdigest(); lock = MG.lock; U = 'PS3_GAME/USRDIR/'
GAME = f'''from pathlib import Path
import sys; was = sys.path[:]; sys.path.append({str(H)!r}); import made_game as m; sys.path[:] = was
globals().update({{k: getattr(m.G, k) for k in dir(m.G) if k[0] != "_"}})
PROGRAM = "made-up"; UPDATE = None; UPDATE_SAMPLE = PACKAGES = (); version_of = lambda u: '1.00'; EBOOT = {{'1.00': {sha(MAIN)!r}}}; CHANGES = {{'1.00': 'a.txt'}}; SAMPLE = (('{U}EBOOT.BIN', {len(lock(MAIN))}), ('{U}second.self', {len(lock(SECOND))})); DISC_NEEDED = ('PS3_GAME/PARAM.SFO', '{U}EBOOT.BIN', '{U}second.self', '{U}big.dat')
DISC_NAMES = [({len(lock(MAIN))}, '{U}EBOOT.BIN'), ({len(lock(SECOND))}, '{U}second.self'), (90000, '{U}big.dat')]; FRAMES = {{{sha(MAIN)!r}: {chr(10).join(frame(MAIN))!r}, {sha(SECOND)!r}: {chr(10).join(frame(SECOND))!r}}}
def encrypted(v): return [(('disc', '{U}EBOOT.BIN'), 'EBOOT.BIN', 'EBOOT.elf', 'exe/v1.00/EBOOT.elf', {sha(MAIN)!r}, 'program'), (('disc', '{U}second.self'), 'second.self', 'second.elf', 'exe/v1.00/second.elf', {sha(SECOND)!r}, 'program'), (('system', 'sys/external/libsre.sprx'), 'libsre.sprx', 'libsre.prx', 'exe/fw/libsre.prx', {sha(LIB)!r}, 'library')]
def rounds(v): return [[['{{py}}', 'tools/scan/make.py', 'exe/v1.00/EBOOT.elf', 'a.txt']]]
SAVE = None
'''
STARTS = R / 'starts.txt'; FAKE = '''#!/usr/bin/env python3
import os, sys
from pathlib import Path
a = sys.argv[1:]
if a == ['--appimage-extract']: p = Path('squashfs-root/AppRun'); p.parent.mkdir(parents=True); p.write_text(Path(sys.argv[0]).read_text()); p.chmod(0o755); sys.exit()
own = Path(os.environ['HOME']); assert own.name == 'own'; print('RPCS3 v0.0.44-20783-made up')
with open(%r, 'a') as f: f.write(' '.join(x.rpartition('/')[2] for x in a) + '\\n')
if a[0] == '--decrypt':
    asks = Path(%r)
    for f in a[1:]:
        if asks.is_file() and (w := asks.read_text().split())[0] == f:
            line = sys.stdin.readline().strip(); d = own / 'rpcs3/log'; d.mkdir(parents=True, exist_ok=True); [(d / n).write_text('it was told ' + line) for n in ('RPCS3.log', 'RPCS3.log.gz', 'TTY.log')]; print('it was told', line)
            with open(%r, 'a') as s: s.write('told right\\n' if line == w[1] else 'told wrong\\n')
            if w[2:] == ['hang']: import time; time.sleep(600)
            if line != w[1] or len(w) > 2: sys.exit(1)
        else:
            with open(%r, 'a') as s: s.write('told nothing\\n' if sys.stdin.read() == '' else 'told something\\n')
    for f in a[1:]: b = Path(f).read_bytes(); out = {'EBOOT.BIN': 'EBOOT.elf', 'second.self': 'second.elf', 'starter.self': 'starter.elf', 'libsre.sprx': 'libsre.prx'}[f]; b[:4] == b'SCE\\0' and Path(out).write_bytes(bytes(x ^ 0x33 for x in b[4:]))
elif '--installfw' in a: d = own / 'rpcs3/dev_flash'; (d / 'sys/external').mkdir(parents=True); (d / 'vsh/etc').mkdir(parents=True); (d / 'vsh/etc/version.txt').write_text('release:04.9300:\\n'); [(d / 'sys/external' / (n + '.sprx')).write_bytes(b'SCE\\0' + bytes(x ^ 0x33 for x in bytes.fromhex(%r))) for n in ('libsre', 'libspurs_jq')]
''' % (str(STARTS), str(R / 'asks.txt'), str(R / 'told.txt'), str(R / 'told.txt'), LIB.hex())
def disc(main=None, second=None, title='ABCD12345'): return {'PS3_DISC.SFB': M.sfb(title), 'PS3_GAME/PARAM.SFO': M.sfo(TITLE_ID=title, TITLE='Made Up'), U + 'EBOOT.BIN': lock(MAIN) if main is None else main, U + 'second.self': lock(SECOND) if second is None else second, U + 'big.dat': bytes(90000)}
def lay(d, files):
    for k, b in files.items(): MG.write(d / k, b)
    return d
B = MG.lay_bin(R, LLVM); E = B / 'engine'; shutil.copytree(H.parent / 'engine', E, dirs_exist_ok=True); MG.write(B / 'game/game.py', GAME)
# an RPCS3 that is a script: for this test a file with the word in it counts as an AppImage
MG.write(E / 'rpcs3.py', (E / 'rpcs3.py').read_text('utf8').replace('def is_appimage(p):\n', "def is_appimage(p):\n    if open(p, 'rb').read(22) == b'#!/usr/bin/env python3': return True\n", 1).replace('def whole(p):', "def whole(p):\n    if open(p, 'rb').read(22) == b'#!/usr/bin/env python3': return Path(p).stat().st_size == %d\ndef whole_(p):" % len(FAKE), 1))
def app(*a, home=None, env=None, here=False):
    h = home or R / 'nobody'; h.mkdir(exist_ok=True); STARTS.write_text(''); r = subprocess.run([sys.executable, '-B', str(E / 'app.py'), *map(str, a), *(['--here'] if here else [])], env=dict(PATH='/usr/bin:/bin', HOME=str(h), LANG='C.UTF-8', XDG_DATA_HOME=str(h / 'share')) | (env or {}), capture_output=True, text=True, timeout=200); return r
def look(d, *a, **k): r = app('--look', '--folder', d, '--to', R / 'nowhere', *a, **k); return json.loads(r.stdout) if r.stdout[:1] == '{' else dict(game=dict(state='?', text=r.stdout + r.stderr, more=''), lacks=['?'], could_get=[])
def install(d, name, *a, **k): to = R / 'to' / name; r = app('--install', '--folder', d, '--to', to, '--no-steam', '--no-shaders', '--jobs', '4', *a, **k); return to, r
def right(what, to, r, starts):
    x = {p: (to / 'data/exe' / p).read_bytes() if (to / 'data/exe' / p).is_file() else b'' for p in ('v1.00/EBOOT.elf', 'v1.00/second.elf', 'fw/libsre.prx')}; ok(f'{what}: installed', r.returncode == 0 and (to / 'files.json').is_file(), r.stdout + r.stderr); ok(f'{what}: the programs are those that RPCS3 makes, to the byte', list(x.values()) == [MAIN, SECOND, LIB], [len(v) for v in x.values()]); s = STARTS.read_text().split('\n')[:-1]; ok(f'{what}: RPCS3 was started {starts} times', len(s) == starts, s)
WAYS = {'plain': lambda s: M.program(s), 'another tool': lambda s: M.program(s, shift=0x3000, no_sections=True, zeros=7, tail=b'made by a tool'), 'debug': lambda s: M.debug_self(M.program(s)), 'debug apart': lambda s: M.debug_self(M.program(s), True), 'debug packed': lambda s: M.debug_self(M.program(s), True, True)}
@part
def unlocked():
    for w, f in WAYS.items():
        for kind in ('folder', 'image'):
            files = disc(f('one'), f('two')); d = lay(R / 'open' / f'{w} {kind}', {f'My copy/{k}': v for k, v in files.items()} if kind == 'folder' else {'Made Up.iso': M.iso(files)}); MG.write(d / 'libsre.prx', LIB); l = look(d, here=True); what = f'{w}, {kind}'
            ok(f'{what}: nothing is missing, nothing is fetched', l['lacks'] == l['could_get'] == [] and l['game']['state'] == 'ok' and l['system']['state'] == 'ok' and 'unlocked already' in l['system']['text'], l)
            if w in ('another tool', 'debug packed') or kind == 'image' and w == 'plain': to, r = install(d, what, here=True); right(what, to, r, 0)
    to, r = install(R / 'open/plain image', 'plain, image', '--repair', here=True); right('repaired', to, r, 0)
    d = lay(R / 'by itself', {'Made Up.iso': M.iso(disc()), 'EBOOT.elf': MAIN, 'x/second.elf': WAYS['another tool']('two'), 'libsre.sprx': LIB}); l = look(d, here=True); ok('a locked disc and the unlocked files beside it', l['lacks'] == [], l); right('files beside it', *install(d, 'beside', here=True), 0)
    d = lay(R / 'by itself 2', {'Made Up.iso': M.iso(disc()), 'EBOOT.elf': MAIN, 'libsre.sprx': LIB}); l = look(d, here=True); ok('one of them is missing: RPCS3 is needed, the system software not', l['lacks'] == ['rpcs3'] == l['could_get'], l); MG.write(d / 'rpcs3-made.AppImage', FAKE); right('RPCS3 alone, for one file', *install(d, 'one file', here=True), 1)
    d = lay(R / 'newer', {'Made Up.iso': M.iso(disc(MAIN, SECOND)), 'libsre.prx': M.library(0x493000)}); right('the library of another number', *install(d, 'newer', here=True), 0); MG.write(d / 'libsre.prx', M.library(change=True)); l = look(d, here=True); ok('a library of another make or a changed one: a warning that holds for both', l['system']['state'] == 'warn' and l['lacks'] == [] and 'from another version than' in l['system']['text'] + l['system']['more'] and 'or changed' in l['system']['text'] + l['system']['more'], l['system']); MG.write(d / 'PS3UPDAT.PUP', M.pup('4.93')); l = look(d, here=True); ok('with the tested system software beside it: that is taken', l['system']['state'] == 'ok' and l['system']['text'].startswith('Version 4.93') and l['lacks'] == ['rpcs3'], l)
@part
def locked():
    f = {f'c/{k}': v for k, v in disc().items()}; noise = {k: (M.noise(k, len(v)) if k.startswith('c/PS3_GAME') and not k.endswith('.SFO') else v) for k, v in f.items()}
    for what, files in (('image', {'Made Up.iso': M.iso(disc(), hide=True)}), ('folder', noise)):
        l = look(lay(R / f'locked {what}', files), here=True); ok(f'a locked {what}: one plain sentence', l['game']['state'] == 'bad' and 'is encrypted. A decrypted copy of your disc is needed' in l['game']['text'] and 'game' in l['lacks'], l['game'])
@part
def wrong():
    for what, files, word in (('patched', disc(M.program('one', change=0x3000)), 'changed (patched)'), ('patched at its end', disc(M.program('one', more=b'\1\2')), 'changed (patched)'), ('patched debug SELF', disc(M.debug_self(M.program('one', change=0x3000))), 'changed (patched)'), ('the second one', disc(None, M.program('two', change=9999)), 'second.self here is unlocked already'), ('another region', disc(MAIN, SECOND, 'ABCE99999'), 'another edition'), ('a damaged program', disc(MAIN[:9000]), 'changed (patched)')):
        for kind in ('folder', 'image'): l = look(lay(R / 'wrong' / f'{what} {kind}', {f'c/{k}': v for k, v in files.items()} if kind == 'folder' else {'Made Up.iso': M.iso(files)}), here=True); ok(f'{what}, {kind}: said, and it stops', l['game']['state'] == 'bad' and word in l['game']['text'] and 'game' in l['lacks'], l['game'])
    for kind in ('folder', 'image'): f = disc(MAIN + bytes(70 << 20)); l = look(lay(R / 'huge' / kind, {f'c/{k}': v for k, v in f.items()} if kind == 'folder' else {'Made Up.iso': M.iso(f)}), here=True); ok(f'an unlocked program longer than any of the console, {kind}: said, no error', l['game']['state'] == 'bad' and 'changed (patched)' in l['game']['text'], l['game'])
    d = R / 'wrong/patched folder'; to, r = install(d, 'patched', '--game', d / 'c', here=True); ok('nor by hand', r.returncode == 3 and not (to / 'files.json').exists(), r.stdout[-300:])
@part
def second_game():
    h = R / 'home two'; O = h / 'Games/OtherGame'; MG.write(O / 'start.sh', ''); MG.write(O / 'other', ''); MG.write(O / 'data/exe/system/libsre.prx', LIB); J = {'version': '1', 'program': 'other', 'files': {'other': [0, 0], 'data/exe/system/libsre.prx': [len(LIB), 0]}}; MG.write(O / 'files.json', json.dumps(J)); d = lay(R / 'second', {'Made Up.iso': M.iso(disc())}); before = {p: p.read_bytes() for p in O.rglob('*') if p.is_file()}
    l = look(d, home=h); ok('the library of our other game: only RPCS3 is missing', l['lacks'] == ['rpcs3'] and l['system']['state'] == 'ok' and 'OtherGame' in l['system']['at'], l); MG.write(h / 'Downloads/other game/Downloaded/rpcs3-made.AppImage', FAKE); l = look(d, home=h); ok('the RPCS3 that its setup has brought', l['lacks'] == [] and l['rpcs3']['state'] == 'ok', l); right('with both', *install(d, 'second', home=h), 2); ok('the other game is as it was', {p: p.read_bytes() for p in O.rglob('*') if p.is_file()} == before)
    MG.write(d / 'libsre.prx', M.library(change=True)); l = look(d, home=h); ok('a tested one of our other game goes before an untested one beside the copy', l['system']['state'] == 'ok' and 'OtherGame' in l['system']['at'], l['system']); (d / 'libsre.prx').unlink()
    MG.write(O / 'data/exe/system/libsre.prx', M.library(change=True)); l = look(d, home=h); ok('one of another make is not taken', 'system' in l['lacks'], l['system']); MG.write(O / 'data/exe/system/libsre.prx', LIB); l = look(d, home=h, here=True); ok('looking only here finds neither', l['lacks'] == ['rpcs3', 'system'], l['lacks'])
@part
def handed():                                                         # a program that another one starts (STARTED_BY): the 16 bytes come out of the player's own file, go to RPCS3, and are nowhere afterwards. Without the line in game.py nobody gets there
    S = M.program('starter'); line = S[0x10040:0x10050].hex(); told, asks = R / 'told.txt', R / 'asks.txt'; files = lambda st=None: disc() | {U + 'starter.self': lock(S) if st is None else st}; asks.write_text('EBOOT.BIN ' + line)
    def run(what, f, started=True, there=()):
        MG.write(B / 'game/game.py', GAME + (f"STARTED_BY = {{'exe/v1.00/EBOOT.elf': (('disc', '{U}starter.self'), 'starter.self', 'starter.elf', 0x20040)}}\n" if started else '')); told.write_text(''); d = lay(R / 'handed' / what, {'Made Up.iso': M.iso(f), 'libsre.prx': LIB, 'rpcs3-made.AppImage': FAKE}); to, r = install(d, 'handed ' + what, '--repair', here=True); return to, r, told.read_text().split('\n')[:-1]
    def nowhere(what, to, r): b = [str(p) for root in (to, R / 'nobody', Path(tempfile.gettempdir())) for p in Path(root).rglob('*') if p.is_file() and not p.is_symlink() and p not in (asks,) and R / 'handed' not in p.parents and p.suffix != '.AppImage' for x in [p.read_bytes()] if line.encode() in x.lower()] if to.is_dir() else []; ok(f'{what}: the bytes are in no file and in no word', not b and line not in r.stdout + r.stderr and 'it was told' not in r.stdout + r.stderr, b or r.stdout[-400:])
    to, r, t = run('locked', files()); right('handed over', to, r, 3); ok('the starter first, then the program with its line, and nobody else is told anything', t == ['told nothing', 'told right', 'told nothing'], t); nowhere('handed over', to, r)
    for w, f in (('open', S), ('debug', M.debug_self(S, True))): to, r, t = run(f'starter {w}', files(f)); right(f'the starter is unlocked already ({w})', to, r, 2); ok(f'and RPCS3 does not get it ({w})', t == ['told right', 'told nothing'], t); nowhere(f'starter {w}', to, r)
    to, r, t = run('game open', files() | {U + 'EBOOT.BIN': MAIN}); right('the program is unlocked already', to, r, 1); ok('then nothing is handed to anybody', t == ['told nothing'], t); nowhere('game open', to, r)
    to, r, t = run('another starter', files(lock(M.program('x')))); ok('another starter: said, nothing is made', r.returncode and t[-1:] == ['told wrong'] and not (to / 'files.json').exists(), (t, r.stdout[-300:])); nowhere('another starter', to, r)
    asks.write_text(f'EBOOT.BIN {line} then nothing'); to, r, t = run('fails', files()); ok('RPCS3 was told and makes nothing: said, without its words', r.returncode and t[-1:] == ['told right'], (t, r.stdout[-300:])); nowhere('fails', to, r)
    # killed while RPCS3 has the 16 bytes: what it noted is there, and the next start of a setup takes it away before anything is pressed, also one that only looks
    asks.write_text(f'EBOOT.BIN {line} hang'); d = lay(R / 'handed/killed', {'Made Up.iso': M.iso(files()), 'libsre.prx': LIB, 'rpcs3-made.AppImage': FAKE}); to = R / 'to/killed'; told.write_text(''); h = R / 'nobody'; e_ = dict(PATH='/usr/bin:/bin', HOME=str(h), LANG='C.UTF-8', XDG_DATA_HOME=str(h / 'share')); notes = lambda: [p for p in (to / '~setup').rglob('*') if p.is_file() and line.encode() in p.read_bytes().lower()]
    p = subprocess.Popen([sys.executable, '-B', str(E / 'app.py'), '--install', '--folder', str(d), '--to', str(to), '--no-steam', '--no-shaders', '--here'], env=e_, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); t0 = time.time()
    while time.time() - t0 < 60 and 'told right' not in told.read_text(): time.sleep(.05)
    look2 = lambda: subprocess.run([sys.executable, '-B', str(E / 'app.py'), '--look', '--here', '--folder', str(d), '--to', str(to)], env=e_, capture_output=True, text=True, timeout=60)
    was = notes(); ok('while it works there the notes of RPCS3 lie in our own folder', was and all('rpcs3/own' in str(x) for x in was), was); look2(); ok('another setup that only looks takes nothing away from one that is at work', notes() == was, notes()); p.kill(); p.wait(); time.sleep(.3); MG.write(to / '~setup/keep me', b'x'); other = R / 'to/of another'; MG.write(other / 'start.sh', ''); MG.write(other / 'other', ''); MG.write(other / 'files.json', json.dumps(dict(program='other', files={'other': [0, 0]}))); MG.write(other / '~setup/rpcs3/in/x', b'theirs')
    ok('killed: they are still there', notes() == was); look2(); ok('the next start of a setup takes them away', not notes() and not (to / '~setup/rpcs3/in').exists() and (to / '~setup/keep me').exists(), notes()); subprocess.run([sys.executable, '-B', str(E / 'app.py'), '--look', '--here', '--folder', str(d), '--to', str(other)], env=e_, capture_output=True, timeout=60); ok('nothing is taken out of the folder of another game', (other / '~setup/rpcs3/in/x').exists())
    asks.unlink(); to, r, t = run('no line', files(), started=False); right('a game that does not ask for it', to, r, 2); ok('nothing is handed to anybody', t == ['told nothing'] * 2, t); MG.write(B / 'game/game.py', GAME)
@part
def instead():                                                        # the program in a second place (INSTEAD): some copies have a file of somebody else where it should be
    MG.write(B / 'game/game.py', GAME + f"INSTEAD = {{'{U}EBOOT.BIN': ({len(lock(MAIN))}, 'ORIG/EBOOT.BIN')}}\n"); foreign = lock(M.program('foreign') + bytes(999))
    for what, one, two, n in (('locked', foreign, lock(MAIN), 2), ('unlocked', foreign, M.program('one', shift=0x3000, no_sections=True), 1), ('foreign unlocked', M.debug_self(M.program('foreign')), MAIN, 1), ('untouched', lock(MAIN), foreign, 2), ('untouched, unlocked', MAIN, lock(M.program('z')), 1)):
        for kind in ('folder', 'image'):
            f = disc(one) | {'ORIG/EBOOT.BIN': two}; d = lay(R / 'instead' / f'{what} {kind}', ({f'c/{k}': v for k, v in f.items()} if kind == 'folder' else {'Made Up.iso': M.iso(f)}) | {'libsre.prx': LIB, 'rpcs3-made.AppImage': FAKE}); right(f'the program in a second place, {what}, {kind}', *install(d, f'instead {what} {kind}', here=True), n)
    MG.write(B / 'game/game.py', GAME)
@part
def two_copies():                                                     # of different kinds: the one that is taken is the one that can be installed with what is there
    SHUT, OPEN_ = {k: v for k, v in disc().items()}, disc(MAIN, SECOND); c = lambda f, at='My copy': {f'{at}/{k}': v for k, v in f.items()}
    for what, files, at, lacks in (('the locked one near', c(SHUT) | {'x/y/Made Up.iso': M.iso(OPEN_)}, 'x/y/Made Up.iso', []), ('the open one near', c(OPEN_) | {'x/y/Made Up.iso': M.iso(SHUT)}, 'My copy', []), ('a locked folder beside an open image', c(SHUT, 'x/My copy') | {'x/Made Up.iso': M.iso(OPEN_)}, 'x/Made Up.iso', []), ('an open folder beside a locked image', c(OPEN_, 'x/My copy') | {'x/Made Up.iso': M.iso(SHUT)}, 'x/My copy', []),
                                     ('with RPCS3 the nearest', c(SHUT) | {'x/y/Made Up.iso': M.iso(OPEN_), 'rpcs3-made.AppImage': FAKE}, 'My copy', [])):
        d = lay(R / 'two copies' / what, files | {'libsre.prx': LIB}); l = look(d, here=True); ok(f'two copies, {what}', l['game']['at'] == str(d / at) and l['lacks'] == lacks, (l['game'], l['lacks'])); right(f'two copies, {what}', *install(d, f'two copies {what}', here=True), 2 if 'RPCS3' in what else 0)
    NEW = M.program('new'); u = lambda b: {'PARAM.SFO': M.sfo(TITLE_ID='ABCD12345', APP_VER='01.02', CATEGORY='GD'), 'USRDIR/EBOOT.BIN': b}; MG.write(B / 'game/game.py', GAME + f"UPDATE = '1.02'; UPDATE_SAMPLE = (('USRDIR/EBOOT.BIN', {len(lock(NEW))}),); EBOOT = {{'1.00': {sha(MAIN)!r}, '1.02': {sha(NEW)!r}}}; version_of = lambda u: '1.02' if u else '1.00'; encrypted = (lambda f: lambda v: [(('update', 'USRDIR/EBOOT.BIN'), *x[1:4], {sha(NEW)!r}, x[5]) if v == '1.02' and x[1] == 'EBOOT.BIN' else x for x in f(v)])(encrypted)\n")
    for what, near, deep, at in (('the locked one near', lock(NEW), NEW, 'b/c/u'), ('the open one near', NEW, lock(NEW), 'a/u')): d = lay(R / 'two updates' / what, c(OPEN_) | c(u(near), 'a/u') | c(u(deep), 'b/c/u') | {'libsre.prx': LIB}); l = look(d, here=True); ok(f'two updates, {what}', l['update']['at'] == str(d / at) and l['lacks'] == [], (l['update'], l['lacks']))
    MG.write(B / 'game/game.py', GAME)
@part
def by_hand():                                                        # one file of the system software, chosen by hand: the others are looked for beside it, and what is missing is named
    pic = b'made up, not encrypted' * 20; MG.write(B / 'game/game.py', GAME + f"encrypted = (lambda f: lambda v: f(v) + [(('system', 'sys/external/sound.pic'), 'sound.pic', 'sound.pic', 'exe/fw/sound.pic', {sha(pic)!r}, 'data')])(encrypted)\n"); c = {'Made Up.iso': M.iso(disc(MAIN, SECOND))}
    for what, files, state, word, lacks in (('both there', {'libsre.sprx': LIB, 'sound.pic': pic}, 'ok', 'libsre.sprx, sound.pic: unlocked already', []), ('one is missing', {'libsre.sprx': LIB}, 'bad', 'One file of the PS3 system software is missing: sound.pic', ['rpcs3', 'system']), ('one is another file', {'libsre.sprx': LIB, 'sound.pic': pic[:-1]}, 'bad', 'is missing: sound.pic', ['rpcs3', 'system']), ('still locked', {'libsre.sprx': lock(LIB), 'sound.pic': pic}, 'bad', 'still locked', ['rpcs3', 'system']), ('another version', {'libsre.sprx': M.library(change=True), 'sound.pic': pic}, 'warn', 'from another version than 4.93, or changed', [])):
        d = lay(R / 'by hand' / what / 'game', c); s = lay(R / 'by hand' / what / 'files', files); l = look(d, '--system', s / 'libsre.sprx', here=True); ok(f'by hand, {what}', l['system']['state'] == state and word in l['system']['text'] and l['lacks'] == lacks, (l['system'], l['lacks']))
    MG.write(B / 'game/game.py', GAME)
@part
def data_file():                                                      # a data file (SDAT) of the disc that is unlocked already: no program, and shorter than the locked one
    sdat = b'<?xml made up' + bytes(range(200)); n = U + 'cfg.sdat'; more = [(('disc', n), 'cfg.sdat', 'cfg.sdat.unedat', 'exe/cfg', sha(sdat), 'program')]; held = len(lock(sdat)) + 340
    MG.write(B / 'game/game.py', GAME + f"SAMPLE += (('{n}', {held}),); DISC_NAMES += [({held}, '{n}')]; encrypted = (lambda f: lambda v: f(v) + {more!r})(encrypted)\n")
    for what, b, good in (('unlocked', sdat, True), ('cut', sdat[:-5], False), ('changed', sdat[:-5] + b'wrong', False)):
        for kind in ('folder', 'image'):
            f = disc(MAIN, SECOND) | {n: b}; d = lay(R / 'data_file' / f'{what} {kind}', ({f'c/{k}': v for k, v in f.items()} if kind == 'folder' else {'Made Up.iso': M.iso(f)}) | {'libsre.prx': LIB, 'rpcs3-made.AppImage': FAKE}); to, r = install(d, f'data file {what} {kind}', here=True); x = to / 'data/exe/cfg'
            ok(f'a data file of the disc, {what}, {kind}', (r.returncode == 0 and x.read_bytes() == sdat) if good else (r.returncode and 'cfg.sdat has another size' in r.stdout + r.stderr and not x.exists()), r.stdout + r.stderr)
    MG.write(B / 'game/game.py', GAME)
class Server(http.server.BaseHTTPRequestHandler):
    files, most, asked = {}, None, []
    def log_message(self, *a): pass
    def do_GET(self):
        b = self.files.get(self.path[1:]); q = self.headers.get('Range'); self.asked.append((self.path[1:], q)); self.close_connection = True
        if b is None: self.send_error(404); return
        at = int(q[6:-1]) if q else 0; self.send_response(206 if q else 200); self.send_header('Content-Length', str(len(b) - at)); self.end_headers()
        try: self.wfile.write(b[at:] if Server.most is None else b[at:max(at, Server.most)])
        except OSError: pass
@part
def fetched():
    web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server); threading.Thread(target=web.serve_forever, daemon=True).start(); pup = M.pup('4.93', 400000); Server.files = {'rpcs3-made.AppImage': FAKE.encode(), 'PS3UPDAT.PUP': pup}; one = lambda what, f, b: dict(what=what, source='its maker', url=f'http://nowhere.invalid/{f}', file=f, bytes=len(b), sha256=hashlib.sha256(b).hexdigest())
    MG.write(B / 'game/game.py', GAME + f'PARCELS = dict(rpcs3=[{one("RPCS3", "rpcs3-made.AppImage", FAKE.encode())!r}], system=[{one("PS3 system software", "PS3UPDAT.PUP", pup)!r}], update=[])\n'); off, on = dict(PORT_FETCH_FROM='http://127.0.0.1:9/'), dict(PORT_FETCH_FROM=f'http://127.0.0.1:{web.server_port}/'); d = lay(R / 'fetch', {'Made Up.iso': M.iso(disc())})
    l = look(d, here=True); ok('locked programs: both are missing, and both can be got', l['lacks'] == l['could_get'] == ['rpcs3', 'system'] and l['system']['text'] == 'One file of the PS3 system software is missing: libsre.sprx.', l); to, r = install(d, 'fetch', '--download', here=True, env=off); ok('no internet: which file, by hand, and it goes on', r.returncode == 1 and all(w in r.stdout for w in ('RPCS3 could not be brought', 'By hand: http://nowhere.invalid/rpcs3-made.AppImage, put into the folder with your game', 'goes on where it stopped')) and not (to / 'files.json').exists(), r.stdout)
    Server.most = 150000; to, r = install(d, 'fetch', '--download', here=True, env=on); p = d / 'Downloaded/PS3UPDAT.PUP.part'; ok('half a download: it stays, and is no PS3UPDAT.PUP', r.returncode == 1 and p.is_file() and p.stat().st_size == 150000 and not (to / 'files.json').exists() and 'By hand: http://nowhere.invalid/PS3UPDAT.PUP' in r.stdout, r.stdout); Server.most = None; Server.asked.clear(); to, r = install(d, 'fetch', '--download', here=True, env=on); ok('it goes on where it stopped', Server.asked == [('PS3UPDAT.PUP', 'bytes=150000-')], Server.asked); right('and is installed by itself', to, r, 4)
    d = lay(R / 'fetch 2', {'Made Up.iso': M.iso(disc()), 'libsre.prx': LIB}); Server.asked.clear(); to, r = install(d, 'fetch 2', '--download', here=True, env=on); ok('with the library there only RPCS3 is brought', Server.asked == [('rpcs3-made.AppImage', None)], Server.asked); right('and is enough', to, r, 2); web.shutdown()
try:
    for f in PARTS:
        if not only or only == f.__name__: f()
finally: shutil.rmtree(R, ignore_errors=True)
print(n, 'checked,', bad, 'wrong'); sys.exit(bool(bad))
