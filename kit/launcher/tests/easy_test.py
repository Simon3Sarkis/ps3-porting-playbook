"""The easy setup: what is unlocked already is known by itself, what is missing comes after one yes, and each line says found, missing or not needed. The order's ten proofs, with a made-up game (easy_made.py).
  python launcher/tests/easy_test.py RELEASE RELEASE_WITH_UPDATE OUT [--real RPCS3.7z PS3UPDAT.PUP] [--only WORD] [--pictures] [--started RELEASE fake_rpcs3.exe]
RELEASE: a release folder with the program of the made-up game (easy_made.py), the second one with that of its variant "update". Hidden windows, no sound, nothing goes to the internet.
--started: a third release, with the program of the variant "started", and the made-up RPCS3 of the kit's tests.
--real: the two real downloads, served from this PC: the whole way from INSTALL through the yes to the end of the downloads (RPCS3 is really unpacked then)."""
import http.server, os, re, shutil, socketserver, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import made_up as m, easy_made as e
sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; real = only = None; pictures = '--pictures' in a; a = [x for x in a if x != '--pictures']
if '--real' in a: i = a.index('--real'); real = [Path(x).resolve() for x in a[i + 1:i + 3]]; del a[i:i + 3]
if '--only' in a: i = a.index('--only'); only = a[i + 1]; del a[i:i + 2]
started = None
if '--started' in a: i = a.index('--started'); started = [Path(x).resolve() for x in a[i + 1:i + 3]]; del a[i:i + 3]
if len(a) != 3: sys.exit(__doc__)
PLAIN, WITH_UPDATE, O = (Path(x).resolve() for x in a); ON, AFTER, OFF = 'install is on\n', 'install is on, after a download', 'install is off'; GAME, UPDATE, RPCS3, SYSTEM = range(4)
def start(name, line, release=PLAIN, more={}, data=None):
    d = O / name; d.mkdir(parents=True, exist_ok=True); data = data or d / 'data'; log = data / 'logs/setup.txt'; log.unlink(missing_ok=True)
    r = subprocess.run([str(release / 'Twisted Metal.exe'), '--hidden', '--root', str(release), '--data', str(data), *line], timeout=170, capture_output=True, env=dict(os.environ, **{'TMX_SOUND': '0', 'TMX_LOOK_ONLY_HERE': '1', 'TMX_HIDDEN_WINDOW': '1', 'TEMP': str(d), 'TMP': str(d)}, **more))
    return r.returncode, (r.stdout + r.stderr).decode('utf8', 'replace').replace('\r\n', '\n'), (log.read_text('utf8') if log.exists() else '').replace('\r\n', '\n')
def window(name, script, **more): d = O / name; d.mkdir(parents=True, exist_ok=True); [x.unlink() for x in d.glob('*.png')]; return start(name, ['--snap', str(d), '--theme', 'dark', '--screen', '96,1920,1032', '--setup-choices', '=|=|=|', '--setup-script', script], **more)[2]
def look(case, tail='say; close', name=None, **more): return window(name or case, f'look {(O / "made" / case).as_posix()}; {tail}', **more)
def state(log, slot): v = re.findall(rf'line {slot}: (.*?): (found|missing|not needed|not here|cannot be used) \| (.*?) \| (.*)', log); return v[-1] if v else ('', '', '', '')
def prepare(name, case, *more, release=PLAIN, env={}): return start(name, ['--prepare', '--folder', str(O / 'made' / case), *more], release, env)
def lies(name, file): f = O / name / 'data/exe' / file; return e.sha1(f.read_bytes()) if f.exists() else ''
BAD = []; DONE = []
def want(name, what, ok, more=''):
    DONE.append(name)
    if not ok: BAD.append(name); print(f'WRONG: {name}: {what}   {str(more)[-900:]}')
def made(name, fill):
    d = O / 'made' / name
    if not d.exists(): fill(d)
    return d
PARTS = {}
def part(f): PARTS[f.__name__] = f; return f
m.SOME = {k: v for k, v in m.SOME.items() if k.endswith('weapons.bnk')}      # the other files of the disc come from easy_made
def lib(d, b=e.LIBRARY, name='libsre.sprx'): m.put(Path(d) / name, b)
OPEN = [('elf', e.MAIN, e.SECOND), ('other_tool', e.program('one', shift=0x3000, zeros=40, tail=b'end'), e.program('two', no_sections=True)), ('debug', e.debug_self(e.MAIN), e.debug_self(e.SECOND)), ('debug_apart', e.debug_self(e.MAIN, apart=True), e.debug_self(e.SECOND, apart=True, packed=True)), ('debug_other', e.debug_self(e.program('one', shift=0x1000)), e.debug_self(e.program('two', no_sections=True), apart=True, packed=True))]
@part
def unlocked():      # 1 and 2: a decrypted folder, a decrypted .iso, a debug SELF; with the library nothing is fetched and RPCS3 is never asked for
    for n, one, two in OPEN:
        for image in (False, True):
            c = f'{n}_{"iso" if image else "folder"}'; made(c, lambda d: ((m.image(d / 'Twisted Metal.iso', inside=e.disc(one, two)) if image else m.game(d / 'Twisted Metal', inside=e.disc(one, two))), lib(d / 'more')))
            log = look(c, 'say; snap page; close' if pictures else 'say; close'); want(c, 'all is there, INSTALL is on', ON in log and 'offered' not in log, log[-1500:])
            want(c, 'the lines', [state(log, i)[1] for i in range(4)] == ['found', 'not needed', 'not needed', 'found'], [state(log, i) for i in range(4)]); want(c, 'nobody asks about decryption', 'decrypted copy' not in log and 'RPCS3 was not found' not in log, log)
            code, out, log = prepare(c + '_made', c); want(c, 'the very files that the port was made from', (lies(c + '_made', 'game/EBOOT.elf'), lies(c + '_made', 'game/second.elf'), lies(c + '_made', 'system/libsre.prx')) == (e.sha1(e.MAIN), e.sha1(e.SECOND), e.sha1(e.LIBRARY)), out + log); want(c, 'without RPCS3', 'RPCS3 ' not in out and 'unlocked already' in log, out)
