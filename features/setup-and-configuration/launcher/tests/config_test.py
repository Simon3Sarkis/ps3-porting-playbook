"""The Configuration program from the outside, driven by its own script (launcher/config/config.cpp); nothing is shown.
  python launcher/tests/config_test.py CONFIGURATION.exe WORK_FOLDER [--list GAME.exe] [--only table,save,defaults,close,running,damaged,held,keys,rows,start] [--quiet]
--list: "Twisted Metal.exe" of the same build, whose --list-options names every setting that there is; without it `table` is left out.
Exit 0: everything right. The game itself is not started; that both mean the same lock is seen with the real game: --game-lock NAME (what the running game holds)."""
import ctypes, hashlib, json, os, shutil, subprocess, sys, threading, time
from pathlib import Path
a = sys.argv[1:]; sys.stdout.reconfigure(encoding='utf-8')
def take(n, other=''):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return other
game, only = take('--list'), take('--only'); quiet = '--quiet' in a; a = [x for x in a if x != '--quiet']
if len(a) != 2: sys.exit(__doc__)
exe, W = Path(a[0]).resolve(), Path(a[1]).resolve(); W.mkdir(parents=True, exist_ok=True); bad = []; k = ctypes.WinDLL('kernel32', use_last_error=True)
def right(ok, what):
    if not ok: bad.append(what); print('  WRONG: ', what, flush=True)
    elif not quiet: print('  right: ', what, flush=True)
    return ok
OWN = """; my own words
[picture]
fullscreen = 1             ; whole
vsync = 1                  ; my note
fps = 60
somebody = else
[controls]
vibration = 75
[sound]
night_mode = 1
[strange]
entry = stays
"""
number = 0
class Data:                                                           # an installation's data folder with things that nobody may touch
    def __init__(s, text=OWN, setup=True):
        global number; number += 1; s.at = W / f'd{number}'; shutil.rmtree(s.at, ignore_errors=True); s.user = s.at / 'user'; s.user.mkdir(parents=True); s.ini = s.user / 'settings.ini'
        if setup: (s.user / 'setup.ini').write_text('[setup]\ninstalled = 1.0.0\n')
        if text is not None: s.ini.write_bytes(text if isinstance(text, bytes) else text.encode('utf8'))
        for f in ('controllers.txt', 'savedata/BCUS98106/GAME', 'upscalers/dlss-310.9.16/LICENSE.txt'): p = s.user / f; p.parent.mkdir(parents=True, exist_ok=True); p.write_text('mine: ' + f)
        s.others = s.rest()
    def rest(s): return {p.relative_to(s.at).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(s.at.rglob('*')) if p.is_file() and p.name not in ('settings.ini', 'settings_damaged.ini')}
    def text(s): return s.ini.read_text('utf8')
    def value(s, part, name):
        now = v = None
        for l in s.text().splitlines():
            l = l.split(';')[0].strip()
            if l.startswith('['): now = l.strip('[]')
            elif '=' in l and now == part and l.split('=')[0].strip() == name: v = l.split('=', 1)[1].strip()
        return v
    def lock(s):                                                      # the name of the game's mutex, made here a second time (src/where.h)
        h = 5381
        for c in str(s.at.resolve()) + '|': h = (h * 33 + ord(c.lower())) & (1 << 64) - 1
        return f'TwistedMetal.PCPort.{h:016x}'
def go(d, script, *more, meanwhile=None):
    log = d.at / 'log.txt'; log.unlink(missing_ok=True); p = subprocess.Popen([str(exe), '--data', str(d.at), '--hidden', '--log', str(log), '--language', 'english', '--script', script, *more], env={x: y for x, y in os.environ.items() if not x.startswith(('TMX_', 'RECOMP'))}, creationflags=0x4000)      # below normal
    if meanwhile: meanwhile(log)
    try: code = p.wait(60)
    except subprocess.TimeoutExpired: p.kill(); p.wait(); code = 99
    t = log.read_text('utf8', 'replace') if log.exists() else ''; log.unlink(missing_ok=True); return code, t
def said(t): return [dict(x.split(' ', 1) if ' ' in x else (x, '') for x in l.replace('in settings ', 'inside ').split(' | ')) for l in t.splitlines() if l.startswith('page ')]
def wait_for(log, words, n=1):
    for _ in range(400):
        if log.exists() and log.read_text('utf8', 'replace').count(words) >= n: return True
        time.sleep(0.02)
    return False
