"""mutants.py LLVM      are the tests worth something? Known faults are put into copies of the engine, one each; chain_test.py has to say no to every one"""
import os, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
H = Path(__file__).resolve().parents[1]; LLVM = sys.argv[1]; T = Path(tempfile.mkdtemp(prefix='mutants_'))
M = [('files of the translators are forgotten', 'build.py', "        if made_old: L.update(", "        if 0: L.update("), ('the disc is not looked at in a repair', 'build.py', "return len(F) >= least and not any(n in self.bad for n in F) and all(", "return len(F) >= least and all("),
     ('a damaged source counts as right', 'build.py', "if n in self.bad and n in old and [v[0], c] != old[n][:2]:", "if 0:"), ('an unfinished folder is not ours', 'desk.py', "return (d / '~setup/busy').is_file() or (", "return ("),
     ('an interrupted move is not finished', 'build.py', "self.work = self.to / NEW; finish_moving(self.to);", "self.work = self.to / NEW;"), ('the wrong program is taken', 'build.py', "elif hashlib.sha1(data).hexdigest() != sha: raise", "elif 0: raise"), ('packages are not checked', 'build.py', "if not k.right(step): raise", "if 0: raise"), ('old files stay', 'build.py', "for n in p['gone']: (to / n).is_file() and (to / n).unlink()", "pass"),
     ('a missing disc file is not noticed', 'build.py', "if not need and len(names) < self.g.DISC_FILES: raise", "if 0: raise"), ('a missing needed file is not noticed', 'build.py', "if gone: raise", "if 0: raise"), ('no look at the room', 'build.py', "if room < need: raise", "if 0: raise"), ('two at once', 'build.py', "except OSError: self._lock.close(); self._lock = None; raise No(", "except OSError: return\n        if 0: raise No("), ('objects are always made anew', 'build.py', "if m and m[0] == key and o.is_file()", "if 0 and o.is_file()"),
     ('the right folder is not made', 'ps3.py', "y.parent.mkdir(parents=True, exist_ok=True); os.rename(x, y)", "os.rename(x, y)"), ('empty folders stay', 'ps3.py', "(folder / p).rmdir()", "pass"), ('the plan of broken-off names is not read', 'build.py', "ok = go(old) if old else True", "ok = True"),
     ("the player's own file is replaced", 'ps3.py', "left.append(a); continue", "os.replace(x, y)"), ('the plan is any text', 'build.py', "if isinstance(r, dict) else {}", ""), ('the look at what is missing does not know the new names', 'build.py', "if not b: raise", "raise")]
def one(i):
    what, f, a, b = M[i]; d = T / str(i); shutil.copytree(H / 'engine', d / 'engine'); shutil.copytree(H / 'tests', d / 'tests'); p = d / 'engine' / f; s = p.read_text('utf8')
    if s.count(a) != 1: return f'{what}: the place is not there ({s.count(a)})'
    p.write_text(s.replace(a, b), 'utf8'); (d / 'tmp').mkdir()
    r = subprocess.run([sys.executable, '-B', str(d / 'tests/chain_test.py'), LLVM], capture_output=True, text=True, env=os.environ | dict(TMPDIR=str(d / 'tmp'), CHAIN_SECONDS='200'))
    if r.returncode == 3: return f'{what}: ' + next((x for x in r.stdout.splitlines() if x.startswith('STOPPED')), 'stopped by the limit')
    return None if r.returncode else f'{what}: not noticed'
def one_and_clean(i):
    try: return one(i)
    finally: shutil.rmtree(T / str(i), ignore_errors=True)
with ThreadPoolExecutor(int(sys.argv[2]) if len(sys.argv) > 2 else 5) as ex: bad = [x for x in ex.map(one_and_clean, range(len(M))) if x]
shutil.rmtree(T); print(len(M), 'faults,', len(bad), 'not noticed', *('\n  ' + x for x in bad)); sys.exit(bool(bad))
