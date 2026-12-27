"""trips.py: the same change of place again and again, and how often it was reached: M of N (rule 6.15). Film to level, level to film, menu to level, level to level.
    python trips.py CASES.json [--times 20] [--out FOLDER] [--only NAME]     |     --self-test
CASES.json: {"start": ["program", "argument with {fps}", ..], "cwd": "..", "env": {"TMX_FPS": "{fps}", "TMX_LOG": "{dir}/log.txt"}, "log": "{dir}/log.txt", "seconds": 90, "beside": 1,
             "bad": "STOPPED|no new picture for", "trips": {"film seen, then level 2": {"env": {"TMX_PRESS": ".."}, "reached": "text of the log that only the new place writes", "then": 5}, ..},
             "ways": [{"fps": "30"}, {"fps": "240"}, {"fps": "240", "cores": 4}]}
{dir} is a new folder of each try, {fps} and the other words come from the way. A try is reached when "reached" (a regular expression) stands in the log and the game still lives `then` seconds later. Everything else has failed: ended by itself, stopped, "bad" in the log, too late.
"ends": true in a trip: the program that is started is a player that drives the game and ends by itself with 0 when it was there (then "reached" is what it writes). A picture rate changes when things are ready: presses follow the log or the game's memory, never the clock.
The logs of the tries that failed stay; the folders of the others go at once. Ends with 1 when a single one failed, and with 2 when nothing was tried: no result is no success."""
import ctypes as C, json, os, re, shutil, subprocess, sys, time; from concurrent.futures import ThreadPoolExecutor; from pathlib import Path
def fill(x, w): return re.sub(r'\{(\w+)\}', lambda m: str(w.get(m[1], m[0])), x) if isinstance(x, str) else [fill(y, w) for y in x] if isinstance(x, list) else {k: fill(v, w) for k, v in x.items()} if isinstance(x, dict) else x
def few(p, n):                                                         # the program gets n logical processors, as on a small PC
    k = C.WinDLL('kernel32'); k.SetProcessAffinityMask.argtypes = [C.c_void_p, C.c_size_t]; own = C.c_size_t(); every = C.c_size_t(); k.GetProcessAffinityMask.argtypes = [C.c_void_p, C.POINTER(C.c_size_t), C.POINTER(C.c_size_t)]; k.GetProcessAffinityMask(int(p._handle), C.byref(own), C.byref(every)); bits = [i for i in range(64) if every.value >> i & 1][:n]; k.SetProcessAffinityMask(int(p._handle), sum(1 << i for i in bits))
def once(c, name, trip, way, D):
    D.mkdir(parents=True); w = dict(way, dir=D.as_posix()); env = {k: v for k, v in os.environ.items() if not k.startswith('TMX_')} | fill(c.get('env', {}), w) | fill(trip.get('env', {}), w); log = Path(fill(c['log'], w)); t0 = time.time(); why = ''; at = None; bad = re.compile(c.get('bad', r'STOPPED|no new picture for'))
    with open(D / 'out.txt', 'wb') as o:
        p = subprocess.Popen(fill(c['start'], w) + fill(trip.get('more', []), w), cwd=c.get('cwd') or None, env=env, stdout=o, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        if way.get('cores'): few(p, int(way['cores']))
        try:
            while not why:
                time.sleep(.25); now = time.time() - t0; text = log.read_text('utf8', 'replace') if log.exists() else ''; m = bad.search(text)
                if m: why = 'stopped: ' + text[m.start():m.start() + 90].split('\n')[0]
                elif at is None and re.search(trip['reached'], text): at = now
                elif at is not None and now - at >= trip.get('then', 5) and not trip.get('ends'): break
                elif p.poll() == 0 and trip.get('ends') and at is not None: break
                elif p.poll() is not None: why = f'ended by itself, code {p.returncode}, after {now:.0f} s'
                elif (at is None or trip.get('ends')) and now > trip.get('seconds', c.get('seconds', 90)): why = f'not there after {now:.0f} s'
        finally:
            if p.poll() is None: subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], capture_output=True) if os.name == 'nt' else p.kill()      # with the game that a player has started
            p.wait(30)
    return why, at
def go(c, times, out, only=None):
    Q = [(n, t, w, k) for w in c.get('ways', [{}]) for n, t in c['trips'].items() if not only or only == n for k in range(times)]; R = {}
    def one(q): n, t, w, k = q; way = ' '.join(f'{a}={b}' for a, b in w.items()) or 'as it is'; D = out / re.sub(r'\W+', '_', f'{n} {way} {k + 1}'); why, at = once(c, n, t, w, D); (shutil.rmtree(D, ignore_errors=True) if not why else None); return n, way, k, why, at
    with ThreadPoolExecutor(int(c.get('beside', 1))) as ex:
        for n, way, k, why, at in ex.map(one, Q):
            R.setdefault((n, way), []).append((why, at))
            if why: print(f'  FAILED {n} | {way} | try {k + 1}: {why}', flush=True)
    good = 0
    for (n, way), L in R.items(): ok = [a for y, a in L if not y]; good += len(ok); print(f'{len(ok):3d} of {len(L)}  {n} | {way}' + (f' | there after {min(ok):.0f} to {max(ok):.0f} s' if ok else ''))
    print(f'all together {good} of {len(Q)}'); return 2 if not Q else good < len(Q)
def self_test():
    import tempfile; d = Path(tempfile.mkdtemp()); g = d / 'game.py'
    g.write_text("import os,sys,time\nl=open(os.environ['TMX_LOG'],'w'); w=sys.argv[1]; l.write('menu\\n'); l.flush(); time.sleep(.3)\nif w=='ends': sys.exit(3)\nl.write('STOPPED: x\\n' if w=='stops' else 'level 2 begins\\n' if w!='late' else 'waits\\n'); l.flush()\nif w=='after': time.sleep(.3); sys.exit(0)\ntime.sleep(20)\n", 'utf8')
    c = lambda what: dict(start=[sys.executable, str(g), what], log='{dir}/l.txt', env=dict(TMX_LOG='{dir}/l.txt'), seconds=2, beside=3, trips={'t': dict(reached='level 2 begins', then=1)}, ways=[dict(fps='30'), dict(fps='240', cores=2)])
    ok = [go(c('good'), 2, d / 'a') == 0, not list((d / 'a').iterdir()), go(c('ends'), 1, d / 'b') == 1, go(c('stops'), 1, d / 'c') == 1, go(c('late'), 1, d / 'e') == 1, go(c('after'), 1, d / 'f') == 1, len(list((d / 'f').iterdir())) == 2, go(c('good'), 1, d / 'g', only='nothing') == 2]; shutil.rmtree(d, ignore_errors=True); print(f'{sum(map(bool, ok))} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    a = sys.argv[1:]; sys.stdout.reconfigure(encoding='utf-8')
    if '--self-test' in a: sys.exit(self_test())
    if not a or not Path(a[0]).is_file(): print(__doc__); sys.exit(2)
    opt = lambda n, d: a[a.index(n) + 1] if n in a else d; out = Path(opt('--out', Path(a[0]).with_suffix('') / time.strftime('%m%d_%H%M%S'))); sys.exit(go(json.loads(Path(a[0]).read_text('utf8')), int(opt('--times', 20)), out, opt('--only', None)))