def rows(t): return {x[2]: x for l in t.splitlines() if l.startswith('row\t') for x in [l.split('\t')]}
def lines(old, new): o, n = old.splitlines(), new.splitlines(); return [(x, y) for x, y in zip(o, n) if x != y] + [('', y) for y in n[len(o):]]
class Mutex:
    def __init__(s, name): k.CreateMutexW.restype = ctypes.c_void_p; s.h = k.CreateMutexW(None, False, name); assert ctypes.get_last_error() != 183, 'somebody holds it'
    def free(s): k.CloseHandle(ctypes.c_void_p(s.h))

HIDDEN = { 'dlss_preset': ('fps = 60\n', 'fps = 60\nupscaling = dlss\n') }      # rows that are only there while another setting has a certain value (pc::hide): what turns OWN into a file with which they are shown
def table():                                                          # every setting that there is, with its value; the list comes from the game's program
    if not game: print('  left out: --list'); return
    f = W / 'options.json'; subprocess.run([game, '--hidden', '--list-options', str(f)], timeout=60); every = json.loads(f.read_text('utf8')); d = Data(); _, t = go(d, 'rows'); r = rows(t); choices = [l.split('\t') for l in t.splitlines() if l.startswith('choice\t')]
    always = {x['key'] for x in every} - set(HIDDEN); right(len(every) > 60 and set(r) == always, f'all {len(always)} settings are shown, {len(r)}: missing {sorted(always - set(r))}, too many {sorted(set(r) - always)}')
    for key, (old, new) in HIDDEN.items():                            # and these with the setting that they belong to: nothing else may go or come for it
        e = Data(OWN.replace(old, new, 1)); _, t = go(e, 'rows'); q = rows(t); right(new in e.text() and set(q) == always | {key}, f'{key} is shown when it is of use: missing {sorted((always | {key}) - set(q))}, too many {sorted(set(q) - always - {key})}'); r |= {k: v for k, v in q.items() if k == key}; choices += [c for l in t.splitlines() if l.startswith('choice\t') for c in [l.split('\t')] if c[1] == key]
    wrong = []
    for x in every:
        v = d.value(x['part'], x['name']) or x['otherwise']
        if r.get(x['key'], [''] * 8)[4] != v: wrong.append((x['key'], v, r.get(x['key'])))
        have = {c[2] for c in choices if c[1] == x['key']}; lack = {c['value'] for c in x['values']} - have
        if not x['is_key'] and x['key'] not in ('window_size', 'upscaling_quality') and lack: wrong.append((x['key'], 'without', lack))
        if x['key'] not in r or not r[x['key']][3] or (not x['is_key'] and not r[x['key']][5]): wrong.append((x['key'], 'without a name or a value'))
    right(not wrong, f'with the values of the file and all choices {wrong}'); right([p for p in dict.fromkeys(x[1] for x in r.values())] == ['Display', 'Graphics', 'Effects', 'Colour', 'Performance', 'Audio', 'Controls', 'Keys', 'Buttons'], 'on their pages'); right(d.text() == OWN, 'showing writes nothing')
    right(any(c[1] == 'sound_device' and c[2] != 'auto' for c in choices) or not has_sound(), 'the sound outputs of this PC are in the list'); right(r['pad_cross'][6] and not r['vsync'][6], 'the buttons of the controller are grey with the place where they are changed')