@part
def loose():         # 2: the unlocked programs lie beside a copy that is still locked
    made('beside', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), m.put(d / 'unlocked/EBOOT.elf', e.MAIN), m.put(d / 'unlocked/second.elf', e.SECOND), lib(d / 'unlocked', name='libsre.prx'))); log = look('beside'); want('beside', 'nothing else is needed', ON in log and 'offered' not in log, log[-1500:])
    made('two_places', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), m.put(d / 'unlocked/EBOOT.elf', e.MAIN), m.put(d / 'unlocked/second.elf', e.SECOND), lib(d / 'elsewhere'))); log = look('two_places'); want('two_places', 'programs here, the library there', ON in log and 'offered' not in log, log[-1500:])
    code, out, log = prepare('two_places_made', 'two_places'); want('two_places', 'it is made of them', lies('two_places_made', 'game/EBOOT.elf') == e.sha1(e.MAIN) and lies('two_places_made', 'system/libsre.prx') == e.sha1(e.LIBRARY), out)
    made('one_of_two', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), m.put(d / 'unlocked/EBOOT.elf', e.MAIN), lib(d / 'elsewhere'))); log = look('one_of_two'); want('one_of_two', 'one program is still locked: RPCS3 is needed', AFTER in log and state(log, RPCS3)[1] != 'not needed' and 'offered: RPCS3' in log and 'offered: PS3' not in log, log[-1500:])
    made('half_open', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(None, e.SECOND)), lib(d))); log = look('half_open'); want('half_open', 'the first program is locked, the second not: RPCS3 is needed', AFTER in log and 'offered: RPCS3' in log and 'offered: PS3' not in log, log[-1500:])
@part
def other_version(): # the library of 4.93 is the same but for its number
    made('lib_493', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND)), lib(d, e.library(0x493000)))); log = look('lib_493'); want('lib_493', 'taken', ON in log and state(log, SYSTEM)[1] == 'found' and 'warning' not in log, log[-1500:]); prepare('lib_493_made', 'lib_493'); want('lib_493', 'made the same', lies('lib_493_made', 'system/libsre.prx') == e.sha1(e.LIBRARY))
    for n, b in (('patched', e.library(change=True)), ('patched_493', e.library(0x493000, change=True)), ('no_number', e.write_elf([(1, 0x400005, 0x100, 0, 0x2E000, b'\x38\0\0\0' * 0x1000, 0x4000, 0x80)], [], 0, kind=0xFFA4, flags=0x1000000))):
        made('lib_' + n, lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND)), lib(d, b))); log = look('lib_' + n); s = state(log, SYSTEM); want('lib_' + n, 'taken, with words that hold for another version and for a changed one', ON in log and 'not the tested ones: from another version than' in s[2] and 'or changed' in s[2] and 'not those of version' not in log, s)
        code, out, log = prepare(f'lib_{n}_made', 'lib_' + n); want('lib_' + n, 'made with it, and the log says the same', lies(f'lib_{n}_made', 'system/libsre.prx') == e.sha1(b) and 'or it was changed' in log, (out[-300:], log[-600:]))
    made('lib_or_pup', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND)), lib(d, e.library(change=True)), m.system(d / 'PS3UPDAT.PUP'), m.rpcs3(d / 'RPCS3', None))); log = look('lib_or_pup'); want('lib_or_pup', 'an untested library beside the tested system software: the tested one is taken', ON in log and 'PS3UPDAT' in log and 'it may not work' not in log, log[-1500:])
@part
def locked():        # 5: one plain sentence, in the line of the game
    inner = {**e.disc(), e.USR + 'EBOOT.BIN': e.noise('sector', len(e.disc()[e.USR + 'EBOOT.BIN']))}
    for c, image in (('locked_folder', False), ('locked_iso', True), ('locked_iso_inside', True)):      # the last one: its list of files and PARAM.SFO can be read, its programs not
        made(c, lambda d: m.image(d / 'Twisted Metal.iso', **(dict(encrypted=True) if c == 'locked_iso' else dict(inside=inner))) if image else m.game(d / 'Twisted Metal', inside={**e.disc(), e.USR + 'EBOOT.BIN': e.noise('sector', len(e.disc()[e.USR + 'EBOOT.BIN']))}))
        log = look(c, 'say; snap page; close' if pictures else 'say; close'); s = state(log, GAME); want(c, 'INSTALL is off, and nothing is downloaded for it', OFF in log and 'offered' not in log, log[-1500:]); want(c, 'one sentence', s[1] == 'cannot be used' and 'still encrypted' in s[2] and s[2].count('. ') == 0 and s[2].endswith('needed.'), s); want(c, 'what to do, in small words, and no place to get anything', 'Decrypted means' in s[3] and 'http' not in s[2] + s[3] and ' key' not in s[2] + s[3], s)
        code, out, log = prepare(c + '_made', c); want(c, 'the same for RecompLauncher', code == 2 and 'wrong-input game' in out and 'still encrypted' in out, out)
    made('locked_by_hand', lambda d: m.image(d / 'Twisted Metal.iso', encrypted=True)); d = O / 'locked_by_hand'; d.mkdir(exist_ok=True); log = start('locked_by_hand', ['--snap', str(d), '--theme', 'dark', '--screen', '96,1920,1032', '--setup-choices', str(O / 'made/locked_by_hand/Twisted Metal.iso') + '|=|=|', '--setup-script', 'say; close'])[2]; want('locked_by_hand', 'a locked image chosen by hand: nothing is offered for it', OFF in log and 'offered' not in log and 'still encrypted' in state(log, GAME)[2], log[-1500:])
