"""The setup's first page: one folder, and what was found in it. Every state of it, driven by a script inside the window, and pictures of it.
  python launcher/tests/page_test.py RELEASE_FOLDER OUT [--decrypt FOLDER_WITH_DECRYPTED_FILES] [--scales 100,150,200] [--light]
OUT: new or from an earlier run; made-up copies (made_up.py) and the pictures go there. Hidden windows, a few seconds. Look at the pictures: this test only reads what the page says about itself."""
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import made_up as m
sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]
def take(n, other=''):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return other
decrypt = take('--decrypt'); scales = [int(x) for x in take('--scales', '100,150,200').split(',')]; light = '--light' in a; a = [x for x in a if x != '--light']
if len(a) != 2: sys.exit(__doc__)
R, O = (Path(x).resolve() for x in a); exe = str(R / 'Twisted Metal.exe'); M = O / 'made up'; SCREEN = {100: '96,1920,1032', 125: '120,1920,1032', 150: '144,2560,1392', 200: '192,3840,2112'}
for c in m.CASES:
    if not (M / c).exists(): m.CASES[c](M / c)
p = lambda x: (M / x).as_posix(); ON, OFF = 'install is on', 'install is off'; right = lambda i, x: f'choice {i}: right {p(x)}'
one = lambda c, *says: (c, f'look {p(c)}', says, {})
# name, script (before "say" and the picture), what the log has to say (a "!" before it: must not), environment
STATES = [('start', '', (OFF, 'choice 0: none', 'choice 1: none', 'choice 2: none'), {}),
    one('all_folder', ON, right(0, 'all_folder/Twisted Metal'), right(1, 'all_folder/RPCS3/dev_hdd0/game/BCUS98106'), right(2, 'all_folder/RPCS3/rpcs3.exe')), one('iso_packages', ON, right(0, 'iso_packages/Twisted Metal (USA).iso'), right(1, 'iso_packages/Update'), 'five packages'),
    one('no_update', OFF, 'choice 1: wrong', 'Update 1.06 was not found', right(0, 'no_update/Twisted Metal')), one('old_update', OFF, 'choice 1: wrong', 'version 1.04'), one('half_update', OFF, '1.02 and 1.05 are missing. All five packages are needed'), one('cut_package', OFF, '1.05 is not complete'), one('other_package', OFF, 'another game: BCES00081'),
    one('two_copies', ON, right(0, 'two_copies/Twisted Metal')), ('two_copies_other', f'look {p("two_copies")}; press other 0 1', (ON, right(0, 'two_copies/Twisted Metal (USA).iso')), {}),
    one('encrypted', OFF, 'encrypted'), one('split', OFF, 'cut into pieces'), one('split_66600', OFF, 'cut into pieces'), one('archive', OFF, 'is an archive. Unpack it first'), one('edition', OFF, 'another edition', 'BCES01010'), one('other_games', OFF, '2 other games are here'), one('incomplete', OFF, 'weapons.bnk is missing'), one('cut_image', OFF, 'ends too early'), one('better_copy', ON),
    one('no_firmware', OFF, 'no PS3 system software yet', 'choice 2: wrong'), one('no_rpcs3', OFF, 'RPCS3 was not found', 'choice 2: wrong'), one('letters', ON), one('empty', OFF, 'Twisted Metal was not found here', 'RPCS3 was not found'),
    ('known', f'look {p("known/empty")}', (ON, right(0, 'known/elsewhere/TM'), 'Your RPCS3 knows where it is'), {}), ('gone', 'look Q:/Games/Twisted Metal' if not os.path.exists('Q:/') else 'look W:/Games', (OFF, 'is not there any more. Connect it'), {}),
    ('looking', f'begin {p("deep")}; wait 1200; snap looking; press stop', (OFF, 'Stopped: not every folder'), {'TMX_LOOK_SLOW': '300'}), ('stopped', f'begin {p("deep")}; wait 400; press stop', (OFF, 'Stopped: not every folder'), {'TMX_LOOK_SLOW': '150'}),
    ('two_folders', f'look {p("no_rpcs3")}; look {p("all_folder/RPCS3")}', (ON, right(0, 'no_rpcs3/Twisted Metal'), right(2, "all_folder/RPCS3/rpcs3.exe"), 'Not found in this folder, so it stays as it was: Game'), {}),
    ('update_changed', f'look {p("no_update")}; slot 1 {p("iso_packages/Update")}', (ON, right(0, 'no_update/Twisted Metal'), right(1, 'iso_packages/Update')), {}), ('changed_to_wrong', f'look {p("all_folder")}; slot 0 {p("edition/Twisted Metal Europe")}', (OFF, 'choice 0: wrong', right(1, 'all_folder/RPCS3/dev_hdd0/game/BCUS98106')), {}),
    ('dropped', f'drop {p("all_folder")}', (ON, right(0, 'all_folder/Twisted Metal')), {}), ('dropped_iso', f'drop {p("iso_packages/Twisted Metal (USA).iso")}', (ON, right(0, 'iso_packages/Twisted Metal (USA).iso')), {}), ('again', f'look {p("two_copies")}; press again', (ON, 'looking through ' + p('two_copies')), {})]
