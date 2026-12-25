"""The list of mistakes in SPU programs that a translation puts right (translate.py --repairs): python ../kit/tests/spu/repairs_test.py [TRANSLATE.py]        in the folder of a game; no compiler, the translator's text is read.
A made repair in the game's smallest program with a constant to change (the game's own list is not used): the program is another one afterwards, says so in its table, and nothing else changes. What does not fit ends the translation."""
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; a = [Path(x).resolve() for x in sys.argv[1:]]; K = where.enter(); T = a[0] if a else (K / 'tools/spu/translate.py').resolve(); G = game_file.of(); bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
src = Path(G.programs[0].spu); every = sorted((x for x in json.load(open(src / 'index.json'))['programs'] if x['kind'] == 'module' or x['kind'] == 'policy'), key=lambda x: x['size']) or sorted(json.load(open(src / 'index.json'))['programs'], key=lambda x: x['size'])
with tempfile.TemporaryDirectory() as t:
    t = Path(t); d = t / 'spu'; d.mkdir()
    def run(text=None):
        o = t / 'o'; shutil.rmtree(o, ignore_errors=True); c = [sys.executable, '-I', '-B', '-X', 'utf8', str(T)]
        if text is not None: (t / 'repairs.txt').write_text(text); c += ['--repairs', str(t / 'repairs.txt')]
        r = subprocess.run([*c, str(d), str(o)], capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k[:4] != 'TMX_'}); return r.returncode, (r.stdout + r.stderr).strip(), {f.name: f.read_text('utf8') for f in o.glob('*')} if o.exists() else {}
    def place(p):                                                      # an `il` with a small constant in the translated code: (address, offset in the image, word)
        b = (src / p['image']).read_bytes(); l = (p.get('loads') or [dict(at=0xA00 if p['kind'] == 'policy' else 0, file=0, bytes=len(b))])[0]; table = next(x for n, x in new.items() if n.endswith('_table.cpp')); runs = [tuple(int(y, 16) for y in x.split(', ')) for x in table.split('runs[][2] = { {')[1].split('} };')[0].split('}, {')]
        return next(((x, l['file'] + x - l['at'], w) for lo, hi in runs for x in range(lo, hi, 4) for w in [struct.unpack_from('>I', b, l['file'] + x - l['at'])[0]] if w >> 23 == 0x081 and 0 < w >> 7 & 0xFFFF < 0x7000), None)
    for p in every:
        json.dump(dict(programs=[p, *[x for x in every if x is not p][:1]]), open(d / 'index.json', 'w')); [shutil.copy2(src / x['image'], d) for x in json.load(open(d / 'index.json'))['programs']]
        rc, said, new = run()
        if rc == 0 and (at := place(p)): break
    else: sys.exit('no program with a constant to change')
    plain = new; x, off, w = at; w2 = w + (1 << 7); sha = hashlib.sha1((src / p['image']).read_bytes()).hexdigest(); line = f'{p["image"]} {sha} {x:X} {w:08X} {w2:08X}'
    say(not any('repairs' in v for v in plain.values()), 'without a list the text says nothing about repairs')
    rc, said, new = run('; why\n\n' + line + ' ; because\n'); diff = sorted(f for f in new if new[f] != plain.get(f)); say(rc == 0 and set(new) == set(plain) and diff and all(f.startswith('p00') for f in diff), f'{p["image"]} at {x:X}: only this program changes: {" ".join(diff)}' + ('' if rc == 0 else ' ' + said[-300:]))
    want = f'static const SpuRepair repairs[] = {{ {{0x{off:X}, 0x{w:08X}, 0x{w2:08X}}} }};'; say(sum(v.count(want) for v in new.values()) == 1 and new.get('p00_table.cpp', '').count(', 1, repairs };') == 1, 'its table has the place in the image and both words')
    alone = t / 'alone'; shutil.copytree(d, alone); b = bytearray((alone / p['image']).read_bytes()); struct.pack_into('>I', b, off, w2); (alone / p['image']).write_bytes(b); d, keep = alone, d; rc, said, made = run(); d = keep       # the same as a translation of a program that was right from the beginning
    say(rc == 0 and all(made[f] == new[f] for f in new if f != 'p00_table.cpp'), 'and the code is that of a program that has the right word from the beginning')
    for what, text, words in (('other contents', line.replace(sha, '0' * 40), 'is not the one'), ('another instruction there', line.replace(f'{w:08X}', '12345678'), f'stands {w:08X}, not 12345678'), ('no code there', line.replace(f' {x:X} ', ' 3FFF0 '), 'stands no code'), ('a program that is not there', line.replace(p['image'], '99_module_X.bin'), 'not there: 99_module_X.bin'),
                              ('twice', line + '\n' + line, 'line 2: '), ('nothing changes', line.replace(f'{w2:08X}', f'{w:08X}'), 'line 1: not IMAGE'), ('not on a word', line.replace(f' {x:X} ', f' {x + 2:X} '), 'line 1: not IMAGE'), ('no list', 'hello\n', 'line 1: not IMAGE')):
        rc, said, new = run(text); say(rc != 0 and words in said, f'refused: {what}: {said.splitlines()[-1][-160:] if said else ""}')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
