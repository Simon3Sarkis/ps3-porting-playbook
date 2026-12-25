"""The setup as the player meets it: it looks by itself, "Get what is missing", an earlier version that is brought up to date, too little room, out of a zip file.
  python launcher/tests/one_folder_test.py RELEASE_FOLDER OUT [RPCS3.7z PS3UPDAT.PUP FOLDER_WITH_THE_FIVE_PACKAGES]
OUT: new or from an earlier run. Hidden windows, made-up copies of the game (made_up.py). With the last three "Get what is missing" is tried too, against fetch_test.py's server on this PC; nothing goes to the internet."""
import os, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import fetch_test as f, made_up as m
sys.stdout.reconfigure(encoding='utf-8'); a = [Path(x).resolve() for x in sys.argv[1:]]; R, O = a[:2]; exe = 'Twisted Metal.exe'; bad = []; n = 0
def want(ok, what, s=''):
    global n; n += 1
    if not ok: bad.append(what)
    print('right:' if ok else 'WRONG:', what, '' if ok else '\n      ' + s[-1500:].replace('\n', '\n      '), flush=True)
def program(at):                                                      # the release at another place: names only, no copies
    shutil.rmtree(at, ignore_errors=True); shutil.copytree(R, at, copy_function=os.link); return at
def start(at, script, *line, near=True, temp=None, **more):           # a real first start: no --data, no --root
    d = O / 'run'; shutil.rmtree(d, ignore_errors=True); (d / 'temp').mkdir(parents=True); t = temp or d / 'temp'
    env = dict({k: v for k, v in os.environ.items() if not k.startswith('TMX_')}, TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', **{'TMX_LOOK_ONLY_HERE': '2' if near else '1', 'TEMP': str(t), 'TMP': str(t), **more}); s0 = time.time()
    r = subprocess.run([str(at / exe), '--hidden', '--snap', str(d), '--setup-script', script + '; close', *(line if '--setup-choices' in line else ('--setup-choices', f'=|=|=|{O / "goes here"}', *line)), '--shortcut-folder', str(O / 'shortcuts')], env=env, cwd='C:/Windows', capture_output=True, timeout=100)
    logs = [x for x in (t / 'Twisted Metal/setup.txt', at / 'data/logs/setup.txt', O / 'goes here/data/logs/setup.txt', O / 'old/data/logs/setup.txt') if x.exists()]; s = max(logs, key=lambda x: x.stat().st_mtime).read_text('utf8') if logs else ''; return r.returncode, s, d
def case(name, where):
    if not where.exists(): m.CASES[name](where)
    return where
ON, OFF = 'install is on', 'install is off'; shutil.rmtree(O / 'shortcuts', ignore_errors=True); (O / 'shortcuts').mkdir(parents=True); shutil.rmtree(O / 'goes here', ignore_errors=True)
# ---- it looks by itself: beside the program, and in the folder above, also when Windows has made a folder in a folder out of the zip. Names of other alphabets, blanks, long ones
for name in ('Twisted Metal', 'Скрученный метал é ñ', 'long ' + 'n' * 120):
    one = O / name; case('as_downloaded', one) if not one.exists() else None; r, s, d = start(program(one / 'TwistedMetal-1.0.0-windows-x64/TwistedMetal-1.0.0-windows-x64'), 'say; snap near'); want(ON in s and 'offered' not in s and s.count(': right ') == 4 and list(d.glob('*near.png')), f'everything in one folder and the program in a folder of a folder: {name[:30]}', s); shutil.rmtree(one / 'TwistedMetal-1.0.0-windows-x64')
one = O / 'beside'; shutil.rmtree(one, ignore_errors=True); case('in_one_heap', one); program(one / 'x'); [os.replace(x, one / x.name) for x in (one / 'x').iterdir()]; r, s, d = start(one, 'say'); want(ON in s and s.count(': right ') == 4, 'the player\'s files lie between those of the program', s)
r, s, d = start(one, 'press install'); there = {p.name for p in (O / 'goes here').iterdir()}; want('Copying the program - done' in s and 'rpcs3' in s.lower() and there <= {*(p.name for p in R.iterdir()), 'data'} and exe in there, 'only the program is copied, not what the player has put beside it: ' + ', '.join(sorted(there)), s); shutil.rmtree(O / 'goes here')
# ---- nothing may be written there: it is looked at all the same
ro = O / 'Twisted Metal'; at = program(ro / 'P'); everyone = '*S-1-1-0'; subprocess.run(['icacls', str(at), '/deny', everyone + ':(WD,AD)'], capture_output=True)
try: r, s, d = start(at, 'say'); want(ON in s and not (at / 'Downloaded').exists(), 'a folder that nobody may write to', s)
finally: subprocess.run(['icacls', str(at), '/remove:d', everyone], capture_output=True)
# ---- too little room: said, and another drive is taken by itself if the player has not chosen one
one = O / 'Twisted Metal'; at = program(one / 'P'); r, s, d = start(at, 'say; snap little', '--show-as', 'free=1'); want(OFF in s, 'too little room: INSTALL is off', s); here = one.drive
r, s, d = start(at, 'say', '--show-as', f'free{here[0]}=333|freeC=77|free=5'); want(f'333 GB free on {here}' in s, 'the free space is that of the drive it is installed on', s)
if here != 'C:': r, s, d = start(at, 'say', '--setup-choices', '=|=|=|', '--show-as', f'freeC=77|free{here[0]}=333'); want('77.0 GB free on C:' in s and 'Local\\Programs' in s, 'the same for its usual place on C:', s)
if here != 'C:': r, s, d = start(at, 'say', '--setup-choices', '=|=|=|', '--show-as', f'freeC=1|free{here[0]}=400'); want(ON in s and f'too little room in C:' in s and f'into {here}\\Games\\Twisted Metal' in s, 'too little room on C:, so the drive where the game lies', s)
# ---- out of a zip file: Windows puts the program alone, or all of it, into its folder for temporary files. Nothing but that is looked through
t = O / 'temp zip'; shutil.rmtree(t, ignore_errors=True); case('all_folder', t / 'somebody else'); at = program(t / 'Temp1_TwistedMetal-1.0.0.zip/TwistedMetal-1.0.0'); r, s, d = start(at, 'say', temp=t); want('choice 0: none' in s or 'choice 0: wrong' in s, 'started out of a zip file, all of it unpacked: other temporary files are left alone', s)
alone = t / 'Temp2/only'; alone.mkdir(parents=True); os.link(R / exe, alone / exe); r, s, d = start(alone, 'say', temp=t); want(r == 3 and 'inside the zip file' in s, 'started out of a zip file, the program alone', s)
# ---- an earlier version is brought up to date where it is, and nothing is asked
old = O / 'old'; shutil.rmtree(old, ignore_errors=True); program(old); c = case('all_folder', O / 'copy'); (old / 'data/user').mkdir(parents=True); (old / 'data/user/setup.ini').write_text(f'[setup]\ndisc = {(c / "Twisted Metal").as_posix()}\nupdate = {(c / "RPCS3/dev_hdd0/game/BCUS98106").as_posix()}\ndecrypt = {(c / "RPCS3/rpcs3.exe").as_posix()}\nversion = 1.06\ninstalled = 0.2.0\n', 'utf8')
(O / 'shortcuts/Desktop').mkdir(exist_ok=True); subprocess.run(['powershell', '-NoProfile', '-Command', f'$s = (New-Object -ComObject WScript.Shell).CreateShortcut("{O / "shortcuts/Desktop/Twisted Metal.lnk"}"); $s.TargetPath = "{old / exe}"; $s.Save()'], check=True)
new = program(O / 'new download/P'); (O / 'new download/note.txt').write_text('so that nothing above is looked at'); r, s, d = start(new, 'say; snap update', '--setup-choices', '=|=|=|'); want(ON in s and 'version 0.2.0 is installed in ' + str(old) in s and s.count(': right ') == 4 and f'choice 0: right {(c / "Twisted Metal").as_posix()}' in s and f'into {old}' in s, 'an earlier version is found by its shortcut, with everything that was chosen then', s)
version = (Path(__file__).parents[1] / 'src/version.inc').read_text('utf8').strip().strip('"'); ini = old / 'data/user/setup.ini'; text = ini.read_text('utf8')
for v, label, says in ((version[:-1] + ('0' if version[-1] != '0' else '1'), 'UPDATE', f'This makes it version {version}.'), (version, 'INSTALL AGAIN', 'It is installed again.')): ini.write_text(text.replace('installed = 0.2.0', f'installed = {v}'), 'utf8'); r, s, d = start(new, 'say', '--setup-choices', '=|=|=|'); want(f'button {label}: Version {v} is installed. {says}' in s, f'installed is {v}, this one is {version}: {label}', s)
ini.write_text(text, 'utf8')
# ---- an update stays in the folder of the installed version, whatever the free space is: the saved games are there
(old / exe).unlink(); shutil.copy2(R / exe, old / exe); b = bytearray((old / exe).read_bytes()); b[-1] ^= 1; (old / exe).write_bytes(b)      # a file of its own: only another name of the program that runs here would count as running
here = old.drive; r, s, d = start(new, 'say; snap update_little', '--setup-choices', '=|=|=|', '--show-as', f'free{here[0]}=1|free*=400'); want(OFF in s and f'into {old}' in s and 'too little room in' not in s and 'GB too little' in s and 'button UPDATE' in s, 'an update with too little room: it stays where it is, and how much is missing is said', s)
saves = {'dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-/PARAM.SFO': b'one', 'dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-/SYS-DATA': b'story', 'dev_hdd0/home/00000001/trophy/NPWR00295_00/TROPUSR.DAT': b'cups', 'settings.ini': b'[picture]\nfps = 60\n'}
def put(at, v, when=None):
    for n, b in v.items(): p = at / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b); os.utime(p, (when, when)) if when else None
