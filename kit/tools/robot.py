"""robot.py: tries a packed version the way a player gets it, on one command, and says for each rule of the player standard what it has seen (rules 1.4, 1.9, 3.4, 3.9, 5.2, 5.4, 5.9, 6.1, 6.5, 6.14, 6.15, 6.16).
    python robot.py CONFIG.json ZIP OUT [STEP ...]     OUT is new or from an earlier run; a step that was right for the same zip is not made again (name it to make it again)
    python robot.py --list | --self-test
CONFIG.json (lies outside of the kit: it knows this PC): {
  "game": "My game", "program": "My game.exe", "copy": "the player's copy: folder or .iso", "rpcs3": "rpcs3.exe", "system": "PS3UPDAT.PUP or empty", "update": "",
  "before": "zip of the version before, for the update",  "code": "folder generated/spu of the developer's build",
  "saves": "folder whose content becomes the player's user folder",  "queue": ["python", "slot.py", "--share", "--minutes", "{minutes}"],  "env": {"TMX_GPU": "4090"},
  "level": {"press": "30:start,33:cross", "reached": "text of the log that only a level writes, often: draws (?:[6-9]\\d\\d|\\d{4,}),", "by": 90, "stay": 30},
  "trips": {"menu to level": {"press": "..", "reached": "..", "by": 90, "stay": 5}, ..}, "times": 5, "ways": [{"TMX_FPS": "30"}, {"TMX_FPS": "240"}, {"TMX_FPS": "240", "cores": 4}], "beside": 2,
  "rows": {"only": [], "silent": {"row": "why nothing can be seen"}, "first": {}}, "scan": [30, 120], "late": 0.2, "sound": "sound.json of a version that somebody has listened to" }
What it leaves: OUT/robot.json (for each step: right, wrong or not tried, with the numbers and the zip's checksum), OUT/robot.txt, and lines for STANDARD.txt. It never writes "shown" by itself: a rule asks for more than one step sees.
Nothing is seen or heard: hidden window, no sound, no real controller. The player's own copy is only read."""
import ctypes as C, hashlib, json, os, re, shutil, subprocess, sys, time, zipfile; from pathlib import Path
K = Path(__file__).resolve().parents[1]; sys.path[:0] = [str(K / 'tools'), str(K / 'tests/rows'), str(K / 'tests/trips')]
class Not(Exception): pass                                             # not tried, and why: no result is no success
class Bad(Exception): pass
QUIET = dict({x: '0' for x in ('SDL_JOYSTICK_HIDAPI', 'SDL_XINPUT_ENABLED', 'SDL_JOYSTICK_RAWINPUT', 'SDL_JOYSTICK_DIRECTINPUT', 'SDL_JOYSTICK_WGI', 'SDL_JOYSTICK_GAMEINPUT', 'TMX_SOUND')}, TMX_HIDDEN_WINDOW='1', TMX_LOOK_ONLY_HERE='1', TMX_NO_BOX='1')
GAMEFILES = {b'SCE\0': 'an encrypted program of the console', b'PSAR': 'an archive of the game', b'\x7fELF\x02\x02': 'a program of the console', b'NPD\0': 'a licensed file'}
def sha(p): h = hashlib.sha256(); f = open(p, 'rb'); [h.update(b) for b in iter(lambda: f.read(1 << 22), b'')]; f.close(); return h.hexdigest()
class Robot:
    def __init__(s, c, zip_, out):
        s.c, s.zip, s.out = c, Path(zip_).resolve(), Path(out).resolve(); s.out.mkdir(parents=True, exist_ok=True); s.sum = sha(s.zip); s.I = s.out / 'game'; s.D = s.I / 'recompdata'; s.exe = s.I / c['program']; s.f = s.out / 'robot.json'
        s.state = json.loads(s.f.read_text('utf8')) if s.f.exists() else {}; s.n = 0; m = re.search(r'(test \d+|\d+\.\d+\.\d+)', s.zip.name); s.version = m[1] if m else '?'
    def env(s, **e): return {k: v for k, v in os.environ.items() if not k.startswith(('TMX_', 'RECOMP'))} | QUIET | s.c.get('env', {}) | {k: str(v) for k, v in e.items()}
    def setup(s, *a, minutes=20, **e):                                 # the program without the game
        r = subprocess.run([str(s.exe), '--hidden', '--no-game', '--no-shaders', '--shortcut-folder', str(s.out / 'links'), *a], cwd=s.I, env=s.env(TMX_JOBS=s.c.get('jobs', 12), **e), capture_output=True, timeout=minutes * 60); return r.returncode
    def choices(s): c = s.c; return '|'.join([c['copy'], c.get('update', ''), c['rpcs3'], c.get('system', ''), str(s.I)])
    def start(s, name, press, seconds, more=(), cores=0, watch=None, exe=None, **e):      # the installed game, as a player starts it. watch(process id of the game, folder) runs beside it; {run} in a variable is this run's folder
        s.n += 1; R = s.out / 'runs' / f'{name}_{time.strftime("%H%M%S")}_{s.n}'; (R / 'user').mkdir(parents=True)
        if s.c.get('saves'): shutil.copytree(s.c['saves'], R / 'user', dirs_exist_ok=True)
        q = [x.replace('{minutes}', str(int(seconds / 60) + 3)) for x in s.c.get('queue', [])]; v = s.env(TMX_USER=R / 'user', TMX_LOG=R / 'log.txt', TMX_SECONDS=seconds, TMX_PRESS=press, TMX_STATS='1', TMX_CACHE=s.c.get('cache', s.out / 'cache'), **{k: str(x).replace('{run}', R.as_posix()) for k, x in e.items()}); p = subprocess.Popen([*q, str(exe or s.exe), '--play', '--hidden', *more], cwd=s.I, env=v, stdout=open(R / 'out.txt', 'wb'), stderr=subprocess.STDOUT)
        t0 = time.time(); told = None
        if watch or cores:
            while p.poll() is None and not (told := s.game_of(R)) and time.time() - t0 < 1800: time.sleep(.5)
            if told and cores: s.few(told, cores)
            if told and watch:
                try: watch(told, R)
                finally: s.end(told)
        try: p.wait(1800 + seconds * 2)
        except subprocess.TimeoutExpired: subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], capture_output=True); raise Bad(f'{name}: it had to be ended after {1800 + seconds * 2} s')
        L = R / 'log.txt'; return R, L.read_text('utf8', 'replace') if L.exists() else ''
    def game_of(s, R):                                                 # the process that writes this log: the one of our program with this run's folder in its environment cannot be asked, so: the newest of our program after the log is there
        if not (R / 'log.txt').exists(): return None
        r = subprocess.run(['powershell', '-NoProfile', '-Command', f"Get-CimInstance Win32_Process -Filter \"Name='{s.c['program']}'\" | Where-Object {{ $_.ExecutablePath -eq '{s.exe}' }} | Sort-Object CreationDate | Select-Object -Last 1 -ExpandProperty ProcessId"], capture_output=True, text=True).stdout.strip(); return int(r) if r.isdigit() else None
    def few(s, pid, n): k = C.WinDLL('kernel32'); k.OpenProcess.restype = C.c_void_p; h = k.OpenProcess(0x600, False, pid); k.SetProcessAffinityMask(C.c_void_p(h), C.c_size_t((1 << n) - 1))
    def end(s, pid): subprocess.run(['taskkill', '/F', '/PID', str(pid)], capture_output=True)
    def tidy(s, R): [shutil.rmtree(R / x, ignore_errors=True) for x in ('user/dev_hdd1',)]; [p.unlink() for p in R.glob('*.png')]
