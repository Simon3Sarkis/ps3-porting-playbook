"""The port under RecompLauncher, imitated as its papers say (DEVELOPERS.md): its variables, its places, its job, its temp folder, the words it reads. Hidden, without the real launcher.
  python launcher/tests/launcher_env_test.py RELEASE OUT --iso SMALL_DISC.iso --disc FOLDER --update FOLDER --decrypt FOLDER [--first FOLDER] [--bad BAD_CODE.dll] [--old RELEASE_0.2.0 --old-data ITS_DATA] [--only rules,refuse,setup,again,play,first,settings,stop,update,restart,apply,double]
restart, apply and double play the game for a minute or two and need the graphics card: ask for them by themselves, in a turn of the queue. OUT/install is made anew by `rules`, and what `setup` makes there is used by the later parts."""
import ctypes, glob, json, os, re, shutil, subprocess, sys, threading, time
from ctypes import wintypes as w
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; H = Path(__file__).resolve().parent
def take(n, other=None): return other if n not in a else (lambda i: (a[i + 1], a.__delitem__(slice(i, i + 2)))[0])(a.index(n))
iso, disc, update, plain, first, bad_code, old, old_data = (Path(x).resolve() if (x := take('--' + n)) else None for n in ('iso', 'disc', 'update', 'decrypt', 'first', 'bad', 'old', 'old-data')); only = take('--only', 'rules,refuse,setup,again,play,first,settings,stop,update').split(','); R, O = (Path(x).resolve() for x in a[:2]); I = O / 'install'; D = I / 'recompdata'; T = I / '.recomplauncher-tmp'; EXE = 'Twisted Metal.exe'; wrong = []
def right(ok, what, s=''): print('  right: ' if ok else '  WRONG: ', what, '' if ok else '\n     ' + s[-900:].replace('\n', '\n     '), flush=True); ok or wrong.append(what); return ok
# ---- the launcher's job: Close Game ends all in it, the play time counts while one is in it. Programs may leave it, as in many jobs; ours must not
k = ctypes.WinDLL('kernel32', use_last_error=True); nt = ctypes.WinDLL('ntdll'); k.CreateJobObjectW.restype = k.OpenProcess.restype = w.HANDLE
class Basic(ctypes.Structure): _fields_ = [('a', ctypes.c_int64), ('b', ctypes.c_int64), ('flags', w.DWORD), ('c', ctypes.c_size_t), ('d', ctypes.c_size_t), ('e', w.DWORD), ('f', ctypes.c_size_t), ('g', w.DWORD), ('h', w.DWORD)]
class Extended(ctypes.Structure): _fields_ = [('basic', Basic), ('io', ctypes.c_uint64 * 6), ('m', ctypes.c_size_t * 4)]
class Ids(ctypes.Structure): _fields_ = [('assigned', w.DWORD), ('count', w.DWORD), ('ids', ctypes.c_size_t * 200)]
class Job:
    def __init__(s): s.h = w.HANDLE(k.CreateJobObjectW(None, None)); e = Extended(); e.basic.flags = 0x2000 | 0x800; assert k.SetInformationJobObject(s.h, 9, ctypes.byref(e), ctypes.sizeof(e))
    def ids(s): i = Ids(); k.QueryInformationJobObject(s.h, 3, ctypes.byref(i), ctypes.sizeof(i), None); return {int(x) for x in i.ids[:i.count]}
    def end(s): k.TerminateJobObject(s.h, 1); time.sleep(1); k.CloseHandle(s.h)
PC_TEMP = O / 'temp of the PC'; PC_TEMP.mkdir(parents=True, exist_ok=True)      # what stands for the folder for temporary files when the launcher gives none: in the real one others make folders meanwhile
def env(**more): return {**{x: y for x, y in os.environ.items() if not x.startswith(('TMX_', 'RECOMP'))}, 'RECOMPLAUNCHER': '1', 'RECOMPLAUNCHER_VERSION': '0.75.0-test', 'RECOMPLAUNCHER_MODE': 'desktop', 'RECOMPLAUNCHER_PAD': 'xbox', 'RECOMPLAUNCHER_DATA': str(D), 'TMX_JOBS': os.environ.get('TMX_JOBS', '4'), 'TMX_SOUND': '0', 'TMX_HIDDEN_WINDOW': '1', 'TMX_GPU': '4090', 'TEMP': str(PC_TEMP), 'TMP': str(PC_TEMP), **more}
def fill(args, inputs):                                                # as the launcher fills the manifest's places; an argument with an optional input that was not given is left out
    out = []
    for x in args:
        n = re.findall(r'\{input:([\w-]+)\}', x)
        if any(i not in inputs for i in n): continue
        for i in n: x = x.replace('{input:%s}' % i, str(inputs[i]))
        out.append(x.replace('{data}', str(D)).replace('{install}', str(I)))
    return out