def have(at): return {p.relative_to(at).as_posix(): p.read_bytes() for p in at.rglob('*') if p.is_file()}
put(old / 'data/user', saves, 1700000000); put(old / 'data/user', {'dev_hdd1/cache/FIOSCACHE/cache.dat': b'x' * 99}); was = have(old); before_ = lambda: {k: v for k, v in have(old).items() if not k.startswith('data/logs/') and k != 'data/user/setup.ini'}; was = before_()
def second(to, *line): return start(new, 'say; snap second; press install', '--setup-choices', f'=|=|=|{to}', *line)
if len(a) > 4:                                                         # with the real RPCS3 the made-up game gets as far as its program, which cannot be decrypted
    to = O / 'second'; shutil.rmtree(to, ignore_errors=True); r, s, d = second(to); logs = to / 'data/logs/setup.txt'; s += logs.read_text('utf8') if logs.exists() else ''; u = to / 'data/user'; got = {k: v for k, v in have(u).items()} if u.exists() else {}
    want('button INSTALL: This makes a second installation' in s and str(old) in s, 'another folder chosen by hand: a second installation, and the old folder is named', s); want({k: got.get(k) for k in saves} == saves and not any('cache.dat' in k for k in got), f'the saved games and settings are copied, the cache is not: {sorted(got)}', s); want(before_() == was, 'the old installation is as it was', s)
    # what is newer there stays, a saved game as a whole; what is older gives way and is kept
    put(u, {'dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-/SYS-DATA': b'played on here', 'settings.ini': b'old'}); os.utime(u / 'settings.ini', (1600000000, 1600000000)); r, s, d = second(to); got = have(u); want(got['dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-/SYS-DATA'] == b'played on here' and got['settings.ini'] == saves['settings.ini'] and b'old' in [v for k, v in got.items() if k.startswith('replaced/')], 'once more: what is newer there stays, what gives way is kept', s)
    # a saved game that is a link: what lies behind it is copied; a link to nowhere is said, and nothing is copied
    save = old / 'data/user/dev_hdd0/home/00000001/savedata'; away = O / 'saves elsewhere'; shutil.rmtree(away, ignore_errors=True); os.replace(save / 'BCUS98106-FIXED-', away); link = lambda at, to_: subprocess.run(['cmd', '/c', 'mklink', '/J', str(at), str(to_)], check=True, capture_output=True); link(save / 'BCUS98106-FIXED-', away)
    third = O / 'third'; shutil.rmtree(third, ignore_errors=True); r, s, d = second(third); got = have(third / 'data/user'); want({k: got.get(k) for k in saves} == saves and not (third / 'data/user/dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-').is_junction(), 'a saved game that is a link to another place: it is copied, not the link', s)
    os.replace(away, O / 'saves gone'); fourth = O / 'fourth'; shutil.rmtree(fourth, ignore_errors=True); r, s, d = second(fourth); s += (fourth / 'data/logs/setup.txt').read_text('utf8') if (fourth / 'data/logs/setup.txt').exists() else ''; want('It is a link to a place that is not there' in s and 'Nothing was copied, and nothing is lost' in s and not (fourth / 'data/user/settings.ini').exists(), 'a link to a place that is not there: said, and it does not go on without the saved game', s)
    os.rmdir(save / 'BCUS98106-FIXED-'); os.replace(O / 'saves gone', save / 'BCUS98106-FIXED-')
