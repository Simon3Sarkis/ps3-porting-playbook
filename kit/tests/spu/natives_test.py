"""The list of SPU loops that the game does natively (translate.py --natives): python ../kit/tests/spu/natives_test.py [TRANSLATE.py]        in the folder of a game that has such a list; no compiler, the translator's text is read.
The loop is asked for once, in the program that the list names, and nowhere else; without the list nobody asks. A program with other contents, one that is not there and an address that is no head of a loop end the translation."""
import json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter(); T = a[0] if a else (K / 'tools/spu/translate.py').resolve(); G = game_file.of(); bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
if not G.spu.natives: sys.exit('game.txt names no list of native loops')
(image, sha, at), (name, _, _) = next(iter(game_file.natives(G.spu.natives).items())); src = Path(G.programs[0].spu); line = next(l for l in Path(G.spu.natives).read_text('utf8').splitlines() if l.startswith(image))
with tempfile.TemporaryDirectory() as t:
    t = Path(t); d = t / 'spu'; d.mkdir(); p = [x for x in json.load(open(src / 'index.json'))['programs'] if x['image'] == image]; json.dump(dict(programs=p), open(d / 'index.json', 'w')); shutil.copy2(src / image, d)
    def run(text=None):
        o = t / 'o'; shutil.rmtree(o, ignore_errors=True); c = [sys.executable, '-I', '-B', '-X', 'utf8', str(T)]
        if text is not None: (t / 'natives.txt').write_text(text); c += ['--natives', str(t / 'natives.txt')]
        r = subprocess.run([*c, str(d), str(o)], capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k[:4] != 'TMX_'}); return r.returncode, (r.stdout + r.stderr).strip(), {f.name: f.read_text('utf8') for f in o.glob('*')} if o.exists() else {}
    rc, said, plain = run(); say(rc == 0 and not any(name in x for x in plain.values()), 'without a list nobody asks' + ('' if rc == 0 else '  ' + said[-300:]))
    rc, said, new = run(line + '\n'); n = [f for f in new if f'if ({name})' in new[f]]; say(rc == 0 and len(n) == 1 and new[n[0]].count(f'if ({name})') == 1, f'with it the loop at {at:X} asks for {name} once'); say(rc == 0 and [f for f in new if new[f] != plain.get(f)] == n, 'and nothing else is different')
    for what, text, words in (('other contents', line.replace(sha, '0' * 40), 'is not the one'), ('a program that is not there', line.replace(image, '99_job_X.bin'), 'not there'), ('no head of a loop', re.sub(r'\b%X\b' % at, f'{at + 4:X}', line), name), ('no list', 'hello\n', 'line 1')):
        rc, said, new = run(text); say(rc != 0 and words in said, f'refused: {what}: {said.splitlines()[-1][-160:] if said else ""}')
    r = subprocess.run([sys.executable, '-I', '-B', str(T), str(d), str(t / 'o')], capture_output=True, text=True, env=dict(os.environ, TMX_SIZES=str(t / 'gone.json'))); say(r.returncode != 0 and 'gone.json is not there' in r.stdout + r.stderr, 'refused: a TMX_SIZES that is not there')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