@part
def wrong():         # another region; a changed program; another version
    made('region', lambda d: (m.game(d / 'Twisted Metal Europe', id='BCES01010', inside=e.disc(e.MAIN, e.SECOND)), lib(d))); log = look('region'); want('region', 'it says which edition it is, and stops', OFF in log and 'another edition' in state(log, GAME)[2] and 'BCES01010' in log and 'offered' not in log, state(log, GAME))
    for n, b in (('patched', e.program('one', change=0x3000)), ('patched_other_tool', e.program('one', change=0x3000, shift=0x1000)), ('patched_debug', e.debug_self(e.program('one', change=0x3000))), ('patched_end', e.program('one', more=b'\7' * 9)), ('cut', e.MAIN[:0x9000])):
        for image in (False, True):
            c = f'{n}_{"iso" if image else "folder"}'; made(c, lambda d: ((m.image(d / 'Twisted Metal.iso', inside=e.disc(b, e.SECOND)) if image else m.game(d / 'Twisted Metal', inside=e.disc(b, e.SECOND))), lib(d), m.rpcs3(d / 'RPCS3'))); log = look(c); s = state(log, GAME); want(c, 'changed: said plainly, and stopped', OFF in log and s[1] == 'cannot be used' and 'changed (patched)' in s[2] and 'EBOOT.BIN' in s[2] and 'offered' not in log, s)
            code, out, log = prepare(c + '_made', c); want(c, 'nothing is made of it', code == 2 and not lies(c + '_made', 'game/EBOOT.elf'), out)
    made('lib_changed', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND)), lib(d, e.noise('no library', len(e.LIBRARY))))); log = look('lib_changed'); want('lib_changed', 'what is no library does not count', ON not in log and state(log, SYSTEM)[1] != 'found', log[-1500:])
@part
def missing():       # 3: every line says what it is, with both links, and INSTALL says what it would fetch
    for c in ('only_open', 'only_locked'):
        log = look(c, 'say; snap page; press install; say; snap question; press back; say; close', name=c); want(c, 'missing is missing', [state(log, i)[1] for i in range(4)] == ['found', 'not needed', 'missing', 'missing'], [state(log, i) for i in range(4)]); want(c, 'INSTALL is on: it can bring the rest', AFTER in log, log[-1500:])
        want(c, 'the question: what, how large, from whom', 'asks: The setup downloads RPCS3 (35 MB) from its makers, github.com/RPCS3 and PS3 system software 4.93 (197 MB) from Sony, playstation.net. Then it installs the game by itself.' in log, log[-1500:]); want(c, 'nothing came before the yes', 'Getting' not in log and not (O / c / 'data/Downloaded').exists(), log)
        want(c, 'the update is named', state(log, UPDATE)[2] == 'The game works without one. There is nothing to get.', state(log, UPDATE))
    log = look('only_open', name='one_file'); want('one_file', 'it says that only one file is missing, and RPCS3 is in the small words', state(log, SYSTEM)[2] == 'One file of the PS3 system software is missing: libsre.sprx.' and 'unlocked already' in state(log, SYSTEM)[3] and 'It takes libsre.sprx' in state(log, RPCS3)[3], [state(log, 2), state(log, 3)])
    log = look('only_open', 'press getone 2; say; press back; press getone 3; say; close', name='get_one'); want('get_one', 'GET IT asks for that one only', 'asks: The setup downloads RPCS3 (35 MB) from its makers, github.com/RPCS3.\n' in log and 'asks: The setup downloads PS3 system software 4.93 (197 MB) from Sony, playstation.net.\n' in log and 'not there or off' not in log, log[-2000:])
    log = look('all_open', 'press getone 2; press getone 3; close', name='get_none'); want('get_none', 'no such link where nothing is missing', log.count('not there or off') == 2, log[-900:])
@part
def with_update():   # the program comes from the update
    U = dict(release=WITH_UPDATE); up = lambda d, b: (m.put(d / 'PARAM.SFO', m.sfo(TITLE='Twisted Metal', TITLE_ID=m.ID, APP_VER='01.01', CATEGORY='GD')), m.put(d / 'USRDIR/EBOOT.BIN', b)); two = e.disc(second=e.SECOND)
    made('u_open', lambda d: (m.game(d / 'Twisted Metal', inside=two), up(d / 'BCUS98106', e.debug_self(e.MAIN)), lib(d))); log = look('u_open', **U); want('u_open', 'everything is there', ON in log and [state(log, i)[1] for i in range(4)] == ['found', 'found', 'not needed', 'found'] and 'offered' not in log, log[-1500:]); prepare('u_open_made', 'u_open', **U); want('u_open', 'made', lies('u_open_made', 'game/EBOOT.elf') == e.sha1(e.MAIN))
    made('u_none', lambda d: (m.game(d / 'Twisted Metal', inside=two), lib(d))); log = look('u_none', 'say; press install; say; close', **U); s = state(log, UPDATE); want('u_none', 'the update is named as needed, and offered with RPCS3, which unpacks it', s[1] == 'missing' and '1.01' in s[0] and AFTER in log and 'offered: Update 1.01' in log and 'offered: RPCS3' in log and 'offered: PS3' not in log, log[-1800:]); want('u_none', 'it says that the game needs it', 'does not run without it' in s[3], s); log = look('u_none', 'press getone 1; say; close', name='u_get', **U); want('u_get', 'GET IT for the update alone', 'asks: ' in log and 'Update 1.01' in log.split('asks: ')[-1].split('\n')[0] and 'system software' not in log.split('asks: ')[-1].split('\n')[0], log[-900:])
    made('u_packages', lambda d: (m.game(d / 'Twisted Metal', inside=two), m.package(d / 'Update', '01.01'), lib(d))); log = look('u_packages', **U); want('u_packages', 'the update in its package: only RPCS3 takes out what is in it', AFTER in log and state(log, UPDATE)[1] == 'found' and state(log, RPCS3)[1] == 'missing' and 'offered: RPCS3' in log and 'offered: PS3' not in log, log[-1500:])
    made('u_patched', lambda d: (m.game(d / 'Twisted Metal', inside=two), up(d / 'BCUS98106', e.program('one', change=0x3000)), lib(d))); log = look('u_patched', **U); s = state(log, UPDATE); want('u_patched', 'a changed program in the update', ON not in log and 'changed (patched)' in s[2] and 'update 1.01' in s[2], s)
    made('u_disc_open', lambda d: (m.game(d / 'Twisted Metal', inside={**two, e.USR + 'EBOOT.BIN': b'\x7fELF\2\2\1' + bytes(999)}), up(d / 'BCUS98106', e.MAIN), lib(d))); log = look('u_disc_open', **U); want('u_disc_open', "the disc's own program is not used: its size says nothing", ON in log, state(log, GAME))
