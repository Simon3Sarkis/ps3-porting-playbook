"""The proof that a release works on a PC that has nothing but Windows, a graphics driver and the player's own files:
  python launcher/tests/release_proof.py WORK_FOLDER [--release FOLDER] [--game DISC_FOLDER_OR_ISO] [--update FOLDER] [--decrypt FOLDER] [--only setup,damage,shaders,match,narrow]
                                         [--share COMMAND ...] [--jobs 6] [--seconds 150]
WORK_FOLDER is new or from an earlier run of this script. --release: what tools/make_release.ps1 made (default: it is made now, in WORK_FOLDER/release, from build/release).
--share, last of all options: words that are put before every start of the game, for a queue of the graphics card (for example: --share python slot.py --share)
The release is copied into a folder with blanks and other letters, the data go into a second one, and the programs run with an empty PATH (Windows only), without any
variable of a developer. Nothing is seen or heard. In order:
  setup     --prepare --hidden --no-shaders from the player's files to tmx_code.dll; again with nothing to do; both builds of the SPU programs are in it
  damage    a DLL cut in half, object files cut in half and with changed bytes, a translated file gone: --prepare repairs exactly that
  shaders   the whole --prepare --hidden, now with the last step (the game makes its shaders)
  match     "Twisted Metal.exe --play --hidden" into a match (Sunsprings): at least 40 s of driving, counted in the pictures, and the log looked at
  narrow    the same with TMX_SPU_NARROW=1, the build for processors without AVX-512; the game alone (--engine), to read what only it says: which SPU programs run natively
Prints what it saw, ends with 1 if anything was not right. The buttons follow what the log says the game has reached, not the clock, because on a busy PC the menus come late. The pictures of the match should be looked at by a person: WORK_FOLDER/match, WORK_FOLDER/narrow"""
import os, re, shutil, struct, subprocess, sys, threading, time, zlib
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8'); sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where; P = where.GAME; a = sys.argv[1:]; share = []
if a[:1] == ['--relay']: r = subprocess.run(a[1:], capture_output=True); sys.stdout.buffer.write(r.stdout + r.stderr); sys.stdout.flush(); sys.exit(r.returncode)      # a windowed program's words get lost behind a queue that does not pass its own handles on
if '--share' in a: i = a.index('--share'); share = a[i + 1:]; a = a[:i]
def take(n, other):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return other
release, game, update, decrypt = take('--release', ''), take('--game', str(P / 'game/disc')), take('--update', str(P / 'game/update')), take('--decrypt', ''); only = take('--only', 'setup,damage,shaders,match,narrow').split(','); jobs = take('--jobs', '6'); seconds = int(take('--seconds', '150'))
if len(a) != 1: sys.exit(__doc__)
W = Path(a[0]).resolve(); W.mkdir(parents=True, exist_ok=True); home, data = W / 'Spiele für デモ Игра/Twisted Metal', W / 'Daten данные データ'; bad = []
def right(ok, what): print('  right: ' if ok else '  WRONG: ', what, flush=True); bad.extend([] if ok else [what]); return ok
if not decrypt:                                                       # the four files a player's RPCS3 would make, here from the project
    d = W / 'decrypted'; d.mkdir(exist_ok=True); decrypt = str(d)
    for f in ('game/EBOOT.elf', 'system/libsre.prx', 'system/libspurs_jq.prx', 'sdat/disc/tmxconfig.sdat.unedat'):
        if not (d / Path(f).name).exists(): shutil.copyfile(P / 'exe' / f, d / Path(f).name)
if not home.exists():
    if not release:
        release = str(W / 'release'); r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(where.KIT / 'tools/make_release.ps1'), '-NoZip', '-Out', release], cwd=P)
        if r.returncode or not Path(release, 'Twisted Metal.exe').exists(): sys.exit('make_release.ps1 did not make a release')
    shutil.copytree(release, home)
