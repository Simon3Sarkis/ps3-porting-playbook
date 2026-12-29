"""Images and copies whose file names another program has cut: python tests/names_test.py names_test.exe EMPTY_FOLDER      (names_test.cpp; and the Linux setup's reader, linux_setup/engine/ps3.py, on the same images)"""
import hashlib, importlib.util, os, random, subprocess, sys
from pathlib import Path
exe, T = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(); here = Path(__file__).resolve(); spec = importlib.util.spec_from_file_location('ps3', here.parents[2] / 'linux_setup/engine/ps3.py'); ps3 = importlib.util.module_from_spec(spec); spec.loader.exec_module(ps3)
if not hasattr(os, 'pread'):                                           # Windows has none
    def pread(fd, n, at): os.lseek(fd, at, 0); return os.read(fd, n)
    os.pread = pread; os.O_BINARY and None
fails = 0; count = 0
def check(ok, what):
    global fails, count; count += 1
    if not ok: fails += 1; print('FAILED', what)
R = random.Random(3); names = ['PS3_DISC.SFB', 'PS3_GAME/PARAM.SFO', 'PS3_GAME/ICON0.PNG', 'PS3_GAME/USRDIR/EBOOT.BIN', 'PS3_GAME/USRDIR/many/zero.dat']
for l in range(12):
    names += [f'PS3_GAME/USRDIR/packed/levels/level{l:02}/{n}' for n in ('dialogue.stream.e.dat', 'dialogue.stream.f.dat', 'sound.dat', 'a_name_that_is_much_longer_than_a_first_list_can_hold_1.dat', 'a_name_that_is_much_longer_than_a_first_list_can_hold_2.dat')]
    names += [f'PS3_GAME/USRDIR/films/l{l:02}_s{k:03}_0_a_scene.muxed.avi' for k in range(6)]
disc = T / 'disc'; lengths = {}
for i, n in enumerate(names):
    k = 0 if n.endswith('zero.dat') else 4000 if n.endswith(('.e.dat', '.f.dat')) else 5000 + i * 3; b = (f'{i} {n} '.encode() * 400)[:k] if k else b''; b += bytes(k - len(b)); p = disc / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b); lengths[n] = len(b)      # speech of two languages: the same length to the byte
lst = T / 'list.txt'; lst.write_text(''.join(f'{lengths[n]} {n}\n' for n in names), 'utf8', newline='\n'); wanted = [(lengths[n], n) for n in names]
def run(*a): r = subprocess.run([str(exe), *map(str, a)], capture_output=True, text=True, encoding='utf8'); return r.stdout.splitlines()
def sums(d): return {p.relative_to(d).as_posix(): hashlib.sha1(p.read_bytes()).hexdigest() for p in Path(d).rglob('*') if p.is_file()}
true = {n: hashlib.sha1((disc / n).read_bytes()).hexdigest() for n in names}; right = sorted(f'{lengths[n]} {n}' for n in names)
for kind in ('whole', 'pc', 'cut'):
    iso = T / f'{kind}.iso'; subprocess.run([sys.executable, str(here.parent / 'make_iso.py'), str(disc), str(iso), '--whole', *([] if kind == 'whole' else ['--' + kind])], check=True, stdout=subprocess.DEVNULL)
    a, b = sorted(run('image', iso)), sorted(run('image', iso, lst)); check((a == right) == (kind != 'cut'), f'{kind}: without a list the names are {"true" if kind != "cut" else "cut"}'); check(b == right, f'{kind}: with the list of the disc: {[x for x in b if x not in right][:3]}')
    with ps3.Iso(iso) as d: check((sorted(f'{d.bytes(n)} {n}' for n in d.files) == right) == (kind != 'cut'), f'{kind}: Linux without a list'); check(d.name_rightly(wanted) == [] and sorted(f'{d.bytes(n)} {n}' for n in d.files) == right, f'{kind}: Linux with the list'); check(all(hashlib.sha1(d.read(n, 1 << 20)).hexdigest() == true[n] for n in names), f'{kind}: Linux reads what belongs to the name')
    to = T / f'out_{kind}'; run('copy', iso, to, lst); check(sums(to) == true, f'{kind}: unpacked, every file has its own content')
