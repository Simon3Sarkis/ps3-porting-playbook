"""The setup window on screens it could be too tall for: python launcher/tests/window_test.py RELEASE_FOLDER OUT
Hidden windows with a pretended screen (--screen DPI,WIDTH,HEIGHT; the room is what the taskbar leaves). Pictures of every size go to OUT; look at them. A few seconds"""
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
R, O = (Path(x).resolve() for x in sys.argv[1:3]); exe = str(R / 'Twisted Metal.exe'); O.mkdir(parents=True, exist_ok=True)
SCREENS = [(96, 1920, 1032), (168, 1920, 1032), (192, 1920, 1032), (240, 1920, 1032), (216, 2560, 1392), (240, 2560, 1392), (120, 1366, 720), (144, 1366, 720), (96, 1024, 560), (144, 3840, 2112)]
def one(s):
    dpi, w, h = s; d = O / f'{w}x{h}_{dpi * 100 // 96}'; d.mkdir(exist_ok=True); r = subprocess.run([exe, '--hidden', '--root', str(R), '--data', str(d / 'data'), '--snap', str(d), '--screen', f'{dpi},{w},{h}', '--setup-stay'], timeout=60, capture_output=True, env=dict(os.environ, TMX_SOUND='0')); s = (d / 'data/logs/setup.txt').read_text(encoding='utf8', errors='replace')
    m = re.findall(r'setup window: (\d+) x (\d+) on', s); ok = m and int(m[-1][0]) <= w and int(m[-1][1]) <= h; return ok, f'{"right" if ok else "WRONG"}: {dpi * 100 // 96} % on {w} x {h}: {m[-1] if m else "no window"} (exit {r.returncode})'
with ThreadPoolExecutor(5) as x: res = list(x.map(one, SCREENS))
for _, t in res: print(t)
bad = sum(not ok for ok, _ in res); print(f'{len(res)} windows, {bad} too big for their screen'); sys.exit(bool(bad))
