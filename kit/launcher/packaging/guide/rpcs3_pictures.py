"""Pictures of RPCS3's own window for the guide, for every PS3 game:  python rpcs3_pictures.py GAME_FOLDER RPCS3_FOLDER GAME_ID TITLE
RPCS3_FOLDER: a fresh copy of your own, unpacked for this and nothing else: never one that somebody uses. It runs on a desktop that nobody sees (unseen.py), without internet, and knows one made-up game, with the icon of GAME_FOLDER.
Makes rpcs3_firmware.png (the menu File: Install Firmware, Install Packages). There is no "Check for Game Updates" in RPCS3 (looked for in 0.0.44). The place of the click belongs to RPCS3 0.0.44 at the size below: look at the pictures."""
import os, shutil, sys, time
from pathlib import Path
sys.path[:0] = [str(Path(__file__).parent), str(Path(__file__).resolve().parents[2] / 'tests')]; import made_up as m, unseen as u
G, P = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(); ID, TITLE = sys.argv[3:5]; W, H, SCALE = 1500, 1000, 1.15
game = P.parent / 'Games' / TITLE; m.game(game, TITLE, ID); shutil.copy(G / 'icon.png', game / 'PS3_GAME/ICON0.PNG'); (P / 'config').mkdir(exist_ok=True); (P / 'config/games.yml').write_text(f'{ID}: {game.as_posix()}/\n', 'utf8'); (P / 'GuiConfigs').mkdir(exist_ok=True); (P / 'GuiConfigs/CurrentSettings.ini').write_text('[Meta]\ncheckUpdateStart=false\ncurrentStylesheet=default\n\n[main_window]\ninfoBoxEnabledWelcome=false\nshowWelcome=false\n', 'utf8')
nowhere = 'http://127.0.0.1:9'; i = u.start(f'"{P / "rpcs3.exe"}"', P, dict(os.environ, QT_SCALE_FACTOR=str(SCALE), QT_QPA_PLATFORM='windows:nowmpointer', http_proxy=nowhere, https_proxy=nowhere, all_proxy=nowhere))
def ours(): return [x for x in u.windows(i.pid) if x[3].startswith('Qt')]
def take(name):                                                        # the window and the menus over it, without the frame that Windows leaves black here; the menu at the left is what counts
    w = ours(); base = next(x for x in w if x[1].startswith('RPCS3 0')); L, T, R, B = base[2]; p = u.shot(base[0])
    for x in reversed([x for x in w if x[0] != base[0]]): p.paste(u.shot(x[0]), (x[2][0] - L, x[2][1] - T))
    p = p.crop((12, 0, 872, 740)); p.save(G / 'pictures' / f'{name}.png', optimize=True); print(name, p.size, [x[2] for x in w])
try:
    for k in range(40):
        time.sleep(1); w = [x for x in ours() if x[1].startswith('RPCS3 0')]
        if w and k > 6: break
    h = w[0][0]; u.U.MoveWindow(h, 100, 60, W, H, 1); time.sleep(3); u.click(h, 40, 22); time.sleep(1.5); take('rpcs3_firmware')
finally: u.stop(i)
