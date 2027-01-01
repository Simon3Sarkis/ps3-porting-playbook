"""For the tests that ask whether other tests notice mistakes: one program of a built game, made once more with a source changed. Only the parts that read the changed file are compiled, the others are those of the real build, and nothing in the kit or in the game's build is touched.
  p = Program(game, 'Twisted Metal.exe' | 'tests/finder_test.exe');  p.make(folder, 'src/finder.cpp', old, new)   -> '' or what went wrong. The program then lies in the folder"""
import os, re, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; sys.path.insert(0, str(R.parent / 'tools')); import where
LOW = 0x4000; PART = re.compile(r'-Fo"?([^"]+?\.obj)'); USE = {'src/opened.h': ['ui_sources.obj']}      # who reads a header, as far as a mistake in it is to be seen
ENV = dict(os.environ)
def tools():                                                          # the compiler's surroundings, once
    if 'TMX_CHANGED' not in ENV: ENV.update(l.split('=', 1) for l in subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l); ENV['TMX_CHANGED'] = '1'
    return ENV
class Program:
    def __init__(self, game, name):
        self.game, self.name = Path(game).resolve(), name; self.target = (self.game / 'build/release' / name).as_posix(); tools()
        self.cmds = [l for l in subprocess.run([str(where.NINJA), '-f', str(self.game / 'build/release/obj/build.ninja'), '-t', 'commands', self.target], capture_output=True, text=True, cwd=self.game).stdout.splitlines() if l.strip()]
        self.parts = [(PART.search(c)[1], c) for c in self.cmds if PART.search(c)]
        if len(self.parts) < 5: sys.exit(f'{name}: build it first ({len(self.parts)} parts)')
        self.resources = [(self.game / 'build/release/obj/launcher.res').as_posix()] if any('launcher.res' in c for c in self.cmds) else []
    def do(self, c): return subprocess.run(c, capture_output=True, text=True, errors='replace', cwd=self.game, env=ENV, creationflags=LOW)
    def make(self, d, file, old, new):
        d = Path(d); shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); L = d / 'launcher'; shutil.copytree(R, L, ignore=shutil.ignore_patterns('tests', '__pycache__', 'icon')); f = L / file; s = f.read_bytes().decode('utf8').replace('\r\n', '\n')
        if new is not None:
            if s.count(old) != 1: return f'the place is there {s.count(old)} times'
            f.write_bytes(s.replace(old, new).encode('utf8'))
        names = USE.get(file) or [f'ui_{f.stem}.obj']; out = {}
        for o, c in self.parts:
            if Path(o).name not in names: continue
            to = (d / Path(o).name).as_posix(); r = self.do(c.replace(R.as_posix(), L.as_posix()).replace(str(R), str(L)).replace(o, to))
            if r.returncode: return 'not built: ' + (r.stdout + r.stderr)[-700:]
            out[o] = to
        if len(out) != len(names): return f'not built: not all parts are there: {names}'
        exe = d / Path(self.name).name; link = re.sub(r'@\S*".*?"\.rsp|@".*?"\.rsp|@".*?\.rsp"', lambda _: ' '.join(f'"{x}"' for x in [out.get(o, o) for o, _ in self.parts] + self.resources), self.cmds[-1].replace(self.target + '"', exe.as_posix() + '"')); r = self.do(link)
        return '' if exe.exists() and not r.returncode else 'not built: not linked: ' + (r.stdout + r.stderr)[-700:]
def own_release(d, release, exe):                                     # a release folder with this program: bin is that of the real one. away() before the folder is deleted
    d.mkdir(parents=True); subprocess.run(['cmd', '/c', 'mklink', '/J', str(d / 'bin'), str(Path(release).resolve() / 'bin')], capture_output=True); os.link(exe, d / 'Twisted Metal.exe'); return d
def away(d): (d / 'bin').exists() and (d / 'bin').rmdir()             # the junction, not what it leads to