STILL = 600
class Run:
    def __init__(s, args, e, stop=None):                               # stop: a text; the player presses Cancel when it is printed
        s.job, s.lines, s.t = Job(), [], time.time(); s.p = subprocess.Popen([str(I / EXE), *args], cwd=I, env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, creationflags=4); k.AssignProcessToJobObject(s.job.h, w.HANDLE(int(s.p._handle))); nt.NtResumeProcess(w.HANDLE(int(s.p._handle)))
        def read():
            for l in s.p.stdout: s.lines.append((time.time() - s.t, l.decode('utf8', 'replace').rstrip()))
        s.reader = threading.Thread(target=read, daemon=True); s.reader.start(); s.stopped = False
        if stop is not None:
            while s.p.poll() is None and not any(stop in l for _, l in s.lines): time.sleep(.02)
            time.sleep(.5); s.left = s.job.ids(); s.job.end(); s.stopped = True
    def wait(s, seconds=None):                                         # None: as long as it goes on. On a full PC a setup takes long, that is no fault; one that says nothing new for STILL seconds stands
        s.code = None
        while s.code is None and (time.time() - s.t < seconds if seconds else time.time() - s.t - (s.lines[-1][0] if s.lines else 0) < STILL):
            try: s.code = s.p.wait(1)
            except subprocess.TimeoutExpired: pass
        s.took = time.time() - s.t; s.reader.join(3); s.left = s.job.ids() if not s.stopped else set(); s.said = '\n'.join(l for _, l in s.lines)
        if not s.stopped: s.job.end()
        return s
M = json.loads((R / 'recomplauncher.json').read_text('utf8')); prepare = lambda inputs, stop=None, **more: Run(fill(M['prepare']['args'], inputs), env(TEMP=str(T), TMP=str(T), TMPDIR=str(T), **more), stop); play = lambda **more: Run(fill(M['start']['args'], {}), env(**more))
def temp(): shutil.rmtree(T, ignore_errors=True); T.mkdir(parents=True)
places = [Path(os.environ[x]) / y for x, y in (('USERPROFILE', 'Desktop'), ('USERPROFILE', 'Documents'), ('PUBLIC', 'Desktop'), ('APPDATA', ''), ('APPDATA', 'Microsoft/Windows/Start Menu/Programs'), ('LOCALAPPDATA', ''), ('LOCALAPPDATA', 'Programs'))] + [PC_TEMP]
def outside(): return {str(p): p.stat().st_mtime_ns for d in places if d.is_dir() for p in d.iterdir() if re.search(r'twisted ?metal|tmx', p.name, re.I)}      # only looked at: names of ours where nothing of ours may come
def program(): return {p.relative_to(I).as_posix(): (p.stat().st_size, p.stat().st_mtime_ns) for p in I.rglob('*') if p.is_file() and D not in p.parents and T not in p.parents}
before = outside()
if 'rules' in only:
    shutil.rmtree(O, ignore_errors=True); PC_TEMP.mkdir(parents=True); shutil.copytree(R, I); D.mkdir(); r = subprocess.run([sys.executable, str(H / 'check_launcher_rules.py'), str(R / 'recomplauncher.json'), str(H.parent / 'src/options.cpp'), str(R)], capture_output=True, text=True, encoding='utf8'); right(r.returncode == 0, "the manifest keeps the launcher's rules: " + (r.stdout.strip().splitlines() or ['?'])[-1], r.stdout + r.stderr)
    right({c['check']['ids'][0] for c in M['inputs'] if c['id'] == 'game'} == {'BCUS98106'}, 'the copy is known by its ID')