# ---- the installed one is running: nothing is changed before that is said
import ctypes; k32 = ctypes.WinDLL('kernel32', use_last_error=True); k32.CreateFileW.restype = ctypes.c_void_p
was = have(old); h = k32.CreateFileW(str(old / exe), 0x80000000, 1, None, 3, 0, None)      # held as Windows holds a program that runs: others may read it, nobody may write
r, s, d = start(new, 'press install', '--setup-choices', '=|=|=|'); now = have(old); want('The game is running. Close it' in s and now == was, 'an update while the game runs: said, and not one file has changed: ' + str([k for k in set(was) | set(now) if was.get(k) != now.get(k)][:4]), s); k32.CloseHandle(ctypes.c_void_p(h))
os.remove(O / 'shortcuts/Desktop/Twisted Metal.lnk')
# ---- an installation without a shortcut, portable, in a place of its own: found beside the download, or shown to the setup; its saved games and settings are at stake
place = O / 'place'; shutil.rmtree(place, ignore_errors=True); mine = program(place / 'Play it here'); (mine / 'portable.txt').write_text(''); (mine / 'data/user').mkdir(parents=True); (mine / 'data/user/setup.ini').write_text((old / 'data/user/setup.ini').read_text('utf8'), 'utf8'); fresh_ = program(place / 'Download/P'); choices = ('--setup-choices', '=|=|=|')
def found(s): return f'version 0.2.0 is installed in {mine}' in s and f'into {mine}:' in s and 'button UPDATE: Version 0.2.0 is installed' in s and s.count(': right ') == 4 and ON in s
r, s, d = start(fresh_, 'say; snap portable', *choices, TMX_LOOK_ONLY_HERE='3'); want(found(s), 'a portable one without a shortcut, beside the folder of the download: found at the start', s)
far = program(O / 'far away/a/P'); (O / 'far away/a/x.txt').write_text('x')
for word, where, what in (('look', mine, 'its folder is dropped on the window'), ('look', place, 'the folder above it is dropped on the window'), ('dir', mine, 'its folder is chosen under Options')): r, s, d = start(far, f'{word} {where}; say', *choices); want(found(s), 'a portable one: ' + what, s)
r, s, d = start(far, f'dir {O / "far away/empty"}; say', *choices); want('button' not in s and 'is installed in' not in s and f'into {O / "far away"}' in s, 'a folder without one is only a folder', s)
# ---- "Get what is missing", from a server on this PC
if len(a) > 4:
    port = f.serve(a[2:5]); url = lambda how: f'http://127.0.0.1:{port}/{how}/'; one = O / 'get'; shutil.rmtree(one, ignore_errors=True); case('only_game', one); home = program(one / 'P'); got = home / 'Downloaded'
    r, s, d = start(home, 'say; press get; say; snap after', TMX_FETCH_FROM=url('real')); want(r == 1 and OFF in s and s.rstrip().count(ON) == 1 and s.count('downloaded, size and sum are right') == 7 and {x.name for x in got.iterdir()} == {'rpcs3.7z', 'PS3UPDAT.PUP', 'Update 1.06', 'downloaded by the setup.txt'} and s.count(': right ') == 1 + 4, 'all three come, and INSTALL goes on', s)
    f.SEEN.clear(); r, s, d = start(home, 'say', TMX_FETCH_FROM=url('real')); want(ON in s and 'offered' not in s and not f.SEEN, 'the next start finds them by itself and asks nobody', s); shutil.rmtree(got)
    r, s, d = start(home, 'press optional; press get; say', TMX_FETCH_FROM=url('real')); want(s.count('size and sum are right') == 2 and ON in s and 'goes on without it' in s and not (got / 'Update 1.06').exists(), 'without the update, when the player switches it off', s); shutil.rmtree(got)
    r, s, d = start(home, 'press get; say; snap error', TMX_FETCH_FROM=url('missing')); want(OFF in s and 'getting: RPCS3 could not be downloaded. The file is not on 127.0.0.1 any more' in s and list(d.glob('*error.png')), 'it does not work: said on the page, and the page stays', s)
    shutil.rmtree(got, ignore_errors=True); f.SEEN.clear(); r, s, d = start(home, 'say; press optional; say'); want(not f.SEEN and not got.exists(), 'without a click nobody is asked, and nothing is written', s)
print(f'{n} ways, {len(bad)} wrong'); sys.exit(bool(bad))