@part
def files_over():    # the files of a new version, laid by hand over an installation whose version did without the update (31 December 2026, a tester): the page for the update opens, in plain words, and no empty path is ever shown
    U = dict(release=WITH_UPDATE); up = O / 'made/u_later/BCUS98106'; made('u_later', lambda d: (m.put(d / 'BCUS98106/PARAM.SFO', m.sfo(TITLE='Twisted Metal', TITLE_ID=m.ID, APP_VER='01.01', CATEGORY='GD')), m.put(d / 'BCUS98106/USRDIR/EBOOT.BIN', e.MAIN))); data = O / 'over/data'; shutil.rmtree(O / 'over', ignore_errors=True); prepare('over', 'all_open'); shutil.copytree(O / 'made/all_open/Twisted Metal', data / 'game/disc')      # all but the program itself: that one cannot be translated, it is made up. So what the setup writes at its end is written here
    ini = data / 'user/setup.ini'; old = '[setup]\ndisc = game/disc\nupdate = \nupdate_from = \ndecrypt = \ninstalled = 0.0.9\n'; m.put(ini, old.encode()); m.put(data / 'user/save.bin', b'a saved game'); want('over', 'the old version is installed, and its disc lies there', lies('over', 'game/EBOOT.elf') == e.sha1(e.MAIN) and (data / 'game/disc/PS3_GAME/PARAM.SFO').is_file())
    line = lambda script: ['--snap', str(O / 'over'), '--theme', 'dark', '--screen', '96,1920,1032', '--setup-script', script]; code, out, log = start('over', line('say; snap page; close'), WITH_UPDATE); want('over', 'the page for the update opens, in plain words', 'needs update 1.01 of the game. It was never chosen here' in log and state(log, UPDATE)[1] == 'missing' and state(log, GAME)[1] == 'found' and 'offered: Update 1.01' in log, log[-1800:])
    want('over', 'nobody says that files are damaged, and no path is empty', 'missing or damaged' not in log and not re.search(r'(here|folder|in):? *(\||$)', log, re.M), log[-1500:]); want('over', 'nothing was changed by looking', ini.read_text('utf8') == old, ini.read_text('utf8'))
    code, out, log = start('over_launcher', [], WITH_UPDATE, more={'RECOMPLAUNCHER_DATA': str(data), 'RECOMPLAUNCHER': '1'}, data=data); want('over', 'the same words for RecompLauncher', 'needs update 1.01 of the game' in log and 'missing or damaged' not in log, (code, out[-500:], log[-700:]))
    code, out, log = start('over', [*line('press install; say; close'), '--setup-choices', f'=|{up}|=|='], WITH_UPDATE); want('over', 'with the update chosen it goes on from there, and what was there stays', 'Copying the update - done' in log and 'Copying the disc' not in log and (data / 'game/update/USRDIR/EBOOT.BIN').is_file() and (data / 'user/save.bin').read_bytes() == b'a saved game', (log[-1800:], ini.read_text('utf8')))
@part
def two_copies():    # two copies of different kinds: the one that is taken is the one that the line of RPCS3 speaks of (a review, 31 December 2026: a locked copy near, an unlocked one deeper, and RPCS3 was called not needed)
    OPEN2, SHUT = e.disc(e.MAIN, e.SECOND), e.disc(); taken = lambda log, slot: (re.findall(rf'choice {slot}: right (.*)', log) or ['nothing'])[-1]; G = 'Twisted Metal'
    for n, fill, game, needs in (
        ('near_locked', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'more/deeper/Twisted Metal.iso', inside=OPEN2)), 'more/deeper/Twisted Metal.iso', False), ('near_open', lambda d: (m.game(d / G, inside=OPEN2), m.image(d / 'more/deeper/Twisted Metal.iso', inside=SHUT)), G, False),
        ('beside_iso', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'Twisted Metal.iso', inside=OPEN2)), 'Twisted Metal.iso', False), ('beside_folder', lambda d: (m.game(d / G, inside=OPEN2), m.image(d / 'Twisted Metal.iso', inside=SHUT)), G, False),
        ('with_rpcs3', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'more/deeper/Twisted Metal.iso', inside=OPEN2), m.rpcs3(d / 'RPCS3')), G, True), ('rpcs3_beside', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'Twisted Metal.iso', inside=OPEN2), m.rpcs3(d / 'B')), G, True), ('archive_beside', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'Twisted Metal.iso', inside=OPEN2), m.archive7(d / 'B' / m.RPCS3_7Z), m.system(d / 'B/PS3UPDAT.PUP')), G, True), ('deep_rpcs3', lambda d: (m.game(d / G, inside=SHUT), m.image(d / 'x/Twisted Metal.iso', inside=OPEN2), m.rpcs3(d / 'a/b/c/RPCS3')), None, None),
        ('both_half', lambda d: (m.game(d / G, inside=e.disc(None, e.SECOND)), m.image(d / 'x/Twisted Metal.iso', inside=e.disc(e.MAIN, None))), G, True)):
        c = 'two_' + n; d = made(c, lambda d: (fill(d), lib(d / 'library'))); log = look(c); got = taken(log, GAME); key = state(log, RPCS3)[1]
        if game: want(c, 'which copy is taken', got == (d / game).as_posix(), got)
        want(c, 'the line of RPCS3 speaks of that copy', key == 'not needed' if not needs and (needs is False or got.endswith('.iso')) else key in ('found', 'missing'), (got, state(log, RPCS3))); want(c, 'INSTALL', ON in log or n == 'both_half' and AFTER in log, log[-900:])
        if needs is False: code, out, log = prepare(c + '_made', c); want(c, 'and it is made, without RPCS3', lies(c + '_made', 'game/EBOOT.elf') == e.sha1(e.MAIN) and 'wrong-input' not in out, (code, out[-500:]))
    up = lambda d, b: (m.put(d / 'PARAM.SFO', m.sfo(TITLE='Twisted Metal', TITLE_ID=m.ID, APP_VER='01.01', CATEGORY='GD')), m.put(d / 'USRDIR/EBOOT.BIN', b))
    for n, near, deep, right in (('update_locked', e.locked_self(e.MAIN), e.MAIN, 'old/x/BCUS98106'), ('update_open', e.MAIN, e.locked_self(e.MAIN), 'BCUS98106')):
        c = 'two_' + n; d = made(c, lambda d: (m.game(d / G, inside=OPEN2), up(d / 'BCUS98106', near), up(d / 'old/x/BCUS98106', deep), lib(d / 'library'))); log = look(c, release=WITH_UPDATE); want(c, 'which update is taken, and RPCS3 is not needed for it', taken(log, UPDATE) == (d / right).as_posix() and state(log, RPCS3)[1] == 'not needed', (taken(log, UPDATE), state(log, RPCS3)))
        code, out, log = prepare(c + '_made', c, release=WITH_UPDATE); want(c, 'and it is made', lies(c + '_made', 'game/EBOOT.elf') == e.sha1(e.MAIN) and 'wrong-input' not in out, (code, out[-500:]))