if decrypt: STATES.append(('packages_without_rpcs3', f'look {p("iso_packages")}; slot 2 {Path(decrypt).as_posix()}', (OFF, 'only RPCS3 can unpack them'), {}))
def run(job):
    (name, script, says, more), scale = job; d = O / f'{scale}{"_light" if light else ""}' / name; d.mkdir(parents=True, exist_ok=True)
    for old in d.glob('*.png'): old.unlink()
    log = d / 'data/logs/setup.txt'; log.unlink(missing_ok=True); r = subprocess.run([exe, '--hidden', '--root', str(R), '--data', str(d / 'data'), '--snap', str(d), '--theme', 'light' if light else 'dark', '--screen', SCREEN[scale], '--setup-choices', '=|=|=|', '--setup-script', f'{script}; say; snap {name}; close'.lstrip('; ')], timeout=60, capture_output=True, env=dict(os.environ, TMX_SOUND='0', TMX_LOOK_ONLY_HERE='1', TEMP=str(d), TMP=str(d), **more))
    s = log.read_text('utf8') if log.exists() else ''; bad = [x for x in says if x not in s] + ([] if list(d.glob(f'*_{name}.png')) else ['no picture']) + ([] if r.returncode == 1 else [f'exit {r.returncode}']) + (['a button was not there'] if 'it is not there or off' in s else []); return name, scale, bad
with ThreadPoolExecutor(4) as x: res = list(x.map(run, [(s, k) for k in scales for s in STATES]))
for name, scale, bad in res:
    if bad: print(f'WRONG: {name} at {scale} %: {bad}')
# ---- the ways in without a click: --folder, something dropped on the program, the command line of RecompLauncher, and what an earlier version remembered
B = O / 'program'; more = []
def start(name, *line, ini=''):
    d = B / name; d.mkdir(parents=True, exist_ok=True); log = d / 'data/logs/setup.txt'; log.unlink(missing_ok=True); f = d / 'data/user/setup.ini'; f.parent.mkdir(parents=True, exist_ok=True); f.write_text(ini, 'utf8'); r = subprocess.run([exe, '--hidden', '--root', str(R), '--data', str(d / 'data'), *line], timeout=60, capture_output=True, env=dict(os.environ, TMX_SOUND='0', TMX_LOOK_ONLY_HERE='1', TMX_HIDDEN_WINDOW='1', TEMP=str(d), TMP=str(d)))
    return r.returncode, (r.stdout + r.stderr).decode('utf8', 'replace'), log.read_text('utf8') if log.exists() else '', d
def want(name, ok, what): more.append(bool(ok)); print(f'{"right" if ok else "WRONG"}: {name}: {what}')
snap = lambda n: ('--snap', str(B / n), '--setup-stay')
c, out, log, d = start('dropped_on_program', p('letters'), *snap('dropped_on_program')); want('a folder dropped on the program', c == 1 and 'looking through ' + p('letters') in log.replace('\\', '/') and 'Game: Twisted Metal, US edition' in log and list(d.glob('*_choose.png')), c)
c, out, log, d = start('folder', '--folder', p('iso_packages/Twisted Metal (USA).iso'), *snap('folder')); want('--folder with an .iso', c == 1 and 'a disc image' in log and 'five packages' in log, c)
c, out, log, d = start('folder_gone', '--folder', p('never was'), *snap('folder_gone')); want('--folder that is not there', c == 1 and 'not there' in log, c)
c, out, log, d = start('prepare_no_update', '--prepare', '--folder', p('no_update')); want('--prepare --folder without the update', c == 2 and 'wrong-input update Update 1.06 was not found' in out and 'Check for Game Updates' in out and not (d / 'data/game').exists(), (c, out.strip()[:160]))
c, out, log, d = start('prepare_half', '--prepare', '--game', p('all_folder/Twisted Metal'), '--update', p('half_update/Update'), '--decrypt', p('all_folder/RPCS3/rpcs3.exe')); want('--prepare with half the packages', c == 2 and '1.02 and 1.05 are missing' in out, (c, out.strip()[:160]))
c, out, log, d = start('prepare_firmware', '--prepare', '--game', p('all_folder/Twisted Metal'), '--update', p('all_folder/RPCS3'), '--decrypt', p('no_firmware/RPCS3/rpcs3.exe')); want('--prepare, RPCS3 without system software', c == 2 and 'wrong-input decrypt RPCS3 has no PS3 system software yet' in out and 'Install Firmware' in out, (c, out.strip()[:260]))
if decrypt: c, out, log, d = start('prepare_packages', '--prepare', '--folder', p('iso_packages'), '--decrypt', decrypt); want('--prepare, packages but no RPCS3', c == 2 and 'only RPCS3 can unpack them' in out, (c, out.strip()[:160]))
old = f'[setup]\ndisc = {p("all_folder/Twisted Metal")}\nupdate = {p("all_folder/RPCS3/dev_hdd0/game/BCUS98106")}\ndecrypt = {p("all_folder/RPCS3/rpcs3.exe")}\n'
c, out, log, d = start('remembered', '--setup', '--setup-script', 'say; snap remembered; close', *snap('remembered'), ini=old); want('what an earlier version remembered', c == 1 and all(x in log for x in (right(0, 'all_folder/Twisted Metal'), right(1, 'all_folder/RPCS3/dev_hdd0/game/BCUS98106'), right(2, 'all_folder/RPCS3/rpcs3.exe'), ON)), c)
print(f'{len(STATES)} states, {len(res)} windows, {sum(bool(b) for *_, b in res)} wrong; {len(more)} ways in, {more.count(False)} wrong'); sys.exit(any(b for *_, b in res) or not all(more))