was = program()
if 'refuse' in only:                                                   # 1: a wrong copy, and Play before anything was set up
    r = play().wait(30); right(r.code == 2 and 'has not been set up yet' in r.said and not r.left and not (D / 'tmx_code.dll').exists(), f'Play without a setup: said and ended, code {r.code}, {r.took:.1f} s; no window, nothing installed', r.said)
    other = O / 'another game'; (other / 'PS3_GAME/USRDIR').mkdir(parents=True, exist_ok=True); shutil.copy2(update / 'PARAM.SFO', other / 'PS3_GAME/PARAM.SFO'); temp(); r = prepare(dict(game=other, update=update, decrypt=plain)).wait(60); l = [x for _, x in r.lines if x.startswith('wrong-input game ')]; right(r.code not in (0, None) and len(l) == 1 and len(l[0]) > 40, f'a wrong copy: {l[:1]}, code {r.code}', r.said)
    temp(); r = prepare(dict(game=disc, update=O, decrypt=plain)).wait(60); right(r.code not in (0, None) and any(x.startswith('wrong-input update ') for _, x in r.lines), 'a wrong update goes back to its own row', r.said)
def built(r, last, what):                                              # 2: it says how far it is, ends by itself, and leaves nobody behind: the launcher once waited for ever for such a one
    p = [float(x.split()[1]) for _, x in r.lines if re.match(r'progress [\d.]+', x)]; end = r.took - max([t for t, x in r.lines if x.startswith('progress 1 ')] or [0]); right(r.code == 0 and r.lines and r.lines[-1][1] == f'progress 1 {last}', f'{what}: {r.took:.0f} s, code {r.code}, its last word: {r.lines[-1][1] if r.lines else None}', r.said); right(p == sorted(p) and p and p[-1] == 1, f'the progress only grows, {len(p)} steps'); right(end < 3 and not r.left, f'it ends by itself {end:.1f} s after the last word, and nothing of it is left: {len(r.left)}')
if 'setup' in only:
    temp(); prepare(dict(game=disc, update=update, decrypt=plain), 'progress 0.0').wait(5); time.sleep(1); right(not (D / 'tmx_code.dll').exists(), 'Cancel in the middle: nothing half made counts as done'); temp(); built(prepare(dict(game=iso, update=update, decrypt=plain)).wait(), 'Ready', 'set up from a disc image, after a Cancel'); right(all(Path(x.replace('{data}', str(D))).exists() for x in M['prepare']['done']), 'what the manifest calls done is there')
if 'again' in only: temp(); built(prepare(dict(game=iso, update=update, decrypt=plain)).wait(), 'Already built', 'the same once more'); right(not any(T.iterdir()), f'the temp folder is empty afterwards: {[p.name for p in T.iterdir()][:3]}')
if 'play' in only: r = Run([*fill(M['start']['args'], {}), '--no-game', '--no-shaders'], env()).wait(60); right(r.code == 0 and r.took < 5, f'Play goes straight to the game: code {r.code}, {r.took:.1f} s', r.said)
S = D / 'user/settings.ini'
if 'first' in only:                                                    # 4: what suits this PC, also when the launcher's page was there before the first start. Seen in the real one: one row changed, and the console's picture for ever
    got = lambda t, part, name: (m := re.search(rf'(?ms)^\[{part}\](.*?)(?=^\[|\Z)', t)) and (m := re.search(rf'(?m)^{name}\s*=\s*([^;\r\n]*)', m[1])) and m[1].strip(); go = lambda: Run([*fill(M['start']['args'], {}), '--no-game', '--no-shaders'], env()).wait(60); PC_ROWS = ('fullscreen', 'window', 'aspect', 'resolution', 'effects', 'fps')
    made = S.read_text('utf8') if S.exists() else ''; right(got(made, 'picture', 'fullscreen') == '1' and got(made, 'picture', 'effects') == 'gpu' and got(made, 'picture', 'fps') == 'unlimited', f"the setup step has chosen what suits this PC: {[got(made, 'picture', n) for n in PC_ROWS]}")
    S.unlink(missing_ok=True); r = go(); alone = S.read_text('utf8') if S.exists() else ''; right(r.code == 0 and alone and made == alone, 'the same as a first start chooses')
    S.write_bytes(b'[sound]\r\non = 0\r\n'); r = go(); t = S.read_text('utf8'); right(r.code == 0 and got(t, 'sound', 'on') == '0', 'the one row from the launcher is kept: no sound'); right(all(got(t, 'picture', n) == got(alone, 'picture', n) for n in PC_ROWS) and got(t, 'keys', 'forward') == got(alone, 'keys', 'forward'), f"and the others are chosen for this PC: {[got(t, 'picture', n) for n in PC_ROWS]}", t)
    S.write_bytes(b'[picture]\r\nfps = 30\r\n'); temp(); r = prepare(dict(game=iso, update=update, decrypt=plain)).wait(); t = S.read_text('utf8'); right(r.code == 0 and got(t, 'picture', 'fps') == '30' and got(t, 'picture', 'effects') == 'gpu', f"the same when the page came before the setup step: {[got(t, 'picture', n) for n in PC_ROWS]}", t)
    own_choice = alone.replace(re.search(r'(?m)^fullscreen\s*=\s*1', alone)[0], 'fullscreen = 0', 1); own_choice = re.sub(r'(?m)^(effects\s*=\s*)gpu', r'\g<1>cpu', own_choice, count=1); own_choice = re.sub(r'(?m)^draw_distance.*\r?\n', '', own_choice, count=1); S.write_text(own_choice, 'utf8', newline=''); r = go(); right(S.read_text('utf8') == own_choice, 'a file that the game wrote is left alone, also when a newer row is missing')
    S.write_text(alone, 'utf8', newline='')