root = os.environ['SystemRoot']; temp = W / 'temp'; temp.mkdir(exist_ok=True)
clean = {k: v for k, v in os.environ.items() if k.upper() in ('SYSTEMROOT', 'SYSTEMDRIVE', 'WINDIR', 'COMSPEC', 'USERPROFILE', 'LOCALAPPDATA', 'APPDATA', 'PROGRAMDATA', 'PROGRAMFILES', 'NUMBER_OF_PROCESSORS', 'OS')}
clean.update(PATH=f'{root}\\System32;{root}', TEMP=str(temp), TMP=str(temp), TMX_JOBS=jobs, TMX_GPU='4090', TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', TMX_YES='1')
exe = str(home / 'Twisted Metal.exe'); log = data / 'logs/setup.txt'; made = data / 'build/code/made.txt'; dll = data / 'tmx_code.dll'; obj = data / 'build/code/obj'
def prepare(name, *more, queue=()):
    t = time.time(); r = subprocess.run([*queue, *([sys.executable, __file__, '--relay'] if queue else []), exe, '--prepare', '--hidden', '--game', game, '--update', update, '--decrypt', decrypt, '--data', str(data), *more], capture_output=True, cwd=root, env=dict(os.environ, **clean) if queue else clean, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    o = (r.stdout + r.stderr).decode('utf8', 'replace'); (W / f'{name}.txt').write_text(o, encoding='utf8'); t = time.time() - t; said = re.findall(r'compiling (\d+) of (\d+) files', log.read_text(encoding='utf8', errors='replace')) if log.exists() else []
    print(f'{name}: exit {r.returncode}, {t:.1f} s', f'compiled {said[-1][0]} of {said[-1][1]} files' if said else 'nothing compiled', '|', o.strip().splitlines()[-1][:300] if o.strip() else '', flush=True); return r.returncode, int(said[-1][0]) if said else 0, o
def ready(r): return right(r[0] == 0 and r[2].rstrip().endswith('progress 1 Ready'), 'it ends with Ready')

if 'setup' in only:
    r = prepare('setup', '--no-shaders'); ready(r); right(dll.exists() and dll.stat().st_size > 60 << 20, f'tmx_code.dll, {dll.stat().st_size / 1e6 if dll.exists() else 0:.0f} MB'); right(not list(home.rglob('*.dll.new')) and not (home / 'tmx_code.dll').exists() and not (home / 'user').exists(), "nothing was written into the program's folder but what Python keeps for itself")
    wide = len(list(obj.glob('spu_p*w.obj'))); right(wide > 100, f'{wide} files of the SPU programs were compiled for AVX-512 too (0 is right only on a processor without it)'); right(not (data / 'build/code/busy').exists(), 'the mark "is being prepared" is gone')
    r = prepare('again', '--no-shaders'); ready(r); right(r[1] == 0, 'the second time there is nothing to do'); print(f'  in the data folder: {sum(f.stat().st_size for f in data.rglob("*") if f.is_file()) / 1e6:.0f} MB')
if 'damage' in only:
    good = dll.read_bytes(); dll.write_bytes(good[:len(good) // 2]); r = prepare('dll_cut', '--no-shaders'); ready(r); right(r[1] == 0 and dll.stat().st_size == len(good), 'a cut tmx_code.dll is joined again, without compiling')
    b = bytearray(good); b[len(b) // 3] ^= 0xFF; dll.write_bytes(b); (data / 'build/code/ready.txt').unlink(missing_ok=True); r = prepare('dll_changed', '--no-shaders'); ready(r); right(dll.read_bytes() != bytes(b) and dll.stat().st_size == len(good), 'one changed byte in it is noticed too')
    o = sorted(obj.glob('spu_p1*.obj')); x = o[0].read_bytes(); o[0].write_bytes(x[:len(x) // 2]); x = bytearray(o[1].read_bytes()); x[len(x) // 2] ^= 0xFF; o[1].write_bytes(x); o[2].unlink(); dll.unlink(); r = prepare('objects', '--no-shaders'); ready(r); right(r[1] == 3, f'three damaged object files: {r[1]} compiled again')
    f = data / 'generated/spu/p11_0.cpp'; f.unlink(); r = prepare('translated', '--no-shaders'); ready(r); right(f.exists() and r[1] == 0, 'a translated file that is gone is made again')
if 'shaders' in only:
    r = prepare('whole', queue=share); ready(r); right('Compiling shaders' in r[2] and "couldn't be made ahead" not in log.read_text(encoding='utf8'), 'the game made its shaders')
def pixels(png):                                                      # the game's own pictures: 8 bits, 3 or 4 channels, rows as they are
    b = png.read_bytes(); w, h, bits, kind = struct.unpack('>IIBB', b[16:26]); n = 4 if kind == 6 else 3; d = b''; i = 8
    while i < len(b): k = struct.unpack('>I', b[i:i + 4])[0]; d += b[i + 8:i + 8 + k] if b[i + 4:i + 8] == b'IDAT' else b''; i += 12 + k
    raw = zlib.decompress(d); s = 1 + w * n; return w, h, lambda x, y: raw[y * s + 1 + x * n:y * s + 4 + x * n], all(raw[y * s] == 0 for y in range(h)) and bits == 8
def in_match(png):                                                    # is the display of a match there, and a scene behind it? The green or yellow bars at the lower right of the middle 16:9 (not orange: in the main menu the clown's shoulder is there), and more than one colour in the middle
    w, h, at, plain = pixels(png); wide = min(w, h * 16 / 9); left = (w - wide) / 2; spots = lambda x0, x1, y0, y1, n, m: [at(int(left + wide * (x0 + (x1 - x0) * i / n)), int(h * (y0 + (y1 - y0) * k / m))) for k in range(m) for i in range(n)]
    bar = spots(.8125, .9766, .9028, .9722, 105, 25); mid = [sum(c) for c in spots(.156, .844, .194, .75, 60, 40)]; m = sum(mid) / len(mid); return plain and sum(c[1] > 90 and c[1] > .75 * c[0] and c[1] - c[2] > 50 for c in bar) > .08 * len(bar), (sum((x - m) ** 2 for x in mid) / len(mid)) ** .5 / 3
# challenge mode, Sunsprings, one opponent: seconds after the main menu's music has begun
INTO = '2.8:cross 4.8:down 5.8:cross 9.8:down 10.2:down 10.6:down 11:left 11.4:left 11.8:left 12.2:left 12.6:left 13:down 13.4:down 13.8:down 14.2:right 14.6:down 15:right 16.4:cross 21.9:cross'
def player(p, D, told):                                               # the buttons: into the match when the main menu is there, driving when the arena has been opened, once more when the table of results is there
    said = open(D / 'press.txt', 'a'); seen = 0; state = ''; since = 0; n = 0
    def press(x): said.write(x.replace(' ', '\n') + '\n'); said.flush()
    while p.poll() is None:
        time.sleep(.1); new = ''
        if (D / 'log.txt').exists():
            with open(D / 'log.txt', encoding='utf8', errors='replace') as f: f.seek(seen); new = f.read(); seen = f.tell()
        for l in new.splitlines():
            if 'shell_mc2' in l and not state: state = 'menu'; press(INTO)
            elif re.search(r'open \S*USRDIR/(?:mp)?levels/\w+\.rtt', l): state = 'match'; since = time.time() + 6; n = 0; told.append(l.split()[0])
            elif 'menus: listen to the controllers 01' in l and state == 'match': state = 'table'; since = time.time() + 6.5
        if state in ('match', 'table') and time.time() > since: press(f'0:r2/3 1.2:{"left" if n % 2 else "right"}/0.6 2.4:square/1' if state == 'match' else '0:cross'); n += 1; since += 4 if state == 'match' else 14
def play(name, secs, direct=False, **more):
    D = W / name; shutil.rmtree(D, ignore_errors=True); D.mkdir(); (D / 'press.txt').write_text(''); env = dict(clean, TMX_LOG=str(D / 'log.txt'), TMX_SECONDS=str(secs), TMX_STATS='1', TMX_SHOT=str(D), TMX_SHOT_AT='+5s', TMX_PRESS='@' + str(D / 'press.txt').replace('\\', '/'), **more)
    t = time.time(); told = []
    if direct: env.update(TMX_DISC=str(data / 'game/disc') if (data / 'game/disc').exists() else game, TMX_UPDATE=str(data / 'game/update'), TMX_USER=str(data / 'user'), TMX_CODE=str(dll), TMX_SHADERC=str(home / 'bin/libshaderc_shared.dll'), TMX_CONTROLLERS=str(home / 'bin/gamecontrollerdb.txt'))
    p = subprocess.Popen([*share, *([exe, '--engine'] if direct else [exe, '--play', '--hidden', '--data', str(data)])], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=data if direct else root, env=dict(os.environ, **env) if share else env); threading.Thread(target=player, args=(p, D, told), daemon=True).start(); o = p.communicate()[0]; (W / f'{name}_said.txt').write_bytes(o); s = (D / 'log.txt').read_text(encoding='utf8', errors='replace') if (D / 'log.txt').exists() else ''
    pics = [p for p in sorted(D.glob('*.png')) if p.read_bytes()[-8:-4] == b'IEND'];      # the last one may be cut off by the end of the game
    print(f'{name}: {"the game alone" if direct else "the program"} ended with {p.returncode} after {time.time() - t:.0f} s (waiting for its turn included), {len(pics)} pictures', flush=True); right(f'{secs} seconds are over' in s, 'the game ran until its time was over'); right('gamecontrollerdb' not in s or 'no gamecontrollerdb' not in s, 'the list of controllers was found')
    ms = [float(x) for x in re.findall(r'a flip takes ([\d.]+) ms', s)]; print('  ms a picture:', *ms[-6:]); right(len(pics) >= secs // 5 - 6, f'{len(pics)} pictures'); late = [q for q in pics if told and float(re.search(r'_(\d+\.\d)s', q.name)[1]) > float(told[0])]; m = [(q, *in_match(q)) for q in late]; good = [q for q, on, spread in m if on and spread > 8]; print('  the arena was opened at', *told, 's' if told else 'NEVER: the buttons went astray')
    right(5 * len(good) >= 40, f'{5 * len(good)} s in a match by the pictures, at least 40 wanted' + (f'; for example {good[len(good) // 2].name}' if good else '')); return s + o.decode('utf8', 'replace')
if 'match' in only:
    play('match', seconds)
if 'narrow' in only:
    s = play('narrow', seconds, direct=True, TMX_SPU_NARROW='1'); n = sorted(set(re.findall(r'SPU program (\S+) runs natively', s)))
    if list((P / 'src').glob('effects_*.cpp')): right(len(n) > 0 and 'has other contents' not in s, f'SPU programs with a native version: {", ".join(n)}')
print('NOT RIGHT: ' + '; '.join(bad) if bad else 'everything was right'); sys.exit(bool(bad))
