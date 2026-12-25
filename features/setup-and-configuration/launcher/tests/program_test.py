"""The one program from the outside: setup, start, repair, end.
  python launcher/tests/program_test.py WORK_FOLDER --release FOLDER --disc SMALL_DISC.iso --update FOLDER --decrypt FOLDER [--only refuse,setup,repair,files,stops,copy,window,leave,work,match,closing,without] [--first FOLDER] [--big DATA_FOLDER] [--tests FOLDER] [--share COMMAND ...]
WORK_FOLDER: new, or from an earlier run. --release: from tools/make_release.ps1. --disc: tests/make_iso.py makes one. --big: a data folder that was prepared with the whole disc, for the parts that run the game (window, leave, work, match);
a copy without the disc is made of it. --tests: OUT/tests of build.py, for `closing` and `stops`. --share, last: words before every start of the game (a queue for the graphics card). Nothing is seen or heard. Needs a minute for the setup, which compiles everything, and seconds for the rest.
  refuse   an old processor, nothing set up, under RecompLauncher: the right words and codes, no window, nothing left running, no folder beside the program
  setup    the setup window (hidden) copies the program, unpacks, translates, compiles, and makes a folder with one program in it; the installed copy starts
  repair   a changed byte, a lost file and a half DLL are found and made again; without the player's own copy it says so
  files    every file below data/exe is deleted in turn, and what was decrypted or made gets a changed byte: the start or Repair makes each again as it was
  stops    the preparation once more without saying the places again; the game fails in its very first call (tests/bad_code.dll in place of the player's half): what the player is told, that Repair is offered only when it can help, and that it does.
           Needs --big, but no graphics card: no picture is ever drawn. The messages themselves are looked at on a desktop of their own that nobody sees: stops_*.png
  without  the setup without the update (--first: a folder with decrypted files, EBOOT.elf being that of the disc), repair, and then the setup again with the update: another version of the game, the same saves. Compiles twice
  copy     only makes the copy of --big, so that a turn in the queue is not used for it
  window   the game's window is there at once under its name, no other one, closing it ends the program with code 0 and leaves nothing; the menu
  leave    start again and the setup from the game's settings, a second start, Windows shut down, a lost file noticed while playing
  work     what is made in the game's window: an error with a second try, shaders skipped and made
  match    closing in a match asks first: "no" goes on, a second wish closes
  closing  the window is closed while the game makes its shaders: gone in under 3 seconds, also with every processor busy (`closing_busy`), and the store of the shaders is whole"""
import atexit, ctypes, os, re, shutil, subprocess, sys, threading, time
from ctypes import wintypes as w
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; share = []; root = os.environ['SystemRoot']
if a[:1] == ['--relay']: sys.exit(subprocess.run(a[1:]).returncode)
if '--share' in a: i = a.index('--share'); share = a[i + 1:]; a = a[:i]
def take(n, other=''):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return other
release, disc, update, decrypt, big, tests, first = (take('--' + n) for n in ('release', 'disc', 'update', 'decrypt', 'big', 'tests', 'first')); only = take('--only', 'refuse,setup,repair').split(',')
if len(a) != 1 or not release: sys.exit(__doc__)
W = Path(a[0]).resolve(); W.mkdir(parents=True, exist_ok=True); bad = []; exe = Path(release).resolve() / 'Twisted Metal.exe'; place = W / 'Spiele für Игра'; mine = place / 'Twisted Metal.exe'; data = place / 'data'
def right(ok, what): print('  right: ' if ok else '  WRONG: ', what, flush=True); bad.extend([] if ok else [what]); return ok
u = ctypes.windll.user32; k = ctypes.windll.kernel32
def windows(pid):                                                     # (class, title, seen?) of every window of a process
    v = []; kind = ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)
    def one(h, _):
        p = w.DWORD(); u.GetWindowThreadProcessId(w.HWND(h), ctypes.byref(p))
        if p.value == pid: c, t = ctypes.create_unicode_buffer(200), ctypes.create_unicode_buffer(200); u.GetClassNameW(w.HWND(h), c, 200); u.GetWindowTextW(w.HWND(h), t, 200); v.append((c.value, t.value, bool(u.IsWindowVisible(w.HWND(h))), h))
        return True
    u.EnumWindows(kind(one), 0); return v
def file_of(pid):                                                     # the program file of a process, '' if it is gone
    h = k.OpenProcess(0x1000, False, pid); b = ctypes.create_unicode_buffer(1024); n = w.DWORD(1024)
    if not h: return ''
    ok = k.QueryFullProcessImageNameW(h, 0, b, ctypes.byref(n)); k.CloseHandle(h); return b.value if ok else ''
def ours(path): return any(os.path.normcase(path).startswith(os.path.normcase(str(d)) + os.sep) for d in (exe.parent, W))
class Entry(ctypes.Structure): _fields_ = [('size', w.DWORD), ('use', w.DWORD), ('pid', w.DWORD), ('heap', ctypes.c_size_t), ('module', w.DWORD), ('threads', w.DWORD), ('parent', w.DWORD), ('priority', w.LONG), ('flags', w.DWORD), ('name', w.WCHAR * 260)]
def running():                                                        # only programs from the release under test and from WORK_FOLDER: others with the same name may be running, and this test closes and ends what it finds. Takes milliseconds: a setup that is closed at once is there for less than half a second
    k.CreateToolhelp32Snapshot.restype = w.HANDLE; s = w.HANDLE(k.CreateToolhelp32Snapshot(2, 0)); e = Entry(); e.size = ctypes.sizeof(e); v = set(); more = k.Process32FirstW(s, ctypes.byref(e))
    while more: v |= {e.pid} if e.name.lower() == 'twisted metal.exe' else set(); more = k.Process32NextW(s, ctypes.byref(e))
    k.CloseHandle(s); return {p for p in v if ours(file_of(p))}
def end(pid):                                                         # looked at once more right before
    if pid and ours(file_of(pid)): h = k.OpenProcess(1, False, pid); k.TerminateProcess(h, 9); k.CloseHandle(h)
def sweep():                                                          # however this test ends, nothing of it goes on: a game that starts itself again is followed until there is none
    for _ in range(40):
        if not (v := running() - at_start): return
        for p in v: end(p)
        time.sleep(0.3)
    print('  WRONG:  still running:', running() - at_start, flush=True)