@part
def over_named():    # --over FOLDER: the named installation or none, never another one
    def inst(d, name='Twisted Metal', moved=None, old=0):
        m.put(d / f'{name}.exe', b'MZ'); m.put(d / 'recompdata/user/setup.ini', ('[setup]\ninstalled = 0.0.9\n' + (f'moved_to = {moved}\n' if moved else '')).encode()); m.put(d / 'recompdata/logs/setup.txt', b'x'); t = time.time() - old; os.utime(d / 'recompdata/logs/setup.txt', (t, t)); return d
    at = O / 'made over'; shutil.rmtree(at, ignore_errors=True); a, b = at / 'A', at / 'B'; inst(a, moved=b, old=9000); inst(b); lost = inst(at / 'lost', moved=b); (lost / 'Twisted Metal.exe').unlink(); other = inst(at / 'other', name='Another Game', moved=b); empty = at / 'empty'; empty.mkdir(); every = lambda d: {p.relative_to(d).as_posix(): (p.stat().st_mtime_ns, p.read_bytes()) for p in d.rglob('*') if p.is_file()}; was = every(b)
    for n, d, good in (('right', b, True), ('moved', a, True), ('lost', lost, False), ('another_game', other, False), ('empty', empty, False), ('not_there', at / 'nowhere', False)):
        code, out, log = start('over_' + n, ['--over', str(d), '--snap', str(O), '--theme', 'dark', '--screen', '96,1920,1032', '--setup-choices', '=|=|=|', '--setup-script', 'say; close']); named = re.findall('an update over (.*)', log); want('over_' + n, 'the named one' if good else 'refused, and nothing else is touched', named == [str(d)] and 'There is no installation' not in log + out if good else code == 2 and named == [''] and f'There is no installation of this game in {d}' in log + out, (code, named, (log + out)[-500:])); want('over_' + n, 'the other installation is as it was', d == b or every(b) == was)
@part
def leftovers():     # what a setup that was ended by force had unlocked goes at the next start of a setup, before anything is pressed; and nothing but that
    made('left_nothing', lambda d: m.put(d / 'read me.txt', b'x')); at = O / 'left_elsewhere/recompdata'; shutil.rmtree(at, ignore_errors=True)
    def lay(d): [m.put(d / 'build' / x, b'left') for x in ('decrypt/a first file', 'decrypt/EBOOT.elf', 'decrypt/rpcs3/log/RPCS3.log', 'files.txt', 'code/main.obj')]; m.put(d / 'logs/setup.txt', b'x'); m.put(d / 'user/save.bin', b'saved')
    def gone(n, d): want(n, 'what was unlocked is gone, and nothing else', not (d / 'build/decrypt').exists() and all((d / x).is_file() for x in ('build/files.txt', 'build/code/main.obj', 'user/save.bin')), [p.as_posix() for p in d.rglob('*')])
    d = O / 'left_page/data'; shutil.rmtree(d, ignore_errors=True); lay(d); lay(at); m.put(O / 'left_page/Twisted Metal/where.txt', at.as_posix().encode()); look('left_nothing', name='left_page'); gone('left_page', d); gone('left_page', at)      # where.txt: the folder in which the last setup worked
    d = O / 'left_prepare/data'; shutil.rmtree(d, ignore_errors=True); lay(d); code, out, log = prepare('left_prepare', 'left_nothing'); want('left_prepare', 'nothing could be installed', code == 2, out); gone('left_prepare', d)
    d = O / 'left_busy/data'; shutil.rmtree(d, ignore_errors=True); lay(d); import ctypes; k = ctypes.WinDLL('kernel32'); k.CreateFileW.restype = ctypes.c_void_p; h = k.CreateFileW(str(d / 'build/decrypt/at work'), 0x40000000, 0, None, 2, 0x04000000, None); look('left_nothing', name='left_busy'); want('left_busy', 'another setup is at work there: nothing is taken away from it', (d / 'build/decrypt/EBOOT.elf').is_file() and (d / 'build/decrypt/a first file').is_file()); k.CloseHandle(ctypes.c_void_p(h))
@part
def second_game():   # 4: another of our games on this PC
    def other(d, library=e.LIBRARY, rpcs3=None, bare=False):
        g = d / 'Another Game'; m.put(g / 'Another Game.exe', b'MZ'); m.put(g / 'Another Game Configuration.exe', b'MZ'); m.put(g / 'recompdata/user/setup.ini', b'[setup]\ninstalled = 1.0.0\n'); lib(g / 'recompdata/exe/system', library, 'libsre.prx')
        if rpcs3: m.rpcs3(g / 'recompdata/tools/rpcs3', None if bare else '04.9300')
    a, b, c, w = (O / 'made' / f'ours_{x}' for x in 'abcw'); [other(d, **k) for d, k in ((a, {}), (b, {'rpcs3': True}), (c, {'library': e.library(change=True)}), (w, {'library': e.LIBRARY[:-1] + b'\x55'})) if not d.exists()]
    log = look('only_open', 'say; snap page; close' if pictures else 'say; close', name='ours_open', more={'TMX_OUR_GAMES': str(a)}); want('ours_open', 'its library is enough, nothing is asked', ON in log and state(log, SYSTEM)[1] == 'found' and 'from Another Game on this PC' in log and 'offered' not in log, log[-1500:])
    code, out, log = prepare('ours_made', 'only_open', env={'TMX_OUR_GAMES': str(a)}); want('ours_open', 'made with it, and a copy is kept for Repair', lies('ours_made', 'system/libsre.prx') == e.sha1(e.LIBRARY) and (O / 'ours_made/data/game/system/libsre.prx').exists(), out); want('ours_open', 'the other game is as it was', e.sha1((a / 'Another Game/recompdata/exe/system/libsre.prx').read_bytes()) == e.sha1(e.LIBRARY) and len([x for x in a.rglob('*') if x.is_file()]) == 4)
    log = look('only_locked', name='ours_locked', more={'TMX_OUR_GAMES': str(a)}); want('ours_locked', 'a locked copy needs RPCS3 alone', AFTER in log and 'offered: RPCS3' in log and 'offered: PS3' not in log, log[-1500:])
    log = look('only_locked', name='ours_rpcs3', more={'TMX_OUR_GAMES': str(b)}); want('ours_rpcs3', 'its RPCS3 with system software is taken', ON in log and state(log, RPCS3)[1] == 'found' and 'ours_b' in log and 'offered' not in log, log[-1500:])
    for x in (c, w): log = look('only_open', name=x.name, more={'TMX_OUR_GAMES': str(x)}); want(x.name, 'a library with another sum is not taken', ON not in log and 'offered: PS3' in log and state(log, SYSTEM)[1] == 'missing', log[-1500:])