def has_sound(): return ctypes.windll.winmm.waveOutGetNumDevs() > 0
def save():
    d = Data(); _, t = go(d, 'row vsync value; say; press save; say'); s = said(t); right(s[0]['unsaved'] == '1' and s[1]['unsaved'] == '0' and s[1]['status'] == 'The changes are saved.', f'saved: {s}'); right(lines(OWN, d.text()) == [('vsync = 1                  ; my note', 'vsync = 0                  ; my note')], f'only the line that was changed: {lines(OWN, d.text())}'); right(d.rest() == d.others, 'nothing else was touched')
    d = Data(); _, t = go(d, 'row antialiasing value; press save; press save; say'); right(d.value('picture', 'edges') == '2' and len(lines(OWN, d.text())) > 0 and all(x in d.text() for x in OWN.splitlines()), 'an entry that was not in the file is added, every line stays'); right(said(t)[-1]['status'] == 'There is nothing to save.', 'a second Save says that there is nothing')
    d = Data(); before = d.ini.stat().st_mtime_ns; go(d, 'press save'); right(d.ini.stat().st_mtime_ns == before and d.text() == OWN, 'Save without a change does not write')
    def other(log): wait_for(log, '> wait'); d.ini.write_text(OWN.replace('fps = 60', 'fps = 90').replace('vibration = 75', 'vibration = 25'), 'utf8')
    d = Data(); _, t = go(d, 'row vsync value; wait 900; press save; say; rows', meanwhile=other); right((d.value('picture', 'fps'), d.value('controls', 'vibration'), d.value('picture', 'vsync')) == ('90', '25', '0'), 'what somebody else wrote meanwhile stays, and ours is added'); right(rows(t)['frame_rate'][4] == '90', 'and it is shown')
    d = Data(); _, t = go(d, 'row vsync value; prompt 3; say'); right(d.value('picture', 'vsync') == '0', 'the line below saves too'); d = Data(); go(d, 'row vsync focus; key R; row vsync value; key R'); right(d.value('picture', 'vsync') == '0', 'so does R'); d = Data(); go(d, 'row vsync value; pad 8000'); right(d.value('picture', 'vsync') == '0', 'and Y of a controller')
def defaults():
    f = Data(None); go(f, 'say'); fresh = f.text(); right('fullscreen = 1' in fresh, 'a first start makes the file that the game would make')
    keys = OWN + '[keys]\nforward = U\n[buttons]\ncross = Pad left\n'; d = Data(keys); _, t = go(d, 'press defaults; say; answer 0; say; press defaults; key Esc; say; close'); s = said(t); right(s[0]['box'] == 'confirm' and 'controller buttons too' in t and 'Saved games, downloaded upscalers' in t, 'it asks first and says what it does not touch'); right(s[1]['unsaved'] == s[2]['unsaved'] == '0' and s[1]['box'] == s[2]['box'] == 'none' and d.text() == keys, 'No and Esc change nothing')
    d = Data(keys); _, t = go(d, 'press defaults; answer 1; say; rows'); right(said(t)[0]['unsaved'] == '1' and d.text() == keys, 'Yes writes nothing yet'); r = rows(t); right(r['key_forward'][4] == 'W' and r['pad_cross'][4] == 'Pad bottom' and r['night_mode'][4] == '0', 'but everything shows its default')
    d = Data(keys); go(d, 'press defaults; answer 1; press save'); wrong = []; now = ''
    for l in fresh.splitlines():
        l = l.split(';')[0].strip()
        if l.startswith('['): now = l.strip('[]')
        elif '=' in l and d.value(now, l.split('=')[0].strip()) not in (l.split('=', 1)[1].strip(), None): wrong.append((now, l, d.value(now, l.split('=')[0].strip())))
    right(not wrong and d.value('keys', 'forward') == 'W' and d.value('buttons', 'cross') == 'Pad bottom', f'saved, it is what a first start would choose {wrong}'); right('entry = stays' in d.text() and 'somebody = else' in d.text() and '; my own words' in d.text() and d.rest() == d.others, 'saved games, upscalers, taught controllers and foreign lines stay')
    d = Data(keys); go(d, 'page 5; prompt 2; press save'); right((d.value('sound', 'night_mode'), d.value('controls', 'vibration'), d.value('keys', 'forward')) == ('0', '75', 'U'), 'the default of one page is that of this page only')
def close():
    d = Data(); c, t = go(d, 'close'); right(c == 0 and 'window closed' in t, 'without a change it closes at once'); d = Data(); _, t = go(d, 'row vsync value; close; say; key Esc; say'); s = said(t); right(s[0]['box'] == 'save' and s[1]['box'] == 'none' and s[1]['unsaved'] == '1' and 'window open' in t and d.text() == OWN, 'with one it asks; Esc: neither, it stays open')
    d = Data(); _, t = go(d, 'row vsync value; press close; answer 1'); right('window closed' in t and d.text() == OWN, 'No: closed, nothing written'); d = Data(); _, t = go(d, 'row vsync value; press close; answer 0'); right('window closed' in t and d.value('picture', 'vsync') == '0', 'Yes: written, closed'); d = Data(); _, t = go(d, 'row vsync value; key Esc; say; key Esc; say'); s = said(t); right(s[0]['inside'] == '0' and s[0]['box'] == 'none' and s[0]['unsaved'] == '1' and s[1]['box'] == 'save', 'Esc leaves the page without a question and asks at the end')