at_start = running(); atexit.register(sweep)
before = running()
TEMP = W / 'temp'; TEMP.mkdir(exist_ok=True); early = TEMP / 'Twisted Metal/setup.txt'      # where the first setup writes until it knows its folder
# TMX_LOOK_ONLY_HERE=1: the setup takes what this test gives it. By itself it would look around first, and might install from another copy that it finds on this PC
def env(**more): return {x: y for x, y in dict({x: y for x, y in os.environ.items() if not x.startswith(('TMX_', 'RECOMP')) or x == 'TMX_JOBS'}, **{'TMX_LOOK_ONLY_HERE': '1', 'TMX_SOUND': '0', 'TMX_HIDDEN_WINDOW': '1', 'TMX_YES': '1', 'TMX_GPU': '4090', 'TMX_DIRECT': '0', 'TEMP': str(TEMP), 'TMP': str(TEMP), **more}).items() if y is not None}
def go(program, *line, hidden=True, **more):
    t = time.time(); r = subprocess.run([str(program), *(['--hidden'] if hidden else []), *map(str, line)], capture_output=True, env=env(**more), cwd=root); return r.returncode, (r.stdout + r.stderr).decode('utf8', 'replace'), time.time() - t
seen = set()
def watched(program, *line, **more):                                   # like go, but looks at its windows all the time: none may be seen
    p = subprocess.Popen([str(program), '--hidden', *map(str, line)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env(**more), cwd=root); out = []; import threading; r = threading.Thread(target=lambda: out.append(p.stdout.read())); r.start(); had = 0
    while p.poll() is None: v = windows(p.pid); had += bool(v); seen.update((c, t) for c, t, s, h in v if s); time.sleep(0.01)
    r.join(); return p.returncode, out[0].decode('utf8', 'replace'), had
def said(d): f = d / 'logs/setup.txt'; return f.read_text(encoding='utf8') if f.exists() else ''

if 'refuse' in only:
    r = go(exe, '--no-game', TMX_OLD_PROCESSOR='1'); right(r[0] == 3 and 'too old' in r[1], f'an old processor: {r[0]}, {r[1].strip()}'); e = W / 'empty'
    r = go(exe, '--play', '--data', e, hidden=False, RECOMPLAUNCHER='1'); right(r[0] == 2 and 'has not been set up' in r[1], f'RecompLauncher, nothing set up: {r[0]}, {r[1].strip()}'); r = go(exe, '--data', e); right(r[0] == 1, f'the setup was closed: {r[0]}'); r = watched(exe, '--snap', W / 'first'); right(r[0] == 1 and r[2] and not seen, f'the first start, closed again: {r[0]}, its window was there and nobody could see it'); right(not (exe.parent / 'data').exists() and early.exists(), 'nothing is left beside the downloaded program')
    half = W / 'half'; half.mkdir(exist_ok=True); shutil.copy2(exe, half); r = go(half / exe.name); s = early.read_text('utf8'); right(r[0] == 3 and 'inside the zip file' in s and not (half / 'data').exists(), 'a program alone, without its folders: ' + s.strip()[-90:])
if 'setup' in only:
    right(not mine.exists(), 'WORK_FOLDER has no installation yet'); t = time.time(); r = watched(exe, '--setup-choices', f'{disc}|{update}|{decrypt}|{place}', '--shortcut-folder', W / 'shortcuts', '--no-shaders', '--no-game', '--snap', W / 'setup'); s = said(data); print(f'  {time.time() - t:.0f} s, code {r[0]}'); right(not seen and r[2], f'no window was seen: {seen or "none"}'); right(not (exe.parent / 'data').exists() and not early.exists() and 'processors' in s.splitlines()[0] and 'Looking at the folder' in s, 'nothing is left beside the downloaded program, its log went along from the first line')
    r2 = go(mine, '--setup', hidden=False, RECOMPLAUNCHER='1'); right(r2[0] == 2 and 'use RecompLauncher' in r2[1] and 'has not been set up' not in r2[1], f'the setup under RecompLauncher: {r2[0]}, {r2[1].strip()}')
    r2 = go(mine, '--setup', '--snap', W / 'setup_again'); right(r2[0] == 1 and said(data).count(' - ') >= 3 and 'Installing' not in said(data) and (W / 'setup_again/00_choose.png').exists(), f'the setup window again, with everything chosen: {r2[0]}'); r = r if r[0] else (int(not mine.exists()), '', 0)
    right(r[0] == 0 and mine.exists() and (data / 'tmx_code.dll').exists(), 'the setup made an installation'); right({p.name for p in place.iterdir()} <= {'Twisted Metal.exe', 'Twisted Metal Configuration.exe', 'Twisted Metal - Guide.pdf', 'README.txt', 'recomplauncher.json', 'bin', 'data'}, 'one program and folders: ' + ', '.join(sorted(p.name for p in place.iterdir())))
    right((data / 'game/disc/PS3_GAME').exists() and (data / 'build/files.txt').exists() and {p.name for p in (W / 'shortcuts').rglob('*.lnk')} >= ({'Twisted Metal.lnk', 'Twisted Metal Configuration.lnk'} if (Path(release) / 'Twisted Metal Configuration.exe').exists() else {'Twisted Metal.lnk'}), 'disc, list of files and shortcut are there'); r = go(mine, '--no-game'); right(r[0] == 0 and said(data).rstrip().endswith('play'), 'the installed copy goes straight to the game'); right((data / 'user/settings.ini').exists() and 'fullscreen = 1' in (data / 'user/settings.ini').read_text('utf8'), 'its first settings: the whole screen'); print('  settings:', re.findall(r'^(?:resolution|window|filtering|aspect|internal\w*) = \S+', (data / 'user/settings.ini').read_text('utf8'), re.M))
if 'repair' in only:
    g = data / 'game'; f = max((p for p in (g / 'disc').rglob('*') if p.is_file()), key=lambda p: p.stat().st_size); good = f.read_bytes(); lost = next(p for p in (g / 'update').rglob('*') if p.is_file() and p.stat().st_size > 1000 and p.name not in ('PARAM.SFO', 'EBOOT.BIN')); was = lost.read_bytes(); dll = data / 'tmx_code.dll'; size = dll.stat().st_size
    r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(data), f'nothing to repair: {r[2]:.1f} s, code {r[0]}')
    x = bytearray(good); x[len(x) // 2] ^= 1; f.write_bytes(x); lost.unlink(); b = dll.read_bytes(); dll.write_bytes(b[:size // 2]); r = go(mine, '--repair', '--no-game', '--no-shaders'); s = said(data)
    right(r[0] == 0 and ' 3 wrong' in s and f.read_bytes() == good and lost.exists() and lost.read_bytes() == was and dll.stat().st_size == size, f'a changed byte, a lost file and half a DLL were repaired: {r[2]:.1f} s, code {r[0]}'); print('   ', '\n    '.join(l for l in s.splitlines() if 'missing or damaged' in l or 'wrong' in l))
    r = go(mine, '--no-game'); right(r[0] == 0 and r[2] < 3 and 'has to be made' not in said(data), f'afterwards it starts as always ({r[2]:.2f} s)')
    p = g / 'disc/PS3_GAME/PARAM.SFO'; keep = p.read_bytes(); p.unlink(); r = go(mine, '--no-game'); right(r[0] == 2 and 'message: The game' in said(data), f'a start without PARAM.SFO asks what to do; closed: {r[0]}'); r = go(mine, '--no-game', RECOMPLAUNCHER='1', hidden=False); right(r[0] == 2 and r[1].strip(), 'under RecompLauncher: ' + r[1].strip()); r = go(mine, '--no-game', '--no-shaders', '--answer', '0'); right(r[0] == 0 and p.read_bytes() == keep, f'the answer Repair brings it back: {r[0]}')
    i = data / 'user/setup.ini'; t = i.read_text('utf8'); i.write_text(re.sub(r'(disc_from|update_from) = .*', r'\1 = X:/gone', t), 'utf8'); f.write_bytes(x); r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 2 and "own copy can bring it back" in said(data) and 'cannot be made again' in said(data), f"without the player's own copy: said, code {r[0]}"); f.write_bytes(good); i.write_text(t, 'utf8')
    r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(data), 'and with the good file again all is well')
    away = W / 'the disc elsewhere'; shutil.rmtree(away, ignore_errors=True); os.replace(g / 'disc', away); subprocess.run(['cmd', '/c', 'mklink', '/J', str(g / 'disc'), str(away)], check=True, capture_output=True); h = away / f.relative_to(g / 'disc'); h.write_bytes(x); r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 2 and 'a link, nothing behind it is changed' in said(data) and h.read_bytes() == bytes(x), f'the disc is a link: a damaged file behind it is named, not deleted: {r[0]}')
    h.write_bytes(good); os.rmdir(g / 'disc'); os.replace(away, g / 'disc'); r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(data), 'back in its place all is well'); right(not running() - before, 'no process is left')
