"""The pictures of the setup window for the guide:  python make_pictures.py GAME_FOLDER RELEASE_FOLDER WORK_FOLDER [NAME ...] [--real FOLDER]
Real pictures: the window draws itself into them, larger than on the screen (240 dpi), and is never shown. The files that it finds are made up (tests/made_up.py) and lie in WORK_FOLDER; shown are neutral folders instead (--show-as): C:\\Games\\My game.
--real FOLDER: one folder with the real files; for setup_progress, which needs a whole installation (minutes). Which pictures there are stands in GAME_FOLDER/pictures.py, so that the next game only changes that."""
import os, runpy, shutil, subprocess, sys, time
from pathlib import Path
TITLE = ''                                                          # the name of the game's program, from GAME_FOLDER/pictures.py
def message(G, R, W, name, p):                                        # a message of the program, taken from a desktop that nobody sees
    import unseen as u
    home = W / 'dialog' / TITLE; shutil.rmtree(home, ignore_errors=True); shutil.copytree(R, home, copy_function=os.link); p['fill'](home); d = W / 'run' / name; d.mkdir(parents=True, exist_ok=True)
    i = u.start(f'"{home / p["exe"]}"', 'C:/Windows', dict({k: v for k, v in os.environ.items() if not k.startswith('TMX_')}, TMX_SOUND='0', TMX_LOOK_ONLY_HERE='1', TEMP=str(d), TMP=str(d)))
    try:
        for k in range(60):
            time.sleep(.5); w = [x for x in u.windows(i.pid) if x[3] == '#32770']
            if w: break
        else: print(name, 'WAS NOT MADE: no message', u.windows(i.pid)); return False
        time.sleep(1.5); f = u.shot(w[0][0]); f = f.crop((11, 0, f.width - 11, f.height - 11)); (G / 'pictures').mkdir(exist_ok=True); f.save(G / 'pictures' / f'{name}.png', optimize=True); print(name, f.size); return True
    finally: u.stop(i)
def shoot(G, R, W, name, p, real=None):
    if p.get('message'): return message(G, R, W, name, p)
    d = W / 'run' / name; shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); one = real if p.get('real') else W / 'one' / name
    if not p.get('real') and not one.exists(): p['fill'](one)
    home = one / p.get('home', 'P'); keep = home.exists()
    if not keep: shutil.copytree(R, home, copy_function=os.link)
    show = '|'.join(f'{str(a)}={b}' for a, b in [(home, p.get('home_as', 'C:\\Games\\My game')), (one, 'C:\\Games\\My game'), (W / 'installed', 'C:\\Users\\You\\AppData\\Local\\Programs\\' + TITLE), *p.get('as', []), ('free on ' + W.drive, 'free on C:')]) + f'|free={p.get("free", 412)}'; at = p.get('at', W / 'installed'); at = at() if callable(at) else at
    env = dict({k: v for k, v in os.environ.items() if not k.startswith('TMX_')}, TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', TMX_LOOK_ONLY_HERE='2', TEMP=str(d), TMP=str(d), **p.get('env', {}))
    r = subprocess.Popen([str(home / p['exe']), '--hidden', '--snap', str(d), '--theme', 'light', '--screen', '240,9000,9000', '--show-as', show, '--setup-choices', f'=|=|=|{at if at else ""}', '--shortcut-folder', str(p.get('shortcuts', d / 's')), '--setup-script', p['script'], '--no-game', *p.get('line', [])], env=env, cwd='C:/Windows', stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    take = f'*_{p.get("take", "guide")}.png'
    while r.poll() is None:                                            # a picture out of the middle of an installation: when it is there the rest is not needed
        time.sleep(.5)
        if p.get('real') and any(d.glob(take)): time.sleep(2); r.kill(); r.wait()
    f = next(iter(d.glob(f'*_{p.get("take", "guide")}.png')), None); ok = bool(f)
    if ok: from PIL import Image; i = Image.open(f).convert('RGB'); (G / 'pictures').mkdir(exist_ok=True); i.save(G / 'pictures' / f'{name}.png', optimize=True); print(name, i.size)
    else: print(name, 'WAS NOT MADE, exit', r.returncode, d)
    if not keep: shutil.rmtree(home)
    return ok
if __name__ == '__main__':
    a = sys.argv[1:]; real = None
    if '--real' in a: i = a.index('--real'); real = Path(a[i + 1]).resolve(); del a[i:i + 2]
    G, R, W = (Path(x).resolve() for x in a[:3]); sys.path[:0] = [str(Path(__file__).resolve().parents[2] / 'tests'), str(Path(__file__).parent)]; own = runpy.run_path(str(G / 'pictures.py'), init_globals=dict(W=W, R=R)); all_, TITLE, bad = own['PICTURES'], own['TITLE'], 0
    for n, p in all_.items():
        if a[3:] and n not in a[3:] or p.get('real') and not real: continue
        bad += not shoot(G, R, W, n, p, real)
    sys.exit(bad)