# ---- downloads, from this PC
WAYS = {}
class Server(http.server.BaseHTTPRequestHandler):                       # the first part of the address: good, half (so much comes at the first time, and then nobody is there any more)
    def log_message(s, *a): pass
    def do_GET(s):
        way, _, name = s.path.strip('/').partition('/'); seen = WAYS.setdefault(way, []); g = re.fullmatch(r'bytes=(\d+)-', s.headers.get('Range', '')); at = int(g[1]) if g else 0; seen.append((name, at)); f = {'rpcs3.7z': 0, 'PS3UPDAT.PUP': 1}.get(name); s.close_connection = True
        if f is None or not real or (way.startswith('half') and len(seen) > 1): s.connection.close(); return
        n = real[f].stat().st_size; s.send_response(206 if g else 200); s.send_header('Content-Length', str(n - at))
        if g: s.send_header('Content-Range', f'bytes {at}-{n - 1}/{n}')
        s.end_headers(); left = (n - at) * 4 // 10 if way.startswith('half') else n - at
        with open(real[f], 'rb') as x:
            x.seek(at)
            try:
                while left: b = x.read(min(left, 1 << 20)); s.wfile.write(b); left -= len(b)
            except OSError: pass
class Many(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True
def served(way): return {'TMX_FETCH_FROM': f'http://127.0.0.1:{PORT}/{way}/'}
@part
def no_internet():   # 5: which file, where it is, where to put it, and the same page goes on
    log = look('only_locked', 'press install; press yes; say; close', name='no_internet', more={'TMX_FETCH_FROM': 'http://127.0.0.1:1/'}); g = ''.join(re.findall(r'getting: (.*)', log)); want('no_internet', 'which file, its address, where to put it', g.startswith('RPCS3 could not be downloaded') and 'By hand: https://github.com/RPCS3/' in g and 'into the folder with your game' in g, g); want('no_internet', 'the page is there again, and can go on', AFTER in log and 'Unpacking' not in log, log[-1500:])
    log = look('only_locked', 'press getone 3; press yes; say; close', name='one_alone', more=served('alone')); got = {n for n, _ in WAYS.get('alone', [])}; want('one_alone', 'GET IT asks the server for that one file and no other', got == {'PS3UPDAT.PUP'}, (got, log[-600:]))
    made('by_hand', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), m.archive7(d / m.RPCS3_7Z), m.system(d / 'PS3UPDAT.PUP'))); log = look('by_hand', name='by_hand'); want('by_hand', 'put there by hand as it is: all is there', ON in log and 'offered' not in log, log[-1500:])
    code, out, log = prepare('no_internet_made', 'only_locked', '--download', env={'TMX_FETCH_FROM': 'http://127.0.0.1:1/'}); want('no_internet', 'the same for RecompLauncher', code and 'By hand: ' in out, out)
@part
def half_download(): # half of it came: kept, and gone on with
    if not real: print('left out without --real: half_download'); return
    shutil.rmtree(O / 'half', ignore_errors=True); own = O / 'release'; shutil.rmtree(own, ignore_errors=True); shutil.copytree(PLAIN, own, copy_function=os.link, ignore=shutil.ignore_patterns('Downloaded')); log = look('only_open', 'press install; press yes; say; close', name='half', more=served('half1'), release=own); g = ''.join(re.findall(r'getting: (.*)', log)); p = list((own / 'Downloaded').rglob('*.part')); have = p[0].stat().st_size if p else 0; want('half', 'half of it is kept, and it says so', 'goes on where it stopped' in g and 0 < have < real[0].stat().st_size, (g, have))
    log = look('only_open', 'press install; press yes', name='half', more=served('good1'), release=own); s = WAYS.get('good1', []); want('half', 'it goes on there', s and s[0] == ('rpcs3.7z', have), s); want('half', 'after the one yes it installs by itself', 'everything is there' in log and 'Setting up RPCS3' in log and "Decrypting the game's program - done" in log, log[-2500:]); want('half', 'RPCS3 was made, and the library unlocked', lies('half', 'game/EBOOT.elf') == e.sha1(e.MAIN) and (O / 'half/data/exe/system/libsre.prx').stat().st_size > 200000, log[-800:])      # the real library: the made-up game only knows its own, and says so
