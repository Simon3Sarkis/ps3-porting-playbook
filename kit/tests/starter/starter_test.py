"""PROGRAM.exe for a port on this PC (tools/make_exe.py, launcher/starter): python ../kit/tests/starter/starter_test.py        needs no game, Windows only, about 30 seconds
A made-up game in a folder with a blank and an accent gets its program; stand_in.cpp stands in for tmx.exe and writes down how it was started. No window is opened."""
import os, shutil, struct, subprocess, sys, tempfile, time
from pathlib import Path
K = Path(__file__).resolve().parents[2]; bad = 0; T = Path(tempfile.mkdtemp(prefix='starter_')); G = T / 'My gamé'; NAME = 'Made Up & Co.exe'
def say(ok, what, more=''): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what, '' if ok else more, flush=True)
clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('TMX_')} | {'PORT_GAME': str(G), 'TMX_NO_BOX': '1', 'PYTHONIOENCODING': 'utf8'}
def make(): r = subprocess.run([sys.executable, '-B', K / 'tools/make_exe.py'], env=clean, cwd=T, capture_output=True, text=True, encoding='utf8', errors='replace'); return r.returncode, r.stdout + r.stderr
def start(folder, *a, **more):                                         # from another folder than the game's, as a link on the desktop may do
    f = folder / 'started.txt'; f.unlink(missing_ok=True); r = subprocess.run([folder / NAME, *a], env=clean | more, cwd=T, timeout=30).returncode; end = time.time() + 15
    while r == 0 and not f.exists() and time.time() < end: time.sleep(.05)
    return r, [tuple(l.split('=', 1)) for l in f.read_text('utf8').splitlines()] if f.exists() else []
try:
    shutil.copytree(K / 'template', G); t = (G / 'game.txt').read_text('utf8'); t = t.replace('title = Empty Game', 'title = Made Up: "gamé™" \\new').replace('program = Empty Game ', 'program = Made Up & Co ').replace('version = 0.0.1', 'version = 1.2.3'); (G / 'game.txt').write_text(t, 'utf8')
    code, said = make(); say(code == 0 and (G / NAME).exists(), 'the program is made', said)
    if bad: sys.exit(1)
    say('without an icon' in said and 'not built yet' in said, 'a missing icon and a missing game are said', said)
    r = subprocess.run([sys.executable, '-B', '-c', 'import run; print(run.EXE)'], env=clean | {'PYTHONPATH': str(K / 'tests/system')}, cwd=T, capture_output=True, text=True, encoding='utf8', errors='replace'); say(r.stdout.strip() == NAME and "'system.exe'" not in (K / 'tests/system/run.py').read_text('utf8'), 'the program of the system tests is called like the game', r.stdout + r.stderr[-400:])
    r, _ = start(G); say(r == 1, 'without the game it ends with an error', r)
    sys.path.insert(0, str(K / 'tools')); os.environ['PORT_GAME'] = str(G); import where
    e = clean | dict(l.split('=', 1) for l in subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l); (G / 'build/runtime').mkdir(parents=True)
    subprocess.run([where.CLANG_CL, '-nologo', '-std:c++20', '-O1', '-MT', '-w', '-D_CRT_SECURE_NO_WARNINGS', K / 'tests/starter/stand_in.cpp', f'-Fo{T / "stand_in.obj"}', f'-Fe{G / "build/runtime/tmx.exe"}', '-link', 'user32.lib'], check=True, env=e)
    r, x = start(G, 'one', 'two words'); d = dict(x); say(r == 0 and x, 'it starts the game', (r, x)); say(d.get('folder') == str(G), "in the port's folder", x); say((d.get('TMX_USER'), d.get('TMX_LOG')) == ('user', 'build\\run\\log.txt') and (G / 'build/run').is_dir(), 'saves and log have their places', x)
    say([v for k, v in x if k == 'argument'] == ['one', 'two words'], 'arguments are passed on', x); say(d.get('window') == 'no', 'no black window beside the game', x)
    r = subprocess.run([G / NAME, 'fail'], env=clean, cwd=T, timeout=30).returncode; say(r == 1, 'a game that ends at once is not passed over', r)
    at = time.time(); r = subprocess.run([G / NAME, 'stay'], env=clean, cwd=T, timeout=30).returncode; at = time.time() - at; say(r == 0 and at < 8.5, 'a game that goes on is left to itself', (r, at)); time.sleep(max(0, 10 - at))
    _, x = start(G, TMX_USER='elsewhere'); say(dict(x).get('TMX_USER') == 'elsewhere', 'what is already set stays', x)
    p = (G / NAME).read_bytes(); at = struct.unpack_from('<I', p, 60)[0]; say(struct.unpack_from('<H', p, at + 24 + 68)[0] == 2, 'a program with windows, not a console program')
    say(p.count('Made Up: "gamé™" \\new'.encode('utf-16le')) >= 2 and '1.2.3'.encode('utf-16le') in p, 'title and version of game.txt are in it')
    icon = bytes(4 * 16 * 16); i = struct.pack('<IiiHHIIiiII', 40, 16, 32, 1, 32, 0, len(icon), 0, 0, 0, 0) + icon + bytes(64); (G / 'launcher/icon').mkdir(parents=True); (G / 'launcher/icon/game.ico').write_bytes(struct.pack('<HHHBBBBHHII', 0, 1, 1, 16, 16, 0, 0, 1, 32, len(i), 22) + i)
    code, said = make(); say(code == 0 and 'without an icon' not in said and len((G / NAME).read_bytes()) > len(p), 'made again, now with the icon', said)
    before = (G / NAME).read_bytes()
    with open(G / NAME, 'rb'): code, said = make()
    say(code != 0 and 'could not be replaced' in said and (G / NAME).read_bytes() == before, 'one that is in use is left alone, and that is said', said)
    (G / NAME).rename(T / 'ours.exe'); (G / NAME).write_bytes(b'MZ of somebody else'); code, said = make(); say(code != 0 and 'left alone' in said and (G / NAME).read_bytes() == b'MZ of somebody else', 'a program that it did not make is left alone', said); (T / 'ours.exe').replace(G / NAME)
    M = T / 'moved'; G.rename(M); r, x = start(M); say(r == 0 and dict(x).get('folder') == str(M), 'the whole folder can be moved', (r, x))
finally: shutil.rmtree(T, ignore_errors=True)
print(f'{bad} wrong' if bad else 'right'); sys.exit(bad != 0)
