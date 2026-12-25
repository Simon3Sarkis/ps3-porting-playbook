"""rate_drive.py TMX.EXE OUT_FOLDER RATE:SLOW [RATE:SLOW...] [X_Y=value...]: one run of the game (test build, see test_only.cpp) with the same drive once per RATE, 14.5 s of the game's time each. RATE: o = the original 30,
a number, u = as fast as possible, j = every picture another time from 1/144 to 1/40 s, s = 120 with single pictures of 150 ms. SLOW: so many times slower goes the clock, so that every picture is ready in time.
Then rate_phases.py OUT_FOLDER compares. The first two should be o:2. Drive, seconds after the start of a part: 0.5 put on a start point, 1.5 gas, 4.5 brake, 6 put there again, 7 jump, 9 gas and right, 11 machine gun, 12.6 and 13.2 weapon.
The game is started from the current folder (the project). No window, no sound."""
import os, subprocess, sys, time
from pathlib import Path
B = Path(__file__).resolve().parent; exe, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2]); A = [a for a in sys.argv[3:] if '=' not in a]; K = [a.split('=', 1) for a in sys.argv[3:] if '=' in a]; T, L = 79.0, 14.5
if out.exists(): sys.exit(f'{out} is there')
(out / 'user').mkdir(parents=True); out = out.resolve()
MENUS = '38.0:cross 40.0:down 41.0:cross 45.0:down 45.4:down 45.8:down 46.2:left 46.6:left 47.0:left 47.4:left 47.8:left 48.2:down 48.6:down 49.0:down 49.4:down 50.8:cross 56.3:cross'.split()   # split screen against one computer player, first level
DRIVE = '1.5:square/3 4.5:circle/1.2 7:l1/.3 7:r1/.3 9:lx+/1.8 9:square/1.8 11:l2/1.5 12.6:r2/.2 13.2:r2/.2'
press = MENUS + ['%.2f:%s' % (T + i * L + float(d.split(':')[0]), d.split(':')[1]) for i in range(len(A)) for d in DRIVE.split()]; seconds = int(T + sum(L * int(a.split(':')[1]) for a in A) + 6)
e = dict(os.environ, TMX_USER=str(out / 'user'), TMX_LOG=str(out / 'log.txt'), TMX_SOUND='0', TMX_WINDOW='0', TMX_YES='1', TMX_STATS='1', TMX_FPS='30', TMX_SECONDS=str(seconds), TMX_PRESS=' '.join(press), TMX_FORCE=str(B / 'seed.txt'), TMX_WATCH=f'{B / "watch.txt"},{out / "watch.bin"}',
         TMX_PLAN=','.join('%.2f:%s' % (T + i * L, a) for i, a in enumerate(A)) + ',%.2f:30:1' % (T + len(A) * L), TMX_PLACE='-1360,586,' + '+'.join('%.2f' % (T + i * L + x) for i in range(len(A)) for x in (.5, 6)), TMX_OBJECTS=f'{T},{T + len(A) * L},{out}/objects.bin'); e.update(K)
(out / 'args.txt').write_text(' '.join(sys.argv[3:]) + ' TMX_PLAN=' + e['TMX_PLAN']); t = time.time(); print('about', seconds, 's', flush=True)
with open(out / 'out.txt', 'wb') as o:
    p = subprocess.Popen([str(exe)], env=e, stdout=o, stderr=subprocess.STDOUT)
    try: r = p.wait(seconds + 120)
    except subprocess.TimeoutExpired: subprocess.run(['taskkill', '/T', '/F', '/PID', str(p.pid)], capture_output=True); p.wait(); r = 124
print('exit', r, round(time.time() - t), 's'); sys.exit(0 if (out / 'objects.bin').stat().st_size > 1000 else 1)
