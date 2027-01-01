"""play_test.py [--play FILE]      play.sh: which installed game does it start? By hand without a folder, from other folders, beside the download, in the home folder, on a drive, somewhere else, and as RecompLauncher starts it. Nothing is installed: small folders that look like a game. Some seconds
--play FILE: another play.sh, for example an old one"""
import os, shutil, subprocess, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent; PLAY = Path(sys.argv[sys.argv.index('--play') + 1]) if '--play' in sys.argv else H.parent / 'play.sh'; T = Path(tempfile.mkdtemp(prefix='play test ü ', dir=os.environ.get('PLAY_IN', os.environ.get('HOME')))); n = bad = 0      # not in /tmp: the setup proposes nothing there
GAME = "TITLE, TITLE_ID, PROGRAM, FOLDER, VERSION, EDITION = 'Made Up', 'ABCD12345', 'made-up', 'MadeUp', '1.0.0', 'Made Up'\n"
def ok(what, x, more=''):
    global n, bad
    n += 1
    if not x: bad += 1; print('WRONG', what, more)
def write(p, b, x=False): p.parent.mkdir(parents=True, exist_ok=True); p.write_text(b, 'utf8'); x and p.chmod(0o755)
def setup(to):                                                         # the setup of a download or of an installation: the real engine, the Python of the system
    for f in ('tools/ppu/ppu', 'llvm/bin/clang', 'llvm/bin/lld'): write(to / f, '', True)
    write(to / 'window', f'#!/bin/bash\necho window >> "{T}/windows.txt"\n', True); write(to / 'python/bin/python3', f'#!/bin/bash\nunset PYTHONHOME LD_LIBRARY_PATH\nexec {sys.executable} "$@"\n', True); write(to / 'game/game.py', GAME); shutil.copytree(H.parent / 'engine', to / 'engine', ignore=shutil.ignore_patterns('__pycache__')); shutil.copy(H.parent / 'setup.sh', to / 'setup.sh'); shutil.copy(PLAY, to / 'play.sh')
def game(to, program='made-up', x=True, own=False):                    # an installed game: start.sh says where it lies and what it was given
    write(to / 'start.sh', '#!/bin/bash\necho "STARTED $(dirname "$(readlink -f "$0")")|$*|${LD_LIBRARY_PATH-none}|${PORT_LD-none}|${PYTHONHOME-none}"\n', x); write(to / program, '', True); write(to / 'files.json', '{"version": "1.0.0", "program": "%s", "files": {"start.sh": [1, 2]}}' % program); own and setup(to / 'setup'); return to
class Pc:                                                              # one player: a home folder, a drive, a download
    def __init__(s, name, download='Downloads/Made Up 1.0.0'): s.at = T / name; s.home = s.at / 'home'; s.card = s.at / 'run/media/card'; s.home.mkdir(parents=True); s.card.mkdir(parents=True); s.down = s.home / download; setup(s.down / 'setup')
    def menu(s, to): write(s.home / '.local/share/applications/made-up.desktop', f'[Desktop Entry]\nPath={to}\n')
    def play(s, *a, cwd=None, script=None, **env):
        e = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XDG_DATA_HOME', 'XDG_CURRENT_DESKTOP', 'LD_LIBRARY_PATH', 'LD_PRELOAD')} | dict(HOME=str(s.home)) | env
        p = subprocess.run(['bash', str(script or s.down / 'setup/play.sh'), *map(str, a)], cwd=cwd or s.home, env=e, capture_output=True, text=True, timeout=60); return p.returncode, p.stdout.strip(), p.stderr.strip()