# several files with one and the same cut name: each is found by its length; those that are alike in that too, and the ones another program lost, are said to be absent
iso = T / 'same.iso'; subprocess.run([sys.executable, str(here.parent / 'make_iso.py'), str(disc), str(iso), '--whole', '--cut', '--same'], check=True, stdout=subprocess.DEVNULL); b = sorted(run('image', iso, lst)); check([x for x in b if not x.startswith('ABSENT')] == right and len(b) == len(right), f'the same name for several: {[x for x in b if x not in right][:3]}')
with ps3.Iso(iso) as d: check(len(set(d.files)) == len(names) and d.name_rightly(wanted) == [] and all(hashlib.sha1(d.read(n, 1 << 20)).hexdigest() == true[n] for n in names), 'the same name for several: Linux')
b = bytearray(iso.read_bytes()); k = b.find(b'A_NAME_THAT_IS_MUCH_LONGER_'); check(k > 0, 'there is such a name'); b[k - 33] = b[k - 33]; at = k - 33; b[at + 10:at + 14] = (77).to_bytes(4, 'little'); (T / 'lost.iso').write_bytes(b); g = [x for x in run('image', T / 'lost.iso', lst) if x.startswith('ABSENT')]; check(len(g) == 1 and 'a_name_that' in g[0], f'one that is not whole is absent: {g[:3]}')
with ps3.Iso(T / 'lost.iso') as d: gone = d.name_rightly(wanted); check(len(gone) == 1 and 'a_name_that' in gone[0], f'and in Linux: {gone[:3]}')
# unpacked by an older version, under cut names: put right in place, without the image and with it
def old_names(d):                                                      # as the older version left them: what the first list says
    with ps3.Iso(T / 'cut.iso') as i: have = {n: v for n, v in i.files.items()}; i.name_rightly(wanted); back = {v[0][0]: n for n, v in i.files.items() if i.bytes(n)}; return {n: back.get(v[0][0], n) for n, v in have.items()}
def spoil(d):
    for cut, n in old_names(d).items():
        if cut != n and (d / n).is_file(): (d / cut).parent.mkdir(parents=True, exist_ok=True); os.replace(d / n, d / 'x~'); os.replace(d / 'x~', d / cut)
to = T / 'out_cut'; spoil(to); s = {k.lower(): v for k, v in sums(to).items()}; check(sum(n.lower() not in s for n in names) > 100, 'the copy is spoiled'); said = run('mend', to, lst); check(sums(to).items() >= {k: v for k, v in true.items() if 'zero' not in k}.items() or {k.lower(): v for k, v in sums(to).items()} == {k.lower(): v for k, v in true.items()}, f'mended in place ({len(said)} names)'); check(run('mend', to, lst) == [], 'nothing more to mend')
spoil(to); said = run('list', to, lst); check(len(said) == 1 and ', wrong: 0 before,' in said[0] and ' 0 after the list was, named 1, again 0' in said[0] and ' 0 after the files' not in said[0], f'the list of files gets the true names too, and folders in capitals are the same folders: {said}')
to = T / 'out_pc'; spoil(to); when = {p.stat().st_mtime_ns for p in to.rglob('*') if p.is_file() and p.stat().st_size}; run('copy', T / 'pc.iso', to, lst); check({k.lower(): v for k, v in sums(to).items()} == {k.lower(): v for k, v in true.items()}, 'the image over an older copy: no file twice, all right'); check({p.stat().st_mtime_ns for p in to.rglob('*') if p.is_file() and p.stat().st_size} == when, 'and nothing was copied again')
# a file that is really not there, and one of another disc
os.remove(T / 'out_whole/PS3_GAME/USRDIR/films/l03_s002_0_a_scene.muxed.avi'); (T / 'out_whole/PS3_GAME/USRDIR/films/holiday.avi').write_bytes(bytes(lengths['PS3_GAME/USRDIR/films/l03_s002_0_a_scene.muxed.avi'])); check(run('mend', T / 'out_whole', lst) == [], 'a strange file of the same length is not taken for it')
with ps3.Folder(T / 'out_whole') as d: gone = d.name_rightly(wanted); check(gone == ['PS3_GAME/USRDIR/films/l03_s002_0_a_scene.muxed.avi'], f'Linux: it is said to be absent: {gone}')
# damaged images: a word, never a crash
good = (T / 'pc.iso').read_bytes(); lists = [i for i in range(16, len(good) // 2048) if good[i * 2048:i * 2048 + 1] == b'\x22' and good[i * 2048 + 33:i * 2048 + 34] == b'\0']; opened = 0
for k in range(150):
    b = bytearray(good if k % 3 else good[:R.randrange(len(good))])
    for _ in range(1 + k % 40):
        at = R.choice([16, 17, 18, *lists]) * 2048 + R.randrange(2048)
        if at < len(b): b[at] = R.randrange(256)
    (T / 'broken.iso').write_bytes(b); r = subprocess.run([str(exe), 'image', str(T / 'broken.iso'), str(lst)], capture_output=True); check(r.returncode in (0, 1), f'damaged image {k}: ended with {r.returncode:X}'); opened += r.returncode == 0
    try:
        with ps3.Iso(T / 'broken.iso') as d: d.name_rightly(wanted)
    except ps3.NotRight: pass
    except Exception as e: check(False, f'damaged image {k}, Linux: {e!r}')
check(10 < opened < 150, f'{opened} of 150 damaged images could still be opened')
print(f'{count} checks of the names, {fails} failures'); sys.exit(bool(fails))