def rows(t):                                                           # what the game takes out of this file: its own settings_load() says so (same_rule_test.exe --read)
    f = O / 'read me/settings.ini'; f.parent.mkdir(exist_ok=True); f.write_bytes(t.encode('utf8')); r = subprocess.run([str(bad_code.parent / 'same_rule_test.exe'), '--read', str(f.parent)], capture_output=True, text=True, encoding='utf8'); assert not r.returncode, r.stdout + r.stderr; return dict(l.split(' = ', 1) for l in r.stdout.splitlines() if ' = ' in l)
if 'settings' in only:                                                 # 4: the launcher changes single lines and leaves the rest
    t = S.read_text('utf8'); parts = re.findall(r'(?m)^\[(\w+)\]', t); right(len(parts) == len(set(parts)), f'each part stands once in settings.ini: {parts}'); r = subprocess.run([sys.executable, str(H / 'check_launcher_rules.py'), str(R / 'recomplauncher.json'), str(H.parent / 'src/options.cpp'), '-', str(S)], capture_output=True, text=True, encoding='utf8'); right(r.returncode == 0, 'every row of the launcher has its line in the file that the game writes', r.stdout + r.stderr)
    new = re.sub(r'(?m)^(vsync\s*=\s*)\S+', r'\g<1>0', t, count=1); right(new != t, 'the launcher changes one line'); S.write_text(new, 'utf8', newline=''); r = Run([*fill(M['start']['args'], {}), '--no-game', '--no-shaders'], env()).wait(60); right(S.read_text('utf8') == new and r.code == 0, 'and the game leaves it as it is'); S.write_text(t, 'utf8', newline='')
    right(not any(p.rstrip('/').startswith('{data}/user/upscalers') or p.rstrip('/') in ('{data}/user', '{data}') for p in M['saves']) and any('savedata' in p for p in M['saves']), f'only saved games, trophies and settings go into a backup: {M["saves"]}')
def clean(t): u = os.environ.get('USERNAME', ''); return not [x for x in (u, os.environ.get('COMPUTERNAME', ''), str(I), str(D), str(iso.parent), str(plain)) if len(x) > 2 and (x.lower() in t.lower() or x.replace('\\', '/').lower() in t.lower())]
if 'stop' in only and bad_code:                                        # 7: the launcher takes the newest .log in the folder of logs into a crash report
    r = Run([*fill(M['start']['args'], {}), '--no-shaders'], env(BAD_CODE='null', TMX_CODE=str(bad_code))).wait(60); L = Path(M['folders']['logs'][0]['path'].replace('{data}', str(D))); v = sorted(L.glob('*.log'), key=lambda p: p.stat().st_mtime); t = v[-1].read_text('utf8', 'replace') if v else ''
    right(r.code not in (0, None) and str(r.code) not in M['exit_codes'] and 'The game had to stop' in r.said, f'a crash: code {r.code} has no text of its own, so the crash report comes', r.said); right(bool(v) and 'The game had to stop: ' in t and '===== log.txt' in t, f'the log for it: {[p.name for p in v]}, {len(t)} letters', t); right(clean(t), 'no name and no folder of this PC in it', t); right(not r.left, 'nothing is left')