def started(r, to, words='', lib='none'): return r[0] == 0 and r[1] == f'STARTED {to}|{words}|{lib}|none|none'
try:
    # RecompLauncher: it names the folder
    p = Pc('launcher'); d = game(p.down / 'recompdata'); ok('launcher, with the folder', started(r := p.play(d), d), r); ok('a slash at the end', started(r := p.play(f'{d}/'), d), r); ok('more words go to the game', started(r := p.play(d, '--level', 'a b'), d, '--level a b'), r)
    ok('the folder named from where one stands', started(r := p.play('recompdata', cwd=p.down), d), r); ok('the same installation, by hand, without a folder (issue 22)', started(r := p.play(cwd=p.down / 'setup', script='./play.sh'), d), r)
    ok('by hand from another folder', started(r := p.play(cwd='/'), d), r); ok('an empty folder counts as none', started(r := p.play(''), d), r); ok('words for the game without a folder', started(r := p.play('--level', '3'), d, '--level 3'), r); ok('libraries of the player stay', started(r := p.play(LD_LIBRARY_PATH='/some where'), d, lib='/some where'), r)
    link = p.home / 'link to play'; link.symlink_to(p.down / 'setup/play.sh'); ok('through a link', started(r := p.play(script=link), d), r); (d / 'start.sh').chmod(0o644); ok('start.sh is not marked as a program', started(r := p.play(), d), r)
    r = p.play(p.home / 'nothing here'); ok('a wrong folder is said, no other game is started', r[0] == 2 and 'not been set up' in r[2] and 'nothing here' in r[2] and 'STARTED' not in r[1], r)
    # our own setup, every place
    p = Pc('beside'); d = game(p.home / 'Downloads/MadeUp'); ok('beside the download', started(r := p.play(), d), r)
    p = Pc('home'); d = game(p.home / 'MadeUp'); ok('in the home folder', started(r := p.play(cwd='/'), d), r)
    p = Pc('drive'); d = game(p.card / 'MadeUp'); write(p.at / 'mounts', '/dev/x / ext4 rw 0 0\n/dev/y %s ext4 rw 0 0\n' % str(p.card).replace(' ', '\\040')); (p.down / 'setup/place.txt').write_text(f'{d}\n', 'utf8'); ok('on another drive', started(r := p.play(PORT_MOUNTS=str(p.at / 'mounts')), d), r)
    p = Pc('elsewhere'); d = game(p.home / 'my games/this one'); ok('a place that nobody knows: said, with the way out', (r := p.play())[0] == 2 and 'not found' in r[2] and 'play.sh' in r[2] and 'RecompLauncher' not in r[2] and not r[1], r); p.menu(d); ok('a place of the player\'s, from the menu entry', started(r := p.play(), d), r)
    p = Pc('remembered'); d = game(p.home / 'my games/this one'); e = game(p.home / 'MadeUp'); (p.down / 'setup/place.txt').write_text(f'{d}\n', 'utf8'); ok('where this download has installed to goes before the others', started(r := p.play(), d), r)
    p = Pc('steam'); d = game(p.home / 'a/b'); f = p.home / '.local/share/Steam/userdata/1/config/shortcuts.vdf'; f.parent.mkdir(parents=True); f.write_bytes(b'\0shortcuts\0\0000\0\x01Exe\0"' + os.fsencode(str(d)) + b'/start.sh"\0\x08'); ok('from Steam', started(r := p.play(), d), r)
    p = Pc('own'); d = game(p.home / 'my games/this one', own=True); e = game(p.home / 'MadeUp'); ok('the play.sh of an installation starts that one', started(r := p.play(script=d / 'setup/play.sh', cwd='/'), d), r)
    # what must not be started
    p = Pc('another'); game(p.home / 'MadeUp', 'other-one'); ok('another game is not started', (r := p.play())[0] == 2 and not r[1], r)
    p = Pc('two ports'); game(p.down / 'recompdata', 'other-one'); ok('two ports in one folder: the other one is not started', (r := p.play())[0] == 2 and not r[1], r); d = game(p.home / 'MadeUp'); ok('two ports in one folder: our own is found elsewhere', started(r := p.play(), d), r)
    r = p.play(p.down / 'recompdata'); ok('another game, named: said, and not started', r[0] == 2 and 'Another game' in r[2] and not r[1], r); game(p.down, 'other-one'); ok('the folder of the setup itself is another game\'s', started(r := p.play(), d), r)
    for k, f in ((True, 'made-up'), (False, 'other-one')): d = game(p.at / f'old {f}', f); (d / 'files.json').write_text('{"version": "1.0.0", "files": {"start.sh": [1, 2], "%s": [1, 2]}}' % f, 'utf8'); r = p.play(d); ok(f'an old list without the name of the program, {f}', started(r, d) if k else r[0] == 2 and 'Another game' in r[2] and not r[1], r)
    p = Pc('unfinished'); d = p.home / 'MadeUp'; write(d / '~setup/setup.txt', 'made-up\n'); write(d / '~setup/busy', ''); ok('one that is not finished is not started', (r := p.play())[0] == 2 and not r[1], r)
    p = Pc('lost'); d = game(p.home / 'MadeUp'); (d / 'made-up').unlink(); e = game(p.home / 'MadeUp-2'); ok('one that lost its program is passed over', started(r := p.play(), e), r)
    # nothing there
    p = Pc('nothing'); r = p.play(); ok('nothing installed, no screen: said', r[0] == 2 and 'setup.sh' in r[2] and not r[1] and not (T / 'windows.txt').exists(), r)
    shutil.copy(p.down / 'setup/setup.sh', p.down / 'setup/real.sh'); write(p.down / 'setup/setup.sh', f'#!/bin/bash\n[ "$1" = --where ] && exec bash "{p.down}/setup/real.sh" "$@"\necho "SETUP $*"\n', True); ok('nothing installed, with a screen: the setup opens', (r := p.play(DISPLAY=':9'))[:2] == (0, 'SETUP'), r)
finally: shutil.rmtree(T, ignore_errors=True)
print(n, 'checks,', bad, 'wrong'); sys.exit(bool(bad))