if 'files' in only:
    def flip(p): m = p.stat(); b = bytearray(p.read_bytes()); b[len(b) // 2] ^= 1; p.write_bytes(b); os.utime(p, ns=(m.st_atime_ns, m.st_mtime_ns))
    own = sorted(p for p in (data / 'exe').rglob('*') if p.is_file()); good = {p: p.read_bytes() for p in own}; worst = 0; wrong = []
    for p in own:                                                     # deleted: the next start notices and makes it
        p.unlink(); r = go(mine, '--no-game', '--no-shaders'); worst = max(worst, r[2]); q = go(mine, '--no-game') if p == own[-1] else r
        if r[0] or q[0] or not p.exists() or p.read_bytes() != good[p] or 'has to be made' not in (data / 'logs' / ('setup_before.txt' if q is not r else 'setup.txt')).read_text('utf8'): wrong.append(p.relative_to(data).as_posix()); p.write_bytes(good[p])
    right(own and not wrong, f'each of the {len(own)} files below exe deleted in turn: the start made it again as it was, the longest took {worst:.1f} s {wrong}')
    r = go(mine, '--no-game'); right(r[0] == 0 and 'has to be made' not in said(data), f'afterwards it starts as always ({r[2]:.2f} s)')
    for p in own: flip(p) if p.parent.name != 'spu' or p.name == 'index.json' else None
    r = go(mine, '--repair', '--no-game', '--no-shaders'); s = said(data); right(r[0] == 0 and all(p.read_bytes() == good[p] for p in own) and s.count('damaged and will be made again') >= 8, f'a changed byte in each kind, size and time as before: Repair makes them again ({r[2]:.1f} s)'); print('   ', '\n    '.join(l for l in s.splitlines() if 'made again' in l))
    a, b, c = data / 'exe/v106/EBOOT.elf', data / 'generated/ppu', data / 'build/code/made.txt'; flip(a); f = sorted(b.glob('*.cpp'))[0]; keep = f.read_bytes(); flip(f); (data / 'build/code/ready.txt').write_text('0'); r = go(mine, '--no-game', '--no-shaders'); right(r[0] == 0 and a.read_bytes() == good[a] and f.read_bytes() == keep and 'exe/v106/EBOOT.elf is damaged and is decrypted again' in said(data), f'a damaged program is noticed before anything is translated from it ({r[2]:.1f} s)')
    c.write_text('nonsense', 'utf8'); (data / 'build/code/ready.txt').write_text('0'); l = data / 'build/files.txt'; k0 = l.read_bytes(); flip(l); r = go(mine, '--no-game', '--no-shaders'); right(r[0] == 0 and 'compiling' in said(data), f'the notes of what was made are damaged: everything is made anew ({r[2]:.0f} s)')
    r = go(mine, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and 'list of files is damaged and is made again' in said(data) and l.read_bytes() == k0, f'a damaged list of files is made again as it was: {r[0]}')
    d = data / 'user/setup.ini'; t = d.read_text('utf8'); d.write_text(re.sub('(?m)^decrypt = .*', 'decrypt = X:/gone', t), 'utf8'); a.unlink(); r = go(mine, '--no-game', '--no-shaders', RECOMPLAUNCHER='1', hidden=False); right(r[0] and 'what decrypts them is gone' in said(data) + r[1], f'without what decrypts: said, code {r[0]}, {r[1].strip()[-200:]}'); d.write_text(t, 'utf8'); a.write_bytes(good[a]); r = go(mine, '--no-game', '--no-shaders'); right(r[0] == 0, 'and with it all is well'); right(not running() - before, 'no process is left')
PLAYS = 'kPlaysWithoutUpdate = true;' in (Path(__file__).parents[1] / 'src/sources.h').read_text('utf8')      # does this port offer the game without its update?
if 'without' in only and not PLAYS:
    at = W / 'Not without the update'; r = go(exe, '--setup-choices', f'{disc}|-|{first or decrypt}|{at}', '--shortcut-folder', W / 'shortcuts_not', '--no-shaders', '--no-game', '--snap', W / 'not_without'); right(r[0] != 0 and not (at / 'data/tmx_code.dll').exists(), f'this port does not go on without the update: {r[0]}')
if 'without' in only and PLAYS:
    at = W / 'Without the update'; shutil.rmtree(at, ignore_errors=True); me, d = at / 'Twisted Metal.exe', at / 'data'; ini = lambda: (d / 'user/setup.ini').read_text('utf8'); right(first and not me.exists(), 'there are decrypted files of the disc, and no installation yet'); r = go(exe, '--setup-choices', f'{disc}|-|{first}|{at}', '--shortcut-folder', W / 'shortcuts_without', '--no-shaders', '--no-game', '--snap', W / 'without'); s = said(d)
    right(r[0] == 0 and (d / 'tmx_code.dll').exists() and 'the game as it came on the disc, version 1.00' in s, f'installed without the update: {r[0]}, {r[2]:.0f} s'); r[0] and sys.exit(s[-900:] or early.read_text('utf8')[-900:]); right((d / 'exe/v100/EBOOT.elf').exists() and not (d / 'exe/v106').exists() and not (d / 'game/update').exists() and ' update/' not in (d / 'build/files.txt').read_text('utf8'), 'nothing of the update is there'); right('version = 1.00' in ini(), 'it is remembered')
    r = go(me, '--no-game'); right(r[0] == 0 and r[2] < 3 and said(d).rstrip().endswith('play'), f'the installed copy goes straight to the game ({r[2]:.2f} s)'); r = go(me, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(d), f'nothing to repair: {r[0]}'); (d / 'build/files.txt').unlink(); r = go(me, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(d) and ' update/' not in (d / 'build/files.txt').read_text('utf8'), f'and with a new list of files: {r[0]}')
    f = d / 'exe/v100/EBOOT.elf'; good = f.read_bytes(); m = f.stat(); x = bytearray(good); x[len(x) // 2] ^= 1; f.write_bytes(x); os.utime(f, ns=(m.st_atime_ns, m.st_mtime_ns)); r = go(me, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and f.read_bytes() == good and 'exe/v100/EBOOT.elf is damaged and is decrypted again' in said(d), f'a changed byte in its program is found and made again: {r[0]}')
    save = d / 'user/dev_hdd0/home/00000001/savedata/BCUS98106-MADE-UP/DATA.BIN'; save.parent.mkdir(parents=True); save.write_bytes(b'a made-up save'); t = d / 'user/settings.ini'; t.write_text(t.read_text('utf8').replace('vsync = 1', 'vsync = 0'), 'utf8'); before = t.read_bytes(); dll = (d / 'tmx_code.dll').read_bytes()
    r = go(me, '--setup', '--setup-choices', f'=|{update}|{decrypt}|', '--no-shaders', '--no-game', '--snap', W / 'without_then'); s = said(d); right(r[0] == 0 and 'version = 1.06' in ini() and (d / 'exe/v106/EBOOT.elf').exists() and (d / 'game/update/PARAM.SFO').exists() and 'compiling' in s and dll != (d / 'tmx_code.dll').read_bytes(), f'the update comes later: made again with it, {r[0]}, {r[2]:.0f} s'); right(save.read_bytes() == b'a made-up save' and t.read_bytes() == before, 'the save and the settings are as they were')
    r = go(me, '--no-game'); right(r[0] == 0 and r[2] < 3 and said(d).rstrip().endswith('play'), f'it goes straight to the game ({r[2]:.2f} s)'); r = go(me, '--repair', '--no-game', '--no-shaders'); right(r[0] == 0 and ' 0 wrong' in said(d) and ' update/' in (d / 'build/files.txt').read_text('utf8'), f'nothing to repair: {r[0]}')
def game_data():                                                      # user folder and list are its own; the prepared code is a copy
    d = W / 'gamedata'
    if not d.exists(): shutil.copytree(big, d, ignore=shutil.ignore_patterns('obj', 'shot*', 'generated')); shutil.copytree(Path(big) / 'generated', d / 'generated'); (d / 'build/code/obj').mkdir(exist_ok=True); [os.link(p, d / 'build/code/obj' / p.name) for p in (Path(big) / 'build/code/obj').iterdir()]
    return d
def begin(name, *line, **more):                                       # a start that goes on beside us; waits until the game's window is there (the queue can take long)
    D = W / name; shutil.rmtree(D, ignore_errors=True); D.mkdir(); old = running(); p = subprocess.Popen([*share, *([sys.executable, __file__, '--relay'] if share else []), str(exe), '--hidden', '--data', str(game_data()), *line], env=env(TMX_LOG=str(D / 'log.txt'), TMX_SHOT=str(D), TMX_STAGE_SHOT=str(D), **more), cwd=root, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    while p.poll() is None:
        for x in running() - old:
            if any(c == 'tmx' for c, *_ in windows(x)): return p, x, D
        time.sleep(0.05)
    return p, 0, D
def ended(pid, seconds):
    h = k.OpenProcess(0x100000 | 0x1000, False, pid); c = w.DWORD(999)
    if not h: return -1
    k.WaitForSingleObject(h, int(seconds * 1000)); k.GetExitCodeProcess(h, ctypes.byref(c)); k.CloseHandle(h); return c.value
def close(pid): [u.PostMessageW(w.HWND(h), 0x10, 0, 0) for c, t, s, h in windows(pid) if c == 'tmx']
def log(D): f = D / 'log.txt'; return f.read_text('utf8', 'replace') if f.exists() else ''
def first(D, seconds=60):
    for _ in range(seconds * 10):
        if 'first picture came' in log(D): return True
        time.sleep(0.1)
    return False
def store_whole(d): r = subprocess.run([str(Path(tests) / 'store_check.exe'), str(d)], capture_output=True, text=True); return r.returncode == 0 and not list(d.glob('*.part')), r.stdout.strip()      # every file against its own sum, no halves are left
if 'copy' in only: game_data()
class Unseen:                                                         # a desktop that is never switched to: a program can show its windows there, and nobody sees them
    def __init__(s): u.CreateDesktopW.restype = w.HANDLE; s.name = f'tmx_test_{os.getpid()}'; s.d = w.HANDLE(u.CreateDesktopW(s.name, None, None, 0, 0x10000000, None)); assert s.d, 'no desktop'
    def start(s, *line, **more):
        class Info(ctypes.Structure): _fields_ = [('cb', w.DWORD), ('r', w.LPWSTR), ('desktop', w.LPWSTR), ('title', w.LPWSTR)] + [(n, w.DWORD) for n in ('x', 'y', 'w', 'h', 'cw', 'ch', 'fill', 'flags')] + [('show', w.WORD), ('n', w.WORD), ('p', ctypes.c_void_p), ('i', w.HANDLE), ('o', w.HANDLE), ('e', w.HANDLE)]
        class Made(ctypes.Structure): _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]
        i = Info(); i.cb = ctypes.sizeof(i); i.desktop = s.name; m = Made(); block = ''.join(f'{x}={y}\0' for x, y in sorted(env(TMX_HIDDEN_WINDOW=None, **more).items(), key=lambda q: q[0].upper())) + '\0'; b = ctypes.create_unicode_buffer(block, len(block)); c = ctypes.create_unicode_buffer(subprocess.list2cmdline([str(exe), *map(str, line)]))
        assert k.CreateProcessW(None, c, None, None, False, 0x400, b, root, ctypes.byref(i), ctypes.byref(m)), 'not started'; k.CloseHandle(m.thread); k.CloseHandle(m.process); return m.pid
    def message(s, pid, picture, press, seconds=60):                  # waits for the message, makes a picture of it, presses a button; its title, its buttons, and whether something was seen on the real desktop
        import threading; out = {}
        def run():
            assert u.SetThreadDesktop(s.d); kind = ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM); T = time.time()
            def text(h, f): b = ctypes.create_unicode_buffer(300); f(w.HWND(h), b, 300); return b.value
            while time.time() - T < seconds and 'title' not in out:
                v = []; u.EnumDesktopWindows(s.d, kind(lambda h, _: v.append(h) or True), 0)
                for h in v:
                    q = w.DWORD(); u.GetWindowThreadProcessId(w.HWND(h), ctypes.byref(q))
                    if q.value == pid and text(h, u.GetClassNameW) == '#32770' and u.IsWindowVisible(w.HWND(h)): out['title'] = text(h, u.GetWindowTextW); break
                time.sleep(0.05)
            if 'title' not in out: return
            time.sleep(0.7); c = []; u.EnumChildWindows(w.HWND(h), kind(lambda x, _: c.append(x) or True), 0); out['buttons'] = [text(x, u.GetWindowTextW) for x in c if text(x, u.GetClassNameW) == 'Button' and u.IsWindowVisible(w.HWND(x))]; save_window(h, picture); u.PostMessageW(w.HWND(h), 0x400 + 102, 100 + press, 0)
        t = threading.Thread(target=run); t.start(); seen_ = []
        while t.is_alive(): seen_ += [x[:2] for x in windows(pid) if x[2]]; time.sleep(0.02)
        return out.get('title'), out.get('buttons'), seen_
    def end(s): u.CloseDesktop(s.d)
def save_window(h, file):
    import struct, zlib; g = ctypes.windll.gdi32; [setattr(f, 'restype', w.HANDLE) for f in (u.GetWindowDC, g.CreateCompatibleDC, g.CreateCompatibleBitmap, g.SelectObject)]; r = w.RECT(); u.GetWindowRect(w.HWND(h), ctypes.byref(r)); x, y = r.right - r.left, r.bottom - r.top; dc = w.HANDLE(u.GetWindowDC(w.HWND(h))); m = w.HANDLE(g.CreateCompatibleDC(dc)); b = w.HANDLE(g.CreateCompatibleBitmap(dc, x, y)); g.SelectObject(m, b); u.PrintWindow(w.HWND(h), m, 2)
    head = ctypes.create_string_buffer(struct.pack('<IiiHHIIiiII', 40, x, -y, 1, 32, 0, 0, 0, 0, 0, 0) + bytes(16)); px = ctypes.create_string_buffer(x * y * 4); g.GetDIBits(m, b, 0, y, px, head, 0); a = bytearray(px.raw); a[0::4], a[2::4] = a[2::4], a[0::4]; a[3::4] = b'\xff' * (x * y); part = lambda n, d: struct.pack('>I', len(d)) + n + d + struct.pack('>I', zlib.crc32(n + d))
    Path(file).write_bytes(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', x, y, 8, 6, 0, 0, 0)) + part(b'IDAT', zlib.compress(b''.join(b'\0' + a[i * x * 4:(i + 1) * x * 4] for i in range(y)))) + part(b'IEND', b'')); g.DeleteObject(b); g.DeleteDC(m); u.ReleaseDC(w.HWND(h), dc)
REPORT = 'L"Save a report"' in (Path(__file__).parents[1] / 'src/app.cpp').read_text('utf8')      # part "extras": one button more in these messages
if 'stops' in only:
    g = game_data(); i = g / 'user/setup.ini'; code = Path(tests).resolve() / 'bad_code.dll'; assert code.exists(), code; mark = g / 'build/run/running.txt'; places = lambda: [re.findall(rf'(?m)^{n} = (.*)', i.read_text('utf8').split('[setup]')[-1]) for n in ('disc', 'update', 'decrypt', 'disc_from', 'update_from')]; was = places()
    r = go(exe, '--prepare', '--data', g, '--no-shaders'); right(r[0] == 0 and r[1].strip().endswith('progress 1 Already built') and places() == was and all(was), f'prepared once more without saying the places again: {r[0]}, {r[2]:.0f} s, {r[1].strip().splitlines()[-1]}')
    s = i.read_text('utf8'); i.write_text(re.sub('(?m)^(disc|disc_from) = .*', r'\1 = X:/gone', s), 'utf8'); r = go(exe, '--prepare', '--data', g, '--no-shaders'); right(r[0] == 2 and 'wrong-input game' in r[1] and 'remembered from the last setup: X:' in r[1], f'a remembered place that is gone: {r[0]}, {r[1].strip()}'); i.write_text(s, 'utf8'); r = go(exe, '--prepare', '--data', W / 'never', '--no-shaders'); right(r[0] == 2 and 'Nothing was chosen.' in r[1], f'nothing said and nothing remembered: {r[0]}, {r[1].strip()}')
    def stop(how, *line, hidden=True, **more): r = go(exe, '--data', g, '--no-shaders', *line, hidden=hidden, **{'BAD_CODE': how, 'TMX_CODE': str(code), **more}); return r[0] & 0xffffffff, said(g), r
    def told(s): return ' '.join(re.findall(r'(?s)message: (.*?)(?=\n\d\d:\d\d:\d\d\.\d{3}  |\Z)', s)).replace('\n', ' ')
    def next_ends():                                                  # the one that is started after it runs into the same fault: nobody answers there, so it ends
        time.sleep(0.5)
        for _ in range(1200):
            if not running() - before: return
            time.sleep(0.1)
    c, s, r = stop('null'); right(c == 3 and 'Repair would not help' in told(s) and re.search('The reason: the (port|program) itself failed: exception C0000005', told(s)) and 'log.txt' in told(s) and r[2] < 15, f'fails in its first call, all files are right: code {c} after {r[2]:.1f} s'); print('    ', told(s))
    c, s, r = stop('null', '--answer', '0'); next_ends(); right(c == 3 and (g / 'logs/setup.txt').read_text('utf8').count('message: The game had to stop') == 1 and '--play' not in s and 'has to be made' not in said(g), 'Start again starts it again')
    c, s, r = stop('raise'); right(c == 3 and 'The reason: the program itself failed: exception E0545354' in told(s), f'an exception that is nobody\'s business: {c}, {told(s)[-190:]}')
    v = [stop('stack') for _ in range(8)]; right(all(c == 4 and 'needed more stack than it has' in told(s) and 'ended with code 4' in s for c, s, r in v), f'no stack left, 8 times: {[c for c, *_ in v]}, {told(v[-1][1])[-190:]}')
    c, s, r = stop('stack', TMX_SECONDS='60'); right(c == 4 and not told(s) and r[2] < 8, f'the same in a test with a time limit: nobody is told, code {c} after {r[2]:.1f} s')
    c, s, r = stop('fast'); right(c == 0xC0000409 and not told(s) and 'no picture' in mark.read_text(), f'ended by Windows at once, without a word: {c:X}'); c, s, r = stop('null', '--answer', str(2 + REPORT)); right(c == 2 and 'ended suddenly last time' in told(s) and 'STOPPED' not in log(g / 'build/run') and (g / 'build/run/log_before.txt').exists() and not mark.exists(), f'the next start says it: {c}'); print('    ', told(s))
    c, s, r = stop('version'); right(c == 3 and 'tmx_code.dll. Repair makes it again' in told(s) and 'belongs to another version' in told(s), f'the code of another version: {c}'); print('    ', told(s)); dll = g / 'tmx_code.dll'; b = dll.read_bytes()
    c, s, r = stop('version', '--answer', '0'); next_ends(); right(dll.stat().st_size == len(b) and not (g / 'tmx_code.old').exists() and 'compiling' in (g / 'logs/setup.txt').read_text('utf8') + (g / 'logs/setup_before.txt').read_text('utf8'), 'Repair joins it anew')
    c, s, r = stop('null', TMX_CODE=str(W / 'not_there.dll')); right(c == 3 and 'missing or damaged (error 126)' in told(s) and 'Repair makes it again' in told(s), f'no code at all: {told(s)[-260:]}')
    e = g / 'exe/v106/EBOOT.elf'; b = e.read_bytes(); m = e.stat()
    def harm(): m = e.stat(); mark.unlink(missing_ok=True); e.write_bytes(b[:999999] + bytes([b[999999] ^ 1]) + b[1000000:]); os.utime(e, ns=(m.st_atime_ns, m.st_mtime_ns))
    t = i.read_text('utf8'); harm(); i.write_text(re.sub('(?m)^decrypt = .*', 'decrypt = X:/gone', t), 'utf8'); c, s, r = stop('null'); right(c == 3 and 'One file is missing or damaged: exe/v106/EBOOT.elf.' in told(s) and 'choose a good copy of the game in the setup' in told(s) and 'Repair' not in told(s), f'a damaged file that cannot be made again, no Repair: {told(s)[:330]}'); i.write_text(t, 'utf8')
    e.write_bytes(b); os.utime(e, ns=(m.st_atime_ns, m.st_mtime_ns)); go(exe, '--data', g, '--no-game', '--no-shaders'); m = e.stat(); harm(); c, s, r = stop('null', '--answer', '0'); next_ends(); right(c == 3 and 'One file is missing or damaged: exe/v106/EBOOT.elf. Repair makes it again' in told(s) and e.read_bytes() == b, 'the same with what decrypts: Repair is offered, and the file is as it was')
    harm(); c, s, r = stop('null'); c, s, r = stop('null'); right('EBOOT.elf is damaged and is decrypted again' in s and e.read_bytes() == b and 'Repair would not help' in told(s), 'the same without an answer: the next start looks at everything first and makes it again by itself') or print('    ', e.read_bytes() == b, s[-1500:])
    c, s, r = stop('null', hidden=False, RECOMPLAUNCHER='1', TMX_HIDDEN_WINDOW='1'); right(c == 3 and len(re.findall('The game had to stop: the (?:port|program) itself failed', r[1])) == 1 and 'Repair would not help' in r[1], f'under RecompLauncher it is one line: {[l for l in r[1].splitlines() if "had to stop" in l]}')
    lost = g / 'game/update/ICON0.PNG'; keep = lost.read_bytes(); lost.unlink(); c, s, r = stop('null'); right('One file is missing or damaged: update/ICON0.PNG. Repair makes' in told(s), 'a lost file of the update, the player\'s own is there: Repair'); i.write_text(re.sub('(?m)^update_from = .*', 'update_from = X:/gone', t), 'utf8'); c, s, r = stop('null'); right('update/ICON0.PNG.' in told(s) and 'choose a good copy of the game in the setup' in told(s) and 'Repair' not in told(s), 'and when that is gone: no Repair'); lost.write_bytes(keep); i.write_text(t, 'utf8')
    U = Unseen(); line = ('--data', g, '--no-shaders'); rep = ['Save a report'] if REPORT else []
    try:                                                              # as the player sees it
        x = U.start(*line, BAD_CODE='null', TMX_CODE=str(code)); v = U.message(x, W / 'stops_right.png', 2 + REPORT); c = ended(x, 20); right(v == ('Twisted Metal', ['Start again', 'Show the log', *rep, 'Close'], []) and c == 3, f'the message, all files right: {v}, {c}')
        harm(); x = U.start(*line, BAD_CODE='null', TMX_CODE=str(code)); v = U.message(x, W / 'stops_damaged.png', 1 + REPORT); c = ended(x, 20); right(v == ('Twisted Metal', ['Repair', *rep, 'Close'], []) and c == 3, f'the message, a damaged file: {v}, {c}'); r = go(exe, '--no-game', '--no-shaders', '--data', g); right(r[0] == 0 and e.read_bytes() == b, 'closed there, and the next start makes it again by itself')
        x = U.start(*line, BAD_CODE='fast', TMX_CODE=str(code)); c = ended(x, 20) & 0xffffffff; x = U.start(*line, BAD_CODE='null', TMX_CODE=str(code)); v = U.message(x, W / 'stops_last.png', 2 + REPORT); c2 = ended(x, 20); right(v == ('Twisted Metal', ['Play', 'Show the log', *rep, 'Close'], []) and c == 0xC0000409 and c2 == 2, f'ended without a word, and the next start: {v}, {c:X}, {c2}')
        x = U.start(*line, BAD_CODE='stack', TMX_CODE=str(code)); v = U.message(x, W / 'stops_stack.png', 2 + REPORT); c = ended(x, 20); right(v[0] == 'Twisted Metal' and not v[2] and c == 4, f'no stack left: {v}, {c}')
    finally: U.end()
    mark.unlink(missing_ok=True); right(not running() - before, 'no process is left')
if 'window' in only:
    r = go(exe, '--no-game', '--no-shaders', '--data', game_data()); right(r[0] == 0, f'the code belongs to this version ({r[2]:.0f} s)')
    # closed at once is a normal end, 0: while the shaders are still being prepared, and with the shaders ready
    g = game_data(); i = g / 'user/setup.ini'; shutil.rmtree(g / 'build/run/shaders', ignore_errors=True); i.write_text(re.sub(r'(?m)^(driver|graphics) = .*', r'\1 = ', i.read_text('utf8')), 'utf8'); p, x, D = begin('early_preparing'); close(x); t = time.time(); c = ended(x, 40); right(c == 0 and 'the shaders have to be made' in said(g) and 'the game begins' not in said(g) and not (g / 'build/run/running.txt').exists(), f'closed at once, shaders not ready: ended with {c} after {time.time() - t:.1f} s, and nothing is remembered as a sudden end'); p.wait()
    p, x, D = begin('preparing'); right(first(D, 400), 'the next start makes them and plays'); close(x); right(ended(x, 60) == 0, 'closed'); p.wait()
    for turn in range(3): p, x, D = begin('early'); close(x); t = time.time(); c = ended(x, 40); right(c == 0, f'closed at once, shaders ready: ended with {c} after {time.time() - t:.1f} s'); p.wait()
    p, x, D = begin('normal'); v = windows(x); right([(c, t) for c, t, s, h in v if c == 'tmx'] == [('tmx', 'Twisted Metal')] and not any(s for *_, s, h in v), f'one window with the right name: {[z[:3] for z in v]}'); right(first(D), 'the first picture came'); print('   ', *re.findall(r'the (?:window is there|game\'s first picture came) \d+ ms', log(D)), sep='\n    ')
    time.sleep(6); v = windows(x); right(not any(s for *_, s, h in v), 'nothing was shown beside it'); close(x); t = time.time(); c = ended(x, 60); right(c == 0, f'the X: ended with {c} after {time.time() - t:.1f} s'); p.wait(); time.sleep(0.5); right(not running() - before, 'no process is left'); right(not (game_data() / 'build/run/running.txt').exists(), 'the mark of a running game is gone')
    p, x, D = begin('killed'); first(D); end(x); p.wait(); right((game_data() / 'build/run/running.txt').exists(), 'after a sudden end the mark is there')
    dll = game_data() / 'tmx_code.dll'; b = dll.read_bytes(); m = dll.stat(); i = len(b) // 2; dll.write_bytes(b[:i] + bytes([b[i] ^ 1]) + b[i + 1:]); os.utime(dll, ns=(m.st_atime_ns, m.st_mtime_ns)); p, x, D = begin('healed'); right(first(D, 200) and 'damaged and will be made again' in said(game_data()) and dll.stat().st_size == len(b), 'and the next start finds the damaged DLL and makes it again'); close(x); right(ended(x, 60) == 0, 'closed'); p.wait()
    p, x, D = begin('leave', TMX_LEAVE='7,quit'); first(D); c = ended(x, 60); right(c == 0, f'QUIT TO DESKTOP from inside: {c}'); p.wait()
if 'leave' in only:
    def next_one(old):                                                # the process that the first one starts at its end
        for _ in range(4000):
            if v := running() - old: return v.pop()
            time.sleep(0.005)
        return 0
    g = game_data(); before = running(); p, x, D = begin('restart', TMX_LEAVE='7,restart'); first(D); s = subprocess.run([str(exe), '--hidden', '--data', str(g)], env=env(), cwd=root); right(s.returncode == 0 and 'runs already' in said(g), 'a second start beside it ends at once'); right(ended(x, 40) == 0, 'start again: the first ended'); y = next_one(before | {x}); right(y and first(D), 'and the next one plays'); p.wait(); end(y); time.sleep(1)
    p, x, D = begin('to_setup', TMX_LEAVE='7,setup'); c = [-1]; first_ends = threading.Thread(target=lambda: c.__setitem__(0, ended(x, 60))); first_ends.start(); y = next_one(before | {x}) if x else 0; c2 = ended(y, 40) if y else -1; first_ends.join(); c = c[0]; right(c == 0 and c2 == 1 and 'Setup: ' in said(g) and 'the game begins' not in said(g), f'the setup from the game: {c}, closed there: {c2}'); p.wait(); c and print('    the program ended with', p.returncode, '| found:', x, y, '| it wrote:', *said(g).strip().splitlines(), sep='\n      ')
    p, x, D = begin('ends'); first(D); close(x); p2, x2, D2 = begin('comes'); right(x2 and first(D2) and 'runs already' not in said(g), 'started again while the first was still ending: it waits for that and plays' + ''.join(re.findall(r'  (it has ended after .*)', said(g)))); right(ended(x, 40) == 0, 'the first ended'); close(x2); right(ended(x2, 40) == 0, 'and so did the second'); p.wait(); p2.wait()
    p, x, D = begin('off'); first(D); time.sleep(2); [u.SendMessageW(w.HWND(h), 0x16, 1, 0) for c, t, s, h in windows(x) if c == 'tmx']; c = ended(x, 20); right(c == 0 and 'Windows is being shut down' in log(D), f'Windows is shut down: {c}'); p.wait()
    r = go(exe, '--prepare', '--game', disc, '--update', g / 'game/update', '--decrypt', decrypt, '--data', g, '--no-shaders'); right(r[0] == 0 and (g / 'build/files.txt').exists(), f'the list of files, {r[2]:.0f} s: {r[1].strip().splitlines()[-1] if r[1].strip() else ""}')
    lost = g / 'game/update/ICON0.PNG'; keep = lost.read_bytes(); lost.unlink(); i = g / 'user/setup.ini'; i.write_text(re.sub('update_from = .*', lambda m: 'update_from = ' + update, i.read_text('utf8')), 'utf8'); p, x, D = begin('lost', '--answer', '0'); c = ended(x, 40); y = next_one(before | {x}); right(c == 0 and 'files looked at, 1 wrong' in (g / 'logs/setup_before.txt').read_text('utf8') + said(g), f'a lost file is noticed while the game runs: {c}')
    for _ in range(600):
        if lost.exists() and 'the game begins' in said(g): break
        time.sleep(0.1)
    right(lost.exists() and lost.read_bytes() == keep, 'Repair brings it back and the game starts again'); time.sleep(3); close(y); right(ended(y, 60) == 0, 'closed'); p.wait(); time.sleep(0.5); right(not running() - before, 'no process is left'); shutil.rmtree(g)      # it holds the small disc now, with which the game stays black: the next part makes the folder anew
if 'work' in only:                                                    # an error while something is made, tried again with Enter; the shaders for a new driver, skipped with Esc and made at the next start
    g = game_data(); i = g / 'user/setup.ini'; dll = g / 'tmx_code.dll'; key = lambda pid, vk: [u.PostMessageW(w.HWND(h), 0x100, vk, 1) for c, t, s, h in windows(pid) if c == 'tmx']
    def until(text, seconds):
        for _ in range(int(seconds * 10)):
            if text in said(g): return True
            time.sleep(0.1)
        return False
    right((exe.parent / 'bin/tools/shaders.txt').exists(), 'the release can make shaders ahead'); (g / 'build/code/ready.txt').write_text('0'); (g / 'build/code/made.txt').write_text(re.sub(r'(?m)^tmx_code.dll.*\n', '', (g / 'build/code/made.txt').read_text('utf8')), 'utf8', newline='\n'); f = open(dll, 'rb'); p, x, D = begin('error', TMX_STAGE_WAIT='1'); time.sleep(1)
    for _ in range(300):
        if "Couldn't replace tmx_code.dll" in (log(D) if (D / 'log.txt').exists() else ''): break
        time.sleep(0.1)
    right("Couldn't replace tmx_code.dll" in log(D) and 'the game begins' not in said(g), 'a DLL that another program holds: the error stands in the window'); close(x); c = ended(x, 60); right(c == 1, f'closed there: it did not work, so {c}'); p.wait(); p, x, D = begin('held_again', TMX_STAGE_WAIT='1'); [time.sleep(0.1) for _ in range(1500) if "Couldn't replace tmx_code.dll" not in log(D)]; right("Couldn't replace tmx_code.dll" in log(D), 'the same once more'); time.sleep(1); f.close(); key(x, 0x0D); right(until('the game begins', 60) and first(D), 'Enter tries again, and the game starts'); close(x); ended(x, 60); p.wait()
    i.write_text(re.sub('(driver|graphics) = .*', r'\1 = another one', i.read_text('utf8')), 'utf8'); p, x, D = begin('skipped'); right(until('the shaders have to be made: New graphics card or driver', 10), 'another driver: the shaders are made, and the window says so'); time.sleep(0.3); early = 'the game begins' not in said(g); key(x, 0x1B); right(early, 'Esc came while they were being made'); t = time.time(); right(until('the game begins', 30), f'Esc goes on without them ({time.time() - t:.1f} s)'); right(re.search(r'the shaders were stopped within \d+ ms', said(g)) and (not tests or store_whole(g / 'build/run/shaders')[0]), 'the program that made them ended by itself, its store is whole: ' + ''.join(re.findall('shaders were stopped .*', said(g)))); right(first(D), 'and the game starts'); close(x); ended(x, 60); p.wait(); mine_ = lambda: i.read_text('utf8').split('[setup]')[-1]; right('another one' in mine_(), 'the next start will make them')      # [launcher]: what an older version of the port wrote, never changed
    t = time.time(); p, x, D = begin('shaders'); right(until('the game begins', 200) and 'another one' not in mine_(), f'they are made, {time.time() - t:.0f} s'); right(first(D), 'and the game starts'); close(x); right(ended(x, 60) == 0, 'closed'); p.wait(); note = re.findall('driver = .*', i.read_text('utf8')); p, x, D = begin('nothing'); right(until('the game begins', 20) and 'shaders have to be made' not in said(g) and 'looking at the graphics card' not in said(g), 'the next start has nothing to do and asks no driver'); close(x); ended(x, 60); p.wait(); right(re.findall('driver = .*', i.read_text('utf8')) == note and len(note) == 1 and note[0].count('port ') == 1, 'and what it remembers of the driver stays as it is')
if 'match' in only:
    PRESS = '0:cross 2:down 3:cross 7:down 7.4:down 7.8:down 8.2:left 8.6:left 9:left 9.4:left 9.8:left 10.2:down 10.6:down 11:down 11.4:right 11.8:down 12.2:right 13.6:cross 19.1:cross'      # seconds after the main menu: on a busy PC it comes late
    hands = W / 'match_press.txt'; hands.write_text(''); press = lambda b: open(hands, 'a').write(f'0:{b}\n')
    p, x, D = begin('match', TMX_FULLSCREEN='1', TMX_PRESS='@' + hands.as_posix(), TMX_YES=None, TMX_SHOT_AT='+20s'); first(D); T = time.time()
    while time.time() - T < 150 and 'EXIT GAME is in the main menu' not in log(D): time.sleep(0.2)
    right('EXIT GAME is in the main menu' in log(D), 'the main menu is there'); time.sleep(3); T = time.time()
    for one in PRESS.split(): t, b = one.split(':'); time.sleep(max(0, T + float(t) - time.time())); press(b)
    time.sleep(35)
    close(x); time.sleep(4); right('the player is asked' in log(D), 'closing in a match asks'); right(any(D.glob('asked_*.png')), 'the question can be looked at: match/asked_*.png'); time.sleep(3); press('circle'); time.sleep(5); right('the player stays' in log(D) and ended(x, 1) == 259, 'circle: the player stays and the game goes on'); close(x); time.sleep(2); right(ended(x, 0.1) == 259, 'asked again'); close(x); t = time.time(); c = ended(x, 60); right(c == 0, f'a second wish closes: {c} after {time.time() - t:.1f} s'); p.wait()
if 'closing' in only or 'closing_busy' in only:                       # the store is emptied but for the programs, so that the game itself has all its shaders to make
    g = game_data(); st = g / 'build/run/shaders'; crew = []; keep = W / 'shaders kept'; busy = 'closing_busy' in only
    if not keep.exists(): shutil.copytree(st, keep)
    try:
        if busy: crew = [subprocess.Popen([sys.executable, '-c', 'while True: pass']) for _ in range(os.cpu_count())]; time.sleep(1)
        for name, wait in (('closing_soon', 0.0), ('closing_1', 1.0), ('closing_4', 4.0))[1 if busy else 0:2 if busy else 3]:      # the busy one only once: everybody else on this PC has to wait for it
            shutil.rmtree(st); shutil.copytree(keep, st)
            for n in ('pipelines', 'pipelines_late', 'ready'): (st / n).unlink(missing_ok=True)
            p, x, D = begin(name, '--no-shaders'); right(first(D, 100), 'the first picture came'); time.sleep(wait); unready = 'pipelines and general parts are ready' not in log(D); close(x); t = time.time(); c = ended(x, 40); took = time.time() - t; whole, words = store_whole(st); made = re.findall(r'shaders: (\d+) prepared', log(D))
            right(c == 0 and took < 3 and (unready or wait > 2), f'{name}{" with a busy PC" if busy else ""}: ended with {c} after {took:.2f} s, shaders still being made: {unready}, {made} made'); right(whole, f'the store is whole: {words}'); p.wait()
    finally:
        for q in crew: q.kill()
        shutil.rmtree(st); shutil.copytree(keep, st)
print('NOT RIGHT: ' + '; '.join(bad) if bad else 'everything was right'); sys.exit(bool(bad))