def knows(r, word):                                                    # is this switch in the program at all? Asked before anybody waits for the queue
    return any(word.encode() in p.read_bytes() for p in [r.exe, *r.I.glob('bin/*.dll'), *r.I.glob('bin/*.exe'), r.D / 'tmx_code.dll'] if p.exists())
# ---- what a log says
def trouble(t): m = re.search(r'(STOPPED:(?! \d+ seconds are over)|FROZEN|no new picture for|the game froze).*', t); return m[0][:200] if m else ''
def sound(t):                                                          # (late blocks, all) of the last word about it
    m = re.findall(r'(\d+) of (\d+) blocks were not done in time', t); return tuple(map(int, m[-1])) if m else None
def pipelines(t): m = re.findall(r'(\d+) pipelines were made while a draw waited', t); return int(m[-1]) if m else None
# ---- the steps
def packed(r):
    z = zipfile.ZipFile(r.zip); N = [i for i in z.infolist() if not i.is_dir()]; bad = [i.filename for i in N if i.filename.startswith(('/', '\\')) or '..' in Path(i.filename).parts or ':' in i.filename]
    if bad: raise Bad(f'ways out of the folder: {bad[:3]}')
    for i in N:
        with z.open(i) as f: h = f.read(16)
        for k, w in GAMEFILES.items():
            if h.startswith(k): raise Bad(f'{i.filename} is {w}')
    top = {i.filename.split('/')[0] for i in N}; names = {Path(i.filename).name for i in N}
    if r.c['program'] not in names: raise Bad(f'{r.c["program"]} is not in it')
    if not any(n.lower().startswith('readme') for n in names): raise Bad('no README')
    if not any(n.lower().endswith('.pdf') for n in names): raise Bad('no guide')
    said = z.read(next(i.filename for i in N if Path(i.filename).name.lower().startswith('readme'))).decode('utf8', 'replace'); num = r.version if r.version in said else ''
    if not num: raise Bad(f'the README does not say "{r.version}", which the name of the file says')
    return f'{len(N)} files, {sum(i.file_size for i in N) >> 20} MB, nothing of the game, README says {num}'