@part
def handed():        # a program that another one starts: the 16 bytes come out of the player's own file, go to RPCS3, and are nowhere afterwards. Any other game never gets there
    if not started: print('left out without --started: handed'); return
    release, fake = started; line = e.HANDED.hex(); up = lambda d, one, two: (m.put(d / 'PARAM.SFO', m.sfo(TITLE='Twisted Metal', TITLE_ID=m.ID, APP_VER='01.01', CATEGORY='GD')), m.put(d / e.UPDATE_MAIN, one), m.put(d / e.STARTED_MAIN, two)); main = e.locked_self(e.MAIN); op = O / 'made/opened'; right = O / 'made/right.txt'; m.put(right, line.encode())
    for n, b in (('EBOOT', e.STARTER), ('GAME', e.MAIN), ('second', e.SECOND)): m.put(op / f'{n}.elf', b)
    def case(c, one, two):
        made(c, lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), up(d / 'BCUS98106', one, two), lib(d), m.rpcs3(d / 'RPCS3'), (d / 'RPCS3/rpcs3.exe').unlink(), shutil.copy2(fake, d / 'RPCS3/rpcs3.exe')))
    def run(n, c, rel=release, how='input', then='', asks='GAME.SELF', by='prepare', opened=None):
        (O / n).mkdir(exist_ok=True); note = O / f'{n}/note.txt'; note.unlink(missing_ok=True); env = dict(FAKE='unlock', FAKE_OPEN=str(opened or op), FAKE_RIGHT=str(right), FAKE_ASKS=asks, FAKE_HOW=how, FAKE_THEN=then, FAKE_NOTE=str(note))
        r = prepare(n, c, release=rel, env=env) if by == 'prepare' else (0, '', look(c, 'press install', name=n, release=rel, more=env)); return *r, [l for l in note.read_text('utf-8-sig').splitlines() if '|' not in l] if note.exists() else []
    def nowhere(n, out='', own=(), rest=True):                                     # in no file below the folder of the case, and not in what it said; own: the player's own file, unlocked before, may lie in the copy of the update
        bad = [str(p) for p in (O / n).rglob('*') if p.is_file() for b in [p.read_bytes()] if line.encode() in b.lower() or line.encode('utf-16-le') in b.lower() or e.HANDED in b and not p.as_posix().endswith(own or 'nothing')]; want(n, 'the bytes are nowhere: no file, no log, no words', not bad and line not in out.lower(), bad or out[-500:]); rest and want(n, 'nothing of the unlocking is left', not (O / n / 'data/build/decrypt').exists() or not [p for p in (O / n / 'data/build/decrypt').rglob('*') if p.is_file() and p.suffix in ('.elf', '.log', '.gz')])
    told = 'GAME.SELF: was told the right line, something to read'; case('s_locked', e.locked_self(e.STARTER), main); case('s_starter_open', e.debug_self(e.STARTER), main); case('s_game_open', e.locked_self(e.STARTER), e.MAIN); shutil.copytree(op, O / 'made/opened3', dirs_exist_ok=True); m.put(O / 'made/opened3/EBOOT.elf', e.program('another'))
    for n, how, by in (('s_input', 'input', 'prepare'), ('s_console', 'console', 'prepare'), ('s_page', 'console', 'window')):
        code, out, log, note = run(n, 's_locked', how=how, by=by); want(n, 'the starter first, then the program with its line', note[:2] == ['EBOOT.BIN: asks nothing, nothing to read', told] and lies(n, 'game/GAME.elf') == e.sha1(e.MAIN) and lies(n, 'game/second.elf') == e.sha1(e.SECOND), (note, out[-400:], log[-900:])); want(n, 'no other file is told anything', all('asks nothing, nothing to read' in x for x in note[2:]) and len(note) == 3, note); nowhere(n, out + log)
    code, out, log, note = run('s_starter', 's_starter_open'); want('s_starter', 'the starter is unlocked already: RPCS3 does not get it', note[:1] == [told] and lies('s_starter', 'game/GAME.elf') == e.sha1(e.MAIN), (note, out[-500:])); nowhere('s_starter', out + log, own=e.UPDATE_MAIN)
    code, out, log, note = run('s_open', 's_game_open'); want('s_open', 'the program is unlocked already: nothing is handed to anybody', note == ['second.self: asks nothing, nothing to read'] and lies('s_open', 'game/GAME.elf') == e.sha1(e.MAIN), (note, out[-500:])); nowhere('s_open', out + log)
    for then, word in (('nothing', "RPCS3 couldn't decrypt GAME.SELF"), ('window', 'RPCS3 opened a window')):
        n = f's_{then}'; code, out, log, note = run(n, 's_locked', then=then); want(n, 'it fails, and says so', code and word in out and 'it was told' not in out + log and told in note, (code, out[-500:], log[-500:])); nowhere(n, out + log)
    d = O / 's_killed'; d.mkdir(exist_ok=True); note = d / 'note.txt'; note.unlink(missing_ok=True); env = dict(os.environ, TMX_SOUND='0', TMX_LOOK_ONLY_HERE='1', TMX_HIDDEN_WINDOW='1', TEMP=str(d), TMP=str(d), FAKE='unlock', FAKE_OPEN=str(op), FAKE_RIGHT=str(right), FAKE_ASKS='GAME.SELF', FAKE_HOW='input', FAKE_THEN='hang', FAKE_NOTE=str(note))
    p = subprocess.Popen([str(release / 'Twisted Metal.exe'), '--hidden', '--root', str(release), '--data', str(d / 'data'), '--prepare', '--folder', str(O / 'made/s_locked')], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); t = time.time()
    while time.time() - t < 90 and not (note.exists() and told in note.read_text('utf-8-sig')) and p.poll() is None: time.sleep(.1)
    b = d / 'data/build/decrypt'; want('s_killed', 'while RPCS3 works the opened starter is gone already', b.is_dir() and not (b / 'EBOOT.elf').exists() and not [x for x in b.rglob('*') if x.is_file() and x.suffix in ('.elf', '.BIN') and e.HANDED in x.read_bytes()], list(b.glob('*'))); p.kill(); p.wait(); time.sleep(1); code, out, log, n2 = run('s_killed', 's_locked'); want('s_killed', 'killed in the middle: the next start puts away what was left', lies('s_killed', 'game/GAME.elf') == e.sha1(e.MAIN), out[-500:]); nowhere('s_killed', out + log)
    m.put(O / 's_left/data/build/decrypt/EBOOT.elf', e.STARTER); code, out, log, note = run('s_left', 's_game_open', asks='second.self', then='nothing'); want('s_left', 'one that was killed earlier still, and then it does not get through: what was left is gone all the same', code and len(note) == 1, (code, note)); nowhere('s_left', out + log, rest=False)
    code, out, log, note = run('s_wrong', 's_locked', opened=O / 'made/opened3'); want('s_wrong', 'another starter: no wrong program is made of it', code and note[-1:] == ['GAME.SELF: was told something else, something to read'] and not lies('s_wrong', 'game/GAME.elf'), (code, note, out[-400:])); nowhere('s_wrong', out + log)
    want('s_open', 'a data file that is unlocked already is taken', lies('s_open', 'sdat/settings.sdat.unedat') == e.sha1(e.OPEN_SDAT))
    for c, b, word in (('d_cut', e.OPEN_SDAT[:-7], 'settings.sdat has another size than on the disc'), ('d_changed', e.OPEN_SDAT[:-7] + b'changed', '')):      # of the right length and changed: no wrong one is made of it
        for image in (False, True):
            n = c + ('_iso' if image else ''); made(n, lambda d: (m.image(d / 'Twisted Metal.iso', inside=e.disc(data=b)) if image else m.game(d / 'Twisted Metal', inside=e.disc(data=b)), up(d / 'BCUS98106', e.locked_self(e.STARTER), e.MAIN), lib(d))); code, out, log = prepare(n, n, release=release); want(n, 'a data file that is not right is refused', code and word in out + log and not lies(n, 'sdat/settings.sdat.unedat'), (code, out[-500:]))
    # games that do not ask for it: RPCS3 has nothing to read, even if it asks
    made('s_plain', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), lib(d), m.rpcs3(d / 'RPCS3'), (d / 'RPCS3/rpcs3.exe').unlink(), shutil.copy2(fake, d / 'RPCS3/rpcs3.exe'))); made('s_update', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc()), up(d / 'BCUS98106', main, b'x'), lib(d), m.rpcs3(d / 'RPCS3'), (d / 'RPCS3/rpcs3.exe').unlink(), shutil.copy2(fake, d / 'RPCS3/rpcs3.exe')))
    op2 = O / 'made/opened2'; m.put(op2 / 'EBOOT.elf', e.MAIN); m.put(op2 / 'second.elf', e.SECOND); op = op2
    for n, rel in (('s_plain', PLAIN), ('s_update', WITH_UPDATE)):
        code, out, log, note = run(n + '_made', n, rel=rel, asks=''); want(n, 'no other game: nothing is ever handed over', note == ['EBOOT.BIN: asks nothing, nothing to read', 'second.self: asks nothing, nothing to read'] and lies(n + '_made', 'game/EBOOT.elf') == e.sha1(e.MAIN), (note, out[-400:])); code, out, log, note = run(n + '_asked', n, rel=rel, asks='EBOOT.BIN', then='nothing'); want(n, 'and if RPCS3 asks, it gets an empty line', note == ['EBOOT.BIN: was told something else, nothing to read'] and code, note)