def running():
    d = Data(); m = Mutex(d.lock()); _, t = go(d, 'say; row vsync value; press save; say; key R; close; answer 0; say'); s = said(t); right(s[0]['running'] == '1' and 'Close it first' in s[0]['status'], 'the game runs: it says so'); right(d.text() == OWN and s[1]['unsaved'] == '1' and s[2]['unsaved'] == '1' and 'window open' in t, 'nothing is written by any way, and nothing is lost'); right('Close it first' in s[2]['status'], 'and it still says why')
    def game_ends(log): wait_for(log, '> wait'); d.ini.write_text(OWN.replace('fps = 60', 'fps = 120'), 'utf8'); m.free()
    _, t = go(d, 'row vsync value; press save; wait 700; look; say; press settings; rows; press save; say', meanwhile=game_ends); s = said(t); right(s[0]['running'] == '0' and s[0]['unsaved'] == '1' and 'you can save' in s[0]['status'], f'the game has ended: {s[0]}'); right(d.value('picture', 'vsync') == '0' and d.value('picture', 'fps') == '120', "then it is saved, onto what the game wrote"); right(rows(t)['frame_rate'][4] == '120', 'which is shown at once')
    d = Data(None); m = Mutex(d.lock()); _, t = go(d, 'say; row vsync value; press save; say'); right(not d.ini.exists(), 'no first file while the game or its setup runs'); m.free()
    d = Data(); before = {'n': 0}                                     # Save holds the game's lock while it writes: whoever asks for it in this moment waits. Seen from outside: never both
    d2 = Data(); m = Mutex(d2.lock()); _, t = go(d, 'row vsync value; press save; say'); right(d.value('picture', 'vsync') == '0', 'the game of another installation does not matter'); m.free()
def damaged():
    for name, b in (('zeros', b'\0' * 900), ('half of it zeros', OWN.encode()[:60] + b'\0' * 200), ('empty', b''), ('UTF-16', OWN.encode('utf-16')), ('something else', b'\x89PNG\r\n\x1a\nxxxx = yyy\n')):
        d = Data(b); _, t = go(d, 'say; row vsync value; press save; say; rows'); s = said(t); right('damaged' in s[0]['status'], f'{name}: it says so'); r = rows(t); right(b'\0' not in d.ini.read_bytes() and d.value('picture', 'vsync') == '0' and d.value('picture', 'fps') == r['frame_rate'][4] and (d.user / 'settings_damaged.ini').read_bytes() == b and d.rest() == d.others, f'{name}: Save writes a good file and keeps the old one'); _, t = go(d, 'say'); right(said(t)[0]['status'] == '', f'{name}: and the next start finds nothing wrong')
    d = Data(OWN.encode() + b'\0' * 900); go(d, 'row vsync value; press save'); right((d.value('picture', 'fps'), d.value('controls', 'vibration'), d.value('sound', 'night_mode'), d.value('picture', 'vsync')) == ('60', '75', '1', '0'), 'what could be read of it is kept')
    d = Data(b'\0' * 900); _, t = go(d, 'close'); right(d.ini.read_bytes() == b'\0' * 900 and 'window closed' in t, 'without Save it stays as it is')
def held():
    d = Data(); os.chmod(d.ini, 0o444); _, t = go(d, 'row vsync value; press save; say; close; answer 0; say'); s = said(t); right('cannot be saved' in s[0]['status'] and s[1]['unsaved'] == '1' and 'window open' in t and d.text() == OWN, 'write-protected: it says so, and closing with Yes does not lose the changes'); os.chmod(d.ini, 0o666)
    d = Data(); k.CreateFileW.restype = ctypes.c_void_p; h = k.CreateFileW(str(d.ini), 0xC0000000, 0, None, 3, 0, None); _, t = go(d, 'say; row vsync value; press save; say'); k.CloseHandle(ctypes.c_void_p(h)); s = said(t); right('cannot be saved' in s[0]['status'] and 'cannot be saved' in s[1]['status'] and d.text() == OWN, 'nobody can read it: never defaults over it')
    d = Data(); hold = []; _, t = go(d, 'row vsync value; wait 900; press save; say; press settings; rows', meanwhile=lambda log: (wait_for(log, '> wait'), hold.append(k.CreateFileW(str(d.ini), 0x80000000, 4, None, 3, 0, None)))); k.CloseHandle(ctypes.c_void_p(hold[0])); s = said(t); right('cannot be saved' in s[0]['status'] and s[0]['unsaved'] == '1' and d.text() == OWN and rows(t)['frame_rate'][4] == '60', 'nor when that begins later, and the values shown stay')