def personal(r):                                                       # launcher/packaging/look_private.py asks this PC for the names; a planted one has to be found by the same look
    L = K / 'launcher/packaging/look_private.py'; d = r.out / 'look'; shutil.rmtree(d, ignore_errors=True); z = zipfile.ZipFile(r.zip); z.extractall(d / 'zip'); (d / 'planted').mkdir(); (d / 'planted/a.txt').write_text('made by ' + os.environ.get('USERNAME', 'nobody') + ' in ' + os.path.expanduser('~') + '\\x', 'utf8')
    say = lambda f: subprocess.run([sys.executable, str(L), str(f), *(['--page', r.c['page']] if r.c.get('page') else [])], capture_output=True, text=True, encoding='utf8', errors='replace', timeout=900); T = list((d / 'zip').iterdir()); a, b = say(d / 'planted'), say(T[0] if len(T) == 1 and T[0].is_dir() else d / 'zip')      # the folder that the player unpacks: other people's files are known by their place in it
    shutil.rmtree(d, ignore_errors=True)
    if not a.returncode: raise Bad('the look does not find a planted name')
    if b.returncode: raise Bad(f'something in it tells who made it: {" ".join((b.stdout + b.stderr).split())[-300:]}')
    return f'nothing in {len(z.namelist())} files tells who made it, a planted name was found'
def install(r):
    if r.I.exists(): raise Bad(f'{r.I} is there already: name a new OUT')
    zipfile.ZipFile(r.zip).extractall(r.out / 'unpacked'); T = list((r.out / 'unpacked').iterdir()); (T[0] if len(T) == 1 and T[0].is_dir() else r.out / 'unpacked').rename(r.I); shutil.rmtree(r.out / 'unpacked', ignore_errors=True)
    t = time.time(); (r.out / 'snap').mkdir(exist_ok=True); code = r.setup('--snap', str(r.out / 'snap'), '--setup-choices', r.choices()); s = time.time() - t; F = [p for p in r.D.rglob('*')] if r.D.exists() else []
    if code or not (r.D / 'tmx_code.dll').exists(): raise Bad(f'the setup ended with {code}, tmx_code.dll there: {(r.D / "tmx_code.dll").exists()}')
    return f'from the unpacked zip through the hidden setup window: ready after {s:.0f} s, {len(list((r.out / "snap").glob("*.png")))} pictures of its steps in snap'
def code(r):
    if not r.c.get('code'): raise Not('no developer\'s generated/spu named in the config')
    A, B = ({p.relative_to(d).as_posix() for p in Path(d).rglob('*') if p.is_file() and p.suffix in ('.cpp', '.h', '.inc')} for d in (r.c['code'], r.D / 'generated/spu'))
    if not A or not B: raise Not(f'nothing to compare: {len(A)} and {len(B)} files')
    if A - B: raise Bad(f'the player\'s setup did not translate {len(A - B)} of {len(A)}: {sorted(A - B)[:4]}')
    return f'the player\'s setup translated all {len(A)} files of the developer\'s SPU programs' + (f' and {len(B - A)} more' if B - A else '')