if 'update' in only and old and old_data:                              # 6: a new release over an older one: the launcher exchanges the program's files, keeps recompdata and runs the setup step again
    I0, D0, T0, was0 = I, D, T, was; I = O / 'updated'; D = I / 'recompdata'; T = I / '.recomplauncher-tmp'; shutil.rmtree(I, ignore_errors=True); shutil.copytree(R, I); shutil.copytree(old_data, D, ignore=lambda d, n: {x for x in n if x in ('shaders', 'cache.dat', 'cache.idx')})
    i = D / 'user/setup.ini'; x = i.read_text('utf8')
    for n, v in (('disc', disc), ('disc_from', disc), ('update_from', update), ('decrypt', plain)): x = re.sub(rf'(?m)^{n} = .*', lambda m: f'{n} = {v}', x)
    i.write_text(x, 'utf8'); before_ = re.search(r'installed = (.*)', x)[1]; q = D / 'user/dev_hdd0/home/00000001/savedata/BCUS98106-MADE-UP/DATA.BIN'; q.parent.mkdir(parents=True, exist_ok=True); q.write_bytes(b'mine'); g = D / 'user/settings.ini'; g.exists() or g.write_text('[picture]\nfps = 60\n'); g.write_bytes(re.sub(rb'(?m)^(\[picture\]\r?\n)', rb'\1fps = 144\n', g.read_bytes(), count=1)); keep = {p: p.read_bytes() for p in (D / 'user').rglob('*') if p.is_file() and p.name != 'setup.ini' and 'cache' not in p.parts}
    temp(); r = prepare(dict(game=disc, update=update, decrypt=plain)).wait(); built(r, 'Ready', f'{before_} is brought up to this version by the setup step'); was_ini, twice = keep.pop(g), lambda t: [x for y in [re.findall(r'(?m)^\[(\w+)\]', t)] for x in sorted(set(y)) if y.count(x) > 1]; right({p: p.read_bytes() for p in keep if p.exists()} == keep, f'{len(keep)} files of the player are as they were, the saved game among them')
    right(twice(was_ini.decode('utf8')) == ['picture'], 'the settings of 0.2.0 have [picture] twice'); right(g.read_bytes() != was_ini and not twice(g.read_text('utf8')) and g.with_name('settings_before.ini').read_bytes() == was_ini, 'they have it once now, and the file as it was lies beside it'); right(rows(g.read_text('utf8')) == rows(was_ini.decode('utf8')) and len(rows(was_ini.decode('utf8'))) > 30, f"no value has changed: {len(rows(was_ini.decode('utf8')))} rows"); right(rows(g.read_text('utf8')).get('picture/fps') == '144', 'the 144 that the launcher had written into the first part counts, as it did for 0.2.0'); notes = lambda t: sorted(re.findall(r';[^\r\n]*', t)); right(notes(g.read_text('utf8')) == notes(was_ini.decode('utf8')), 'and no comment is lost')
    v = re.search(r'installed = (.*)', i.read_text('utf8'))[1].strip(); right(v == (R / 'bin/VERSION').read_text('utf8').strip(), f'it is {v} now')
    r = Run([*fill(M['start']['args'], {}), '--no-game', '--no-shaders'], env()).wait(60); right(r.code == 0 and r.took < 5, f'and Play goes straight to the game: {r.took:.1f} s', r.said); I, D, T, was = I0, D0, T0, was0
if 'restart' in only:                                                  # 5: a restart from the menu stays in the launcher's job
    r = play(TMX_LEAVE='7,restart'); one = r.p.pid; second = None; t = time.time()
    def ours():
        q = subprocess.run(['powershell', '-NoProfile', '-Command', f"Get-CimInstance Win32_Process -Filter \"Name='{EXE}'\" | Where-Object {{ $_.ExecutablePath -eq '{I / EXE}' }} | ForEach-Object {{ $_.ProcessId }}"], capture_output=True, text=True); return {int(x) for x in q.stdout.split()}
    while time.time() - t < 150 and second is None: n = ours() - {one}; second = next(iter(n), None); time.sleep(.3)
    right(second is not None, f'the second program came after {time.time() - t:.0f} s'); time.sleep(1); right(second in r.job.ids(), f"it is in the launcher's job: {second in r.job.ids()}"); r.job.end(); time.sleep(2); left = ours(); right(not left, 'Close Game ends it'); [subprocess.run(['taskkill', '/F', '/PID', str(x)], capture_output=True) for x in left]