def keys():
    d = Data(); _, t = go(d, 'row key_forward value; key G; row key_back value; key F2; say; row key_steer_left value; key Delete; row key_steer_right value; key Esc; row key_jump value; key F1; press save; rows'); r = rows(t); right((d.value('keys', 'forward'), d.value('keys', 'steer_left'), d.value('keys', 'jump')) == ('G', 'none', 'F1'), 'keys are changed and taken away; F1 is a key like others now'); right(r['key_back'][4] == 'S' and 'F2 cannot be used' in t and r['key_steer_right'][4] == 'D', 'F2 belongs to the window; Esc leaves it'); d = Data(); go(d, 'row pad_cross value; key G; row pad_cross value; key Delete; press save'); right(d.text() == OWN, 'a button of the controller is not changed here')
def rows_():                                                          # rows that depend on others and on files
    gpu = OWN.replace('fps = 60', 'fps = 60\neffects = gpu'); d = Data(gpu); _, t = go(d, 'rows'); r = rows(t); right('Only while' in r['upscaling_quality'][6] and not r['supersampling'][6], 'quality is grey without upscaling'); _, t = go(d, 'row upscaling right; rows; row upscaling right; say; press save'); r = rows(t); right(r['upscaling'][4] == 'fsr3' and not r['upscaling_quality'][6] and r['supersampling'][6] == r['antialiasing'][6] == 'Upscaling does this now.', 'FSR 3 is there without a download, and takes two rows over'); right(d.value('picture', 'upscaling') == 'fsr3' and ('FSR 4' in said(t)[0]['status']), f'what is not here is not chosen, with the reason: {said(t)[0]["status"]}')
    d = Data(gpu); go(d, 'row upscaling right; row supersampling right; row antialiasing value; press save'); right(d.value('picture', 'scale') is None and d.value('picture', 'edges') is None, 'a grey row cannot be changed'); d = Data(); _, t = go(d, 'row upscaling right; say; press save'); right(d.value('picture', 'upscaling') is None and 'Effects on the graphics card' in said(t)[0]['status'], 'without the effects on the graphics card there is no upscaling')
    d = Data(OWN.replace('fps = 60', 'fps = 47')); _, t = go(d, 'rows; row frame_rate focus; row vsync value; press save'); right('47' in rows(t)['frame_rate'][5] and d.value('picture', 'fps') == '47', 'a value that was written by hand is shown and stays')
    d = Data(); _, t = go(d, 'pad 2000; say; pad 2; say; pad 1000; pad 2000; pad 4; say; close'); s = said(t); right(s[0]['inside'] == '0' and s[1]['row'] == 'save', 'a controller moves through it'); d = Data(); _, t = go(d, 'key Down arrow*3; key Right arrow; key E; say; key Q; say'); s = said(t); right(s[0]['page'] == 'Graphics' and s[1]['page'] == 'Display' and s[0]['unsaved'] == '1', 'so does the keyboard')
def start():
    d = Data(None, setup=False); shutil.rmtree(d.user); c, t = go(d, 'say'); right(c == 2 and 'not set up here yet' in t and not d.user.exists(), 'nothing is installed: it says so and makes nothing'); c = subprocess.run([str(exe), '--nonsense', 'x'], timeout=20).returncode; right(c == 2, 'a slip in the command line shows no window')
    d = Data(); link = W / 'link'; subprocess.run(['cmd', '/c', 'rmdir', str(link)], capture_output=True); subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(d.at)], capture_output=True); m = Mutex(d.lock()); r = Data(); r.at = link; _, t = go(r, 'say'); right(said(t)[0]['running'] == '1', 'the same folder by another way is the same game'); m.free(); subprocess.run(['cmd', '/c', 'rmdir', str(link)], capture_output=True)
every = dict(table=table, save=save, defaults=defaults, close=close, running=running, damaged=damaged, held=held, keys=keys, rows=rows_, start=start)
for n in only.split(',') if only else every:
    if not quiet: print(n)
    every[n]()
print(f'configuration: {len(bad)} wrong' if bad else 'configuration: all right'); sys.exit(bool(bad))