@part
def second_place():  # or_from: a file of somebody else lies where the program should be, and the game's own in a folder beside
    if not started: print('left out without --started: second_place'); return
    release, fake = started; foreign = e.locked_self(e.program('foreign') + bytes(999)); lock = e.locked_self(e.SECOND); op = O / 'made/opened4'; m.put(op / 'second.elf', e.SECOND); m.put(op / 'EBOOT.elf', e.MAIN)
    for n, one, two, starts in (('locked', foreign, lock, 1), ('unlocked', foreign, e.program('two', shift=0x3000, no_sections=True), 0), ('foreign_open', e.debug_self(e.program('foreign')), e.SECOND, 0), ('untouched', lock, foreign, 1), ('untouched_open', e.SECOND, e.locked_self(e.program('z')), 0)):
        for image in (False, True):
            c = f'p_{n}_{"iso" if image else "folder"}'; inside = {**e.disc(second=one), 'ORIG/second.self': two}
            made(c, lambda d: (m.image(d / 'Twisted Metal.iso', inside=inside) if image else m.game(d / 'Twisted Metal', inside=inside), m.put(d / 'BCUS98106/PARAM.SFO', m.sfo(TITLE='Twisted Metal', TITLE_ID=m.ID, APP_VER='01.01', CATEGORY='GD')), m.put(d / 'BCUS98106/USRDIR/EBOOT.BIN', e.locked_self(e.STARTER)), m.put(d / 'BCUS98106/USRDIR/GAME.SELF', e.MAIN), lib(d), m.rpcs3(d / 'RPCS3'), (d / 'RPCS3/rpcs3.exe').unlink(), shutil.copy2(fake, d / 'RPCS3/rpcs3.exe')))
            note = O / c / 'note.txt'; note.unlink(missing_ok=True); code, out, log = prepare(c, c, release=release, env=dict(FAKE='unlock', FAKE_OPEN=str(op), FAKE_NOTE=str(note))); asked = note.read_text('utf-8-sig').count('asks nothing') if note.exists() else 0; want(c, "the game's own program is taken", lies(c, 'game/second.elf') == e.sha1(e.SECOND) and asked == starts, (asked, out[-400:], log[-700:]))
    log = look('p_locked_folder', 'press options; press extra; press options; press install', name='p_copied', release=release, more=dict(FAKE='unlock', FAKE_OPEN=str(op), FAKE_NOTE=str(O / 'p_copied.txt'))); want('p_copied', 'the folder beside is copied along', (O / 'p_copied/data/game/disc/ORIG/second.self').is_file() and lies('p_copied', 'game/second.elf') == e.sha1(e.SECOND), log[-900:])
if __name__ == '__main__':
    server = Many(('127.0.0.1', 0), Server); PORT = server.server_address[1]; threading.Thread(target=server.serve_forever, daemon=True).start(); [shutil.rmtree(x) if x.is_dir() else x.unlink() for x in (O.iterdir() if (O / 'made').is_dir() else ()) if x.name != 'made']; (O / 'made').mkdir(parents=True, exist_ok=True)      # of an earlier run only the made-up copies are used again
    todo = [f for n, f in PARTS.items() if not only or only in n]
    made('only_open', lambda d: m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND))); made('only_locked', lambda d: m.game(d / 'Twisted Metal', inside=e.disc())); made('all_open', lambda d: (m.game(d / 'Twisted Metal', inside=e.disc(e.MAIN, e.SECOND)), lib(d)))      # for several parts
    with ThreadPoolExecutor(4) as x:
        for r in [x.submit(f) for f in todo]: r.result()
    print(f'{len(DONE)} checks in {len(todo)} parts, {len(BAD)} wrong'); sys.exit(bool(BAD))