if 'apply' in only:                                                    # 4: a row that is changed on the launcher's page while the game runs is still changed after APPLY in the game
    U = D / 'user/setup.ini'; mine = U.read_bytes(); U.write_bytes(re.sub(r'(?m)^disc = [^\r\n]*', lambda m: f'disc = {disc}', mine.decode('utf8'), count=1).encode('utf8'))      # the small .iso has no films and no maps: with it the main menu never comes. Played from the whole game's folder, as after a setup from a folder
    t = S.read_text('utf8'); start = {'fullscreen': '0', 'window': '1280x720', 'resolution': '1280x720', 'vsync': '0', 'glow': '1', 'fps': '60', 'effects': 'gpu'}
    for n, v in start.items(): t = re.sub(rf'(?m)^({n}\s*=\s*)\S+', rf'\g<1>{v}', t, count=1)
    S.write_text(t, 'utf8', newline=''); value = lambda n: re.search(rf'(?m)^{n}\s*=\s*(\S+)', S.read_text('utf8'))[1]; hands, pad, log = O / 'hands.txt', O / 'press.txt', D / 'build/run/log.txt'; hands.write_text(''); pad.write_text(''); log.unlink(missing_ok=True)
    r = play(TMX_YES='1', TMX_PRESS='@' + pad.as_posix(), TMX_MENU_HANDS='@' + hands.as_posix()); say = lambda f, x, wait: (open(f, 'a').write(f'0:{x}\n'), time.sleep(wait)); text = lambda: log.read_text('utf8', 'replace') if log.exists() else ''; t = time.time()
    while time.time() - t < 150 and r.p.poll() is None and 'EXIT GAME is in the main menu' not in text(): time.sleep(.2)
    if right('EXIT GAME is in the main menu' in text(), f'the main menu is there after {time.time() - t:.0f} s'):
        time.sleep(3); S.write_text(re.sub(r'(?m)^(glow\s*=\s*)\S+', r'\g<1>0', S.read_text('utf8'), count=1), 'utf8', newline='')      # the launcher's page
        for x, v in (('move 200,560', .4), ('click 200,575', 1.8), ('move 1000,630', .4), ('click 1000,632', 1.8)): say(hands, x, v)
        for x, v in (('cross', 1.4), ('down', .5), ('down', .5), ('right', .6), ('triangle', 1.4), ('cross', 1.6)): say(pad, x, v)
        right(value('vsync') == '1', f"APPLY in the game: vsync is {value('vsync')}", text()[-600:]); right(value('glow') == '0', f"and the row of the launcher's page is as it was set there: glow is {value('glow')}")
    r.job.end(); U.write_bytes(mine)
if 'double' in only:                                                   # after the update from 0.2.0 (part `update` before this): what the launcher's page changes is what the game reads. Needs the card
    J, E_ = O / 'updated', O / 'updated/recompdata'; s_, log = E_ / 'user/settings.ini', E_ / 'build/run/log.txt'; mine = s_.read_bytes(); t = mine.decode('utf8').replace('\r\n', '\n'); page = lambda t, n, v: re.sub(rf'(?m)^({n}[ \t]*=[ \t]*)[^; \t\n]+', rf'\g<1>{v}', t, count=1)      # the first line of that name, as the launcher does it
    for n, v in (('fullscreen', '0'), ('window', '1280x720'), ('fps', '30'), ('resolution', '1920x1080')): t = page(t, n, v)
    s_.write_bytes(t.encode('utf8')); log.unlink(missing_ok=True); I0, D0 = I, D; I, D = J, E_; r = play(TMX_SECONDS='25'); r.wait(150); I, D = I0, D0; x = log.read_text('utf8', 'replace') if log.exists() else ''; f_ = [(float(p), int(q)) for p, q in re.findall(r'(?m)^\s*([\d.]+) \S+\s+flip (\d+), screen', x) if int(q) >= 300]; ms = [round((v[0] - u[0]) * 1000 / (v[1] - u[1]), 1) for u, v in zip(f_, f_[1:])]; right(bool(ms) and 30 < sorted(ms)[len(ms) // 2] < 37, f'30 pictures a second, as set on the page and not as before: {ms} ms', x[-900:]); right('1920x1080' in x, 'and its resolution'); s_.write_bytes(mine)
now = program(); right(now == was, f'nothing in the game\'s own folder has changed: {[x for x in set(now) | set(was) if now.get(x) != was.get(x)][:4]}'); after = outside(); right(after == before, f'nothing was written or put elsewhere, no shortcut: {[x for x in set(after) | set(before) if after.get(x) != before.get(x)][:4]}')
print(f'{len(wrong)} wrong' if wrong else 'everything was right'); sys.exit(bool(wrong))