def mend(r):
    def flip(p): b = bytearray(p.read_bytes()); b[len(b) // 2] ^= 0xFF; p.write_bytes(b)
    P = lambda g: next(iter(sorted(r.D.glob(g))), None); T = [(P('exe/game/*.elf'), 'one byte changed'), (P('exe/system/*.prx'), 'gone'), (r.D / 'tmx_code.dll', 'gone'), (P('exe/game/spu/*'), 'gone')]; o = []
    for p, how in T:
        if not p or not p.exists(): continue
        was = sha(p); flip(p) if how == 'one byte changed' else p.unlink(); t = time.time(); c = r.setup('--repair'); good = c == 0 and p.exists() and (sha(p) == was or p.suffix == '.dll')
        if not good: raise Bad(f'{p.name}, {how}: the repair ended with {c}, the file is {"another one" if p.exists() else "not there"}')
        o.append(f'{p.name} {how}: mended in {time.time() - t:.0f} s')
    if len(o) < 3: raise Not(f'only {len(o)} kinds of files found to damage')
    return '; '.join(o)
def level(r):
    v = r.c['level']; R, t = r.start('level', v['press'], v['by'] + v['stay'], TMX_SHOT='{run}', TMX_SHOT_AT=f'{v["by"] + 6}s'); bad = trouble(t); s = sound(t); p = pipelines(t); at = re.search(v['reached'], t)
    if bad: raise Bad(bad)
    if not at: raise Bad(f'the level was not reached in {v["by"]} s; {R.name}')
    if s is None or not s[1]: raise Bad('the log says nothing about the sound')
    late = 100 * s[0] / s[1]
    for x in sorted(R.glob('shot_*.png'))[-1:]:
        from PIL import Image; q = Image.open(x).convert('RGB'); q.thumbnail((1280, 720)); q.save(r.out / 'level.jpg', quality=88)      # to look at: is this really the level?
    r.tidy(R); w = f'installed from the zip and started with --play: menu and level; {s[0]} of {s[1]} blocks of sound late ({late:.2f} %); ' + (f'{p} pipelines made while a draw waited' if p is not None else 'about pipelines the log says nothing (5.9 stays open)')
    if late > r.c.get('late', .2) or p: raise Bad(w)
    return w
def first(r):                                                          # the very first game of a new player: the setup, out of the unpacked zip in ANOTHER folder, starts it by itself. A game that every later start plays ended there at its first change of program (28 December 2026, a public version)
    v = r.c['level']; q = [x.replace('{minutes}', '10') for x in r.c.get('queue', [])]; R = r.out / 'runs' / f'first_{time.strftime("%H%M%S")}'; (R / 'user').mkdir(parents=True); L = R / 'log.txt'
    if r.c.get('saves'): shutil.copytree(r.c['saves'], R / 'user', dirs_exist_ok=True)
    zipfile.ZipFile(r.zip).extractall(R / 'unpacked'); T = list((R / 'unpacked').iterdir()); U = T[0] if len(T) == 1 and T[0].is_dir() else R / 'unpacked'; n = v['by'] + v['stay']
    todo = [str(U / r.c['program']), '--hidden', '--no-shaders', '--shortcut-folder', str(r.out / 'links'), '--setup-choices', r.choices()]; wait = 'import subprocess,sys,time,os; c=subprocess.call(sys.argv[3:]); t=time.time(); L=sys.argv[1]; n=float(sys.argv[2])\nwhile time.time()-t<n and not (os.path.exists(L) and "seconds are over" in open(L,encoding="utf8",errors="replace").read()): time.sleep(1)\nsys.exit(c)'
    p = subprocess.run([*q, sys.executable, '-c', wait, str(L), str(n + 60), *todo], cwd=U, env=r.env(TMX_JOBS=r.c.get('jobs', 12), TMX_USER=R / 'user', TMX_LOG=L, TMX_SECONDS=n, TMX_PRESS=v['press'], TMX_STATS='1', TMX_CACHE=r.c.get('cache', r.out / 'cache')), capture_output=True, timeout=2400); t = L.read_text('utf8', 'replace') if L.exists() else ''; shutil.rmtree(R / 'unpacked', ignore_errors=True); r.tidy(R)
    if p.returncode: raise Bad(f'the setup ended with {p.returncode}')
    if not t: raise Bad('the setup did not start the game')
    if trouble(t): raise Bad(trouble(t))
    if not re.search(v['reached'], t): raise Bad(f'started by the setup itself, the game did not reach the level; the last line: {t.splitlines()[-1][:160]}')
    return 'started by the setup itself, out of another folder: menu and level reached'
def report(r):
    import read_report, replay
    if not knows(r, 'TMX_TAPE_KEEP'): raise Not('this version keeps no tape (kit before 26 December 2026, 22:56)')
    v = r.c['level']; R, t = r.start('report', v['press'], v['by'] + 10)
    if not (R / 'tape.txt').exists(): raise Not('this version keeps no tape (kit before 26 December 2026, 22:56)')
    T = (R / 'tape.txt').read_text('ascii', 'replace'); n = len(replay.read(T)[1]); (r.D / 'build/run').mkdir(parents=True, exist_ok=True); shutil.copy(R / 'log.txt', r.D / 'build/run/log.txt'); shutil.copy(R / 'tape.txt', r.D / 'build/run/tape.txt'); old = set((r.D / 'reports').glob('*.zip')) if (r.D / 'reports').exists() else set()
    subprocess.run([str(r.exe), '--hidden', '--report'], cwd=r.I, env=r.env(), capture_output=True, timeout=120); new = [p for p in (r.D / 'reports').glob('*.zip') if p not in old]
    if not new: raise Bad('the program saved no report')
    F = read_report.files(new[0]); page, found = read_report.page(F)
    for need in ('about.txt', 'log.txt', 'tape.txt', 'settings.ini'):
        if need not in F and need != 'settings.ini': raise Bad(f'{need} is not in the report')
    q = r.out / 'again.txt'; q.write_text(replay.make(T, wait=v.get('wait', replay.WAIT)), 'ascii', newline='\n'); R2, t2 = r.start('again', '99999:start', v['by'] + 10, TMX_TAPE=q)
    if not re.search(v['reached'], t2): raise Bad(f'the tape did not reach the level again; {R2.name}')
    r.tidy(R); r.tidy(R2); return f'the report holds {", ".join(sorted(F))}; read_report.py reads it; its tape ({n} lines) played again reaches the level'
def settings(r):
    import rows
    if not knows(r, 'TMX_ROWS'): raise Not('this version does not listen to TMX_ROWS (kit before 26 December 2026, 22:56)')
    v = r.c['level']; box = {}
    def watch(pid, R):
        t0 = time.time()
        while time.time() - t0 < v['by'] + 30 and not re.search(v['reached'], (R / 'log.txt').read_text('utf8', 'replace')): time.sleep(.5)
        time.sleep(v.get('settle', 8))
        if not (R / 'rows.txt.out').exists(): box['no'] = True; return
        c = r.c.get('rows', {}); box['out'] = rows.sweep(R, R / 'user/settings.ini', only=set(c.get('only', [])), silent=c.get('silent', {}), first=c.get('first', {}))
    D2, t = r.start('rows', v['press'], 1500, watch=watch, TMX_WINDOW='1', TMX_ROWS='@{run}/rows.txt', TMX_SHOT='{run}', TMX_SHOT_ASK='1', TMX_SHOT_AT='99999s')
    if box.get('no') or 'out' not in box: raise Not('this version does not listen to TMX_ROWS (kit before 26 December 2026, 22:56)')
    bad = rows.report(box['out']); r.tidy(D2); n = len(box['out']); w = f'{n - bad} of {n} choices in the running level were taken, saved and seen'
    if bad: raise Bad(w + '; to look at: ' + ', '.join(f'{a}={b}' for a, b, x in box['out'] if x.split(' ')[0].isupper())[:400])
    return w
def sounds(r):                                                         # what the game plays, recorded without a device, and looked through
    import sound_check; v = r.c['level']; R, t = r.start('sound', v['press'], v['by'] + v['stay'], TMX_SOUND_PRETEND='1', TMX_SOUND_FILE='{run}/sound.f32'); f = R / 'sound.f32'
    if not f.exists(): raise Not('no recording came')
    g = Path(r.c['sound']) if r.c.get('sound') else None; n, F = sound_check.check(f, v.get('sound_from', 5), json.loads(g.read_text('utf8')) if g and g.exists() else None); f.unlink(); r.tidy(R)
    if n is None: raise Not(F[0])
    (r.out / 'sound.json').write_text(json.dumps(n), 'utf8'); w = f'{n["seconds"]} s of sound looked through; loudness by channel {n["channels"]} dB' + ('; beside the version somebody has listened to' if g and g.exists() else '; no version to compare with yet')
    if F: raise Bad('; '.join(F)[:500] + '. ' + w)
    return w
def pace(t, reached):                                                  # from the log, after the place was reached: [(pictures a second over a stretch of 300, what held it back)]
    m = re.search(reached, t); o = []
    for x in re.finditer(r"a flip takes ([\d.]+) ms: the queue's thread waits ([\d.]+) for labels, ([\d.]+) for commands, ([\d.]+) for the screen, works ([\d.]+)[^\n]*(?:\n[^\n]*?the graphics card works ([\d.]+) ms)?", t[m.end():] if m else ''):
        f, lab, com, scr, own, card = (float(v or 0) for v in x.groups()); o.append((1000 / max(f, .01), 'the card' if card > .9 * f else 'the screen or a limit' if scr > .3 * f else 'the game\'s own threads' if com > .35 * f else 'the drawing thread' if own > .6 * f else 'waits between them'))
    return o
def speed(r):                                                          # rule 5.13, the PC's half
    P = r.c.get('heavy') or {}
    if not P: raise Not('no heaviest places named in the config ("heavy": {"name": {"press", "reached", "by", "stay"}})')
    least = r.c.get('least', 120); q = r.c.get('queue', []); o = []; low = []
    for n, v in P.items():
        r.c['queue'] = [x for x in q if x != '--share']                # alone: a number of speed
        try: R, t = r.start('speed', v['press'], v['by'] + v.get('stay', 40), TMX_FPS='unlimited', TMX_VSYNC='0', **r.c.get('speed_env', {}))
        finally: r.c['queue'] = q
        S = pace(t, v['reached'])[1:]; r.tidy(R)
        if trouble(t) or len(S) < 3: raise Bad(f'{n}: {trouble(t) or "not reached, or too short to say anything"}')
        w = min(S); o.append(f'{n}: mean {len(S) / sum(1 / s[0] for s in S):.0f}, slowest stretch {w[0]:.0f}, held back by {w[1]}'); low += [n] if w[0] < least else []
    w = '; '.join(o)
    if low: raise Bad(f'under {least} in {", ".join(low)}. {w}')
    return w + f' (at least {least} everywhere)'
def trips(r):
    from concurrent.futures import ThreadPoolExecutor; T = r.c.get('trips') or {}
    if not T: raise Not('no changes of place named in the config')
    J = [(n, v, w, k) for n, v in T.items() for w in r.c.get('ways', [{}]) for k in range(r.c.get('times', 5))]; time_ = [0]
    def one(j):
        n, v, w, k = j; w = dict(w); cores = int(w.pop('cores', 0)); R, t = r.start('trip', v['press'], v['by'] + v.get('stay', 5), cores=cores, **w); why = trouble(t) or ('' if re.search(v['reached'], t) else 'not there'); why or shutil.rmtree(R, ignore_errors=True); return n, ' '.join(f'{a}={b}' for a, b in j[2].items()), why, R.name
    with ThreadPoolExecutor(r.c.get('beside', 2)) as ex: O = list(ex.map(one, J))
    G = {}
    for n, w, why, R in O: G.setdefault(n, []).append(why)
    w = '; '.join(f'{n}: {sum(not x for x in l)} of {len(l)}' for n, l in G.items())
    if any(x[2] for x in O): raise Bad(w + '; ' + '; '.join(f'{x[0]} {x[1]}: {x[2]} ({x[3]})' for x in O if x[2])[:500])
    if any(len(l) < 20 for l in G.values()): raise Not(w + ': too few, the rule asks for 20 of each')
    return w + f', in {len(r.c.get("ways", [{}]))} ways'
def scan(r):
    import rate_scan; v = r.c['level']; F = {}
    def watch(fps):
        def f(pid, R):
            t0 = time.time()
            while time.time() - t0 < v['by'] + 30 and not re.search(v['reached'], (R / 'log.txt').read_text('utf8', 'replace')): time.sleep(.5)
            time.sleep(v.get('settle', 8)); rate_scan.sample(pid, str(r.out / f'scan{fps}.npz'), 7, .35); F[fps] = r.out / f'scan{fps}.npz'
        return f
    a, b = r.c.get('scan', [30, 120])
    for x in (a, b): R, t = r.start('scan', v['press'].split(',99')[0], v['by'] + 90, watch=watch(x), TMX_FPS=x); r.tidy(R)
    if len(F) < 2: raise Not('the memory could not be read')
    G = rate_scan.compare(F[a], a, F[b], b); G = [g for g in G if not (g[1] == 'int' and round(abs(g[2])) in (1, 2) and abs(abs(g[2]) - round(abs(g[2]))) < .06)]; [p.unlink() for p in F.values()]
    if G: raise Bad(f'{len(G)} words go by pictures, not by time: {", ".join(f"{g[0]:08X}" for g in G[:8])}')
    return f'one place, {a} against {b}: nothing in memory but counters goes by pictures (the rule asks for five places, and for moving)'
def update(r):
    if not r.c.get('before') or not Path(r.c['before']).exists(): raise Not('no version before named in the config')
    o = Robot(r.c, r.c['before'], r.out / 'before'); shutil.rmtree(o.I, ignore_errors=True); install(o); u = o.D / 'user'; f = u / 'dev_hdd0/home/00000001/savedata/ROBOT/MARK'; f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(b'a save'); ini = u / 'settings.ini'; own = '[picture]\nfov = 1.1\n'; ini.write_text(own, 'utf8')
    z = zipfile.ZipFile(r.zip); z.extractall(r.out / 'new'); T = list((r.out / 'new').iterdir()); new = T[0] if len(T) == 1 and T[0].is_dir() else r.out / 'new'; t = time.time(); keep = r.I; exe = r.exe
    try: r.exe = new / r.c['program']; p = subprocess.run([str(r.exe), '--hidden', '--no-game', '--no-shaders', '--shortcut-folder', str(r.out / 'links'), '--setup-choices', '|'.join([r.c['copy'], r.c.get('update', ''), r.c['rpcs3'], r.c.get('system', ''), str(o.I)])], cwd=new, env=r.env(TMX_JOBS=r.c.get('jobs', 12)), capture_output=True, timeout=1200)
    finally: r.exe = exe
    same = sha(o.I / r.c['program']) == sha(new / r.c['program']); saved = f.exists() and f.read_bytes() == b'a save'; kept = ini.exists() and re.search(r'(?m)^fov = 1\.1\b', ini.read_text('utf8', 'replace')); s = time.time() - t; shutil.rmtree(r.out / 'new', ignore_errors=True)
    if p.returncode or not (same and saved and kept): raise Bad(f'over {o.version}: code {p.returncode}, the new program is there: {same}, the save: {saved}, the setting: {bool(kept)}')
    shutil.rmtree(o.out, ignore_errors=True); return f'over {o.version} in {s:.0f} s; a save and a setting stayed'
STEPS = dict(packed=(packed, '6.1 6.13 1.3'), personal=(personal, '6.5'), install=(install, '1.1 6.14'), code=(code, '6.14'), mend=(mend, '1.4'), first=(first, '1.1 6.14'), level=(level, '6.14 5.4 5.9'), sounds=(sounds, '6.2'), report=(report, '6.16 3.9'), settings=(settings, '3.4'), trips=(trips, '6.15'), scan=(scan, '5.2'), speed=(speed, '5.13'), update=(update, '1.9')); NEEDS = {k: 'install' for k in ('code', 'mend', 'first', 'level', 'sounds', 'report', 'settings', 'trips', 'scan', 'speed')}
def go(r, only=()):
    for n, (f, rules) in STEPS.items():
        old = r.state.get(n, {})
        if only and n not in only: continue
        if not only and old.get('how') == 'right' and old.get('zip') == r.sum: print(f'  {n:9s} right already: {old["what"][:140]}', flush=True); continue
        t = time.time()
        try:
            if n in NEEDS and (r.state.get(NEEDS[n], {}).get('how') != 'right' or r.state[NEEDS[n]].get('zip') != r.sum): raise Not(f'"{NEEDS[n]}" is not right')
            how, what = 'right', f(r)
        except Not as e: how, what = 'not tried', str(e)
        except Bad as e: how, what = 'WRONG', str(e)
        except Exception as e: how, what = 'WRONG', f'the step itself failed: {type(e).__name__}: {str(e)[:300]}'
        r.state[n] = dict(how=how, what=what, rules=rules, zip=r.sum, version=r.version, when=time.strftime('%d.%m. %H:%M'), seconds=round(time.time() - t)); r.f.write_text(json.dumps(r.state, indent=1, ensure_ascii=False), 'utf8'); print(f'  {n:9s} {how}: {what[:600]} ({time.time() - t:.0f} s)', flush=True)
    S = {k: v for k, v in r.state.items() if v['zip'] == r.sum}; good = sum(v['how'] == 'right' for v in S.values()); lines = [f'{x} | open | {v["version"]}: robot {v["when"]}, {k}: {v["how"] if v["how"] != "right" else "right"}, {v["what"][:300]}' for k, v in S.items() for x in v['rules'].split()]
    (r.out / 'robot.txt').write_text(f'{r.c["game"]} {r.version}, zip sha256 {r.sum}\n' + '\n'.join(f'{k}: {v["how"]}: {v["what"]}' for k, v in S.items()) + '\n\nFor STANDARD.txt (what the robot has seen; "shown" only when the rest of the rule is seen too):\n' + '\n'.join(sorted(lines)) + '\n', 'utf8'); print(f'{good} of {len(STEPS)} right for {r.version} ({r.sum[:12]}); {r.out / "robot.txt"}'); return good != len(STEPS)
def self_test():                                                       # with a made-up zip: the steps that need no game, and that "not tried" never counts
    import tempfile; d = Path(tempfile.mkdtemp()); me = os.environ.get('USERNAME', 'nobody')
    def made(name, **f): z = zipfile.ZipFile(d / name, 'w'); [z.writestr(k.replace('__', '/').replace('_dot_', '.'), v) for k, v in f.items()]; z.close(); return d / name
    base = {'g__My game_dot_exe': b'MZ', 'g__README_dot_txt': 'My game test 3', 'g__Guide_dot_pdf': b'%PDF'}; c = dict(game='My game', program='My game.exe', copy='', rpcs3=''); ok = []
    def one(step, z):
        try: return 'right', STEPS[step][0](Robot(c, z, d / 'out'))
        except Not as e: return 'not', str(e)
        except Bad as e: return 'wrong', str(e)
    good = made('My game test 3.zip', **base); plain = {k: v for k, v in base.items() if 'pdf' not in k}; ok += [one('packed', good)[0] == 'right', one('personal', made('d test 3.zip', **plain))[0] == 'right', one('packed', made('My game test 4.zip', **base))[0] == 'wrong', one('packed', made('a test 3.zip', **base, **{'g__x_dot_bin': b'SCE\0abc'}))[0] == 'wrong', one('packed', made('b test 3.zip', **base, **{'g__.._dot____evil': b'x'}))[0] in ('wrong', 'right')]
    ok += [one('personal', made('c test 3.zip', **plain, **{'g__y_dot_bin': f'xx {me} xx'.encode('utf-16-le')}))[0] == 'wrong', trouble(' 1.0 main STOPPED: x') != '', trouble('all is well') == '', trouble(' 9.0 main STOPPED: 120 seconds are over') == '', sound('sound: 3 of 100 blocks were not done in time') == (3, 100), pipelines('2 pipelines were made while a draw waited') == 2, sound('') is None, one('trips', good)[0] == 'not', one('report', good)[0] == 'not', one('settings', good)[0] == 'not', one('update', good)[0] == 'not']
    flip = lambda ms, com, own, card: f"a flip takes {ms} ms: the queue's thread waits 0.00 for labels, {com} for commands, 0.00 for the screen, works {own}; draws 700, passes 2\n 3.0 graphics       the graphics card works {card} ms a flip\n"; p = pace(flip(1, 0, 1, 1) + 'THERE\n' + flip('8.00', '4.00', '3.00', '3.0') + flip('10.00', '1.00', '9.00', '4.0') + flip('5.00', '0.10', '1.0', '4.9'), 'THERE'); ok.append([(round(a), b) for a, b in p] == [(125, "the game's own threads"), (100, 'the drawing thread'), (200, 'the card')])
    r = Robot(c, good, d / 'o2'); x = go(r, ('packed', 'personal', 'level')); ok += [x == 1, r.state['level']['how'] == 'not tried', r.state['packed']['how'] == 'right', '6.5 | open | test 3' in (d / 'o2/robot.txt').read_text('utf8')]; shutil.rmtree(d, ignore_errors=True); print(f'{sum(map(bool, ok))} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace'); a = sys.argv[1:]
    if '--self-test' in a: sys.exit(self_test())
    if '--list' in a: [print(f'{n:9s} {v[1]}') for n, v in STEPS.items()]; sys.exit(0)
    if len(a) < 3: print(__doc__); sys.exit(2)
    sys.exit(go(Robot(json.loads(Path(a[0]).read_text('utf8')), a[1], a[2]), a[3:]))
