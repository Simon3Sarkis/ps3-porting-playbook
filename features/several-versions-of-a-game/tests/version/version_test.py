"""The lists for the other versions of the game beside those for 1.06:  python tests/version/version_test.py V106.elf 1.00=V100.elf 1.01=.. (any of them)
Fast, and without the matcher: does patches_NNN.txt have every line of patches.txt, with the same rule, for an instruction of the same kind, and does its column of places.h fit it? So a line that was added to one list only is noticed. Whether the places are the right ones is
what tools/version/make.py --check says. Every address of 1.06 that stands in the runtime without AT(..) is found too: in another version another thing lies there, and nothing would say so. At the end planted mistakes: each has to be noticed."""
import json, re, struct, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]
class Elf:
    def __init__(s, path):
        s.b = Path(path).read_bytes(); at, = struct.unpack_from('>Q', s.b, 32); n, = struct.unpack_from('>H', s.b, 56); s.seg = [struct.unpack_from('>IIQQQQQQ', s.b, at + 56 * i) for i in range(n)]; s.entry, = struct.unpack_from('>Q', s.b, 24)
    def word(s, a): return next((struct.unpack_from('>I', s.b, o + a - v)[0] for t, _, o, v, _, f, _, _ in s.seg if t == 1 and v <= a and a + 4 <= v + f), None)
def lines(text): return { int(x[6] or x[1], 16): (int(x[1], 16), int(x[2], 16), x[3], x[4]) for x in re.finditer(r'^([0-9A-F]{4,8}) +([0-9A-F]{8}) +(\S+) +(\w+)( =([0-9A-F]{8}))?', text, re.M) }
def kind(w): op = w >> 26; return op, w >> 1 & (0x3FF if op == 31 else 0x1F) if op in (31, 59, 63) else 0
def register(w): op = w >> 26; return w >> 16 & 31 if op in (20, 21, 23, 24, 25, 26, 27, 28, 29) else w >> 21 & 31
def column(places, k): return [(int(x, 16), int(y.split(',')[k], 16)) for x, y in re.findall(r'\{ 0x([0-9A-F]+), \{ ([^}]+) \} \}', places.split('kPlaceCount')[0])]
def check(new, old, p106, p100, places, hooks, k):                       # -> what is wrong
    bad = []; a, b = lines(p106), lines(p100); none = {int(x, 16) for x in re.findall(r'^; ([0-9A-F]{8}) has no place', p100, re.M)}; at = column(places, k); place = dict(at)
    bad += [f'{x:X} is not in patches_100.txt' for x in a.keys() - b.keys() - none] + [f'{x:X} is only in patches_100.txt' for x in b.keys() - a.keys()] + [f'{x:X} has a place and is said to have none' for x in none & b.keys()]
    if len({y[0] for y in b.values()}) != len(b): bad.append('one place for two lines')
    for x in a.keys() & b.keys():
        (_, o, r, g), (y, w, s, h) = a[x], b[x]
        if new.word(x) != o or old.word(y) != w: bad.append(f'{x:X}: the old word is not there')
        if kind(o) != kind(w): bad.append(f'{x:X} and {y:X}: other instructions')
        same = r == s or r[0] in '*^~/#' and r[:2] == s[:2] and register(o) == int(r[2:]) and register(w) == int(s[2:])
        if g != h or not same: bad.append(f'{x:X}: {r} {g} in one list, {s} {h} in the other')
        if r in ('first', 'instead') and place.get(x) != y: bad.append(f'{x:X}: places.h says another place than patches_100.txt')
    h = { int(y, 16): int(x, 16) for x, y in re.findall(r'^([0-9A-F]{8}) hook =([0-9A-F]{8})', p100, re.M) }
    if set(h) != hooks: bad.append('hooks.h has other functions: ' + ' '.join(f'{x:X}' for x in set(h) ^ hooks))
    bad += [f'hook {x:X}: places.h says another place' for x, y in h.items() if place.get(x) != y]
    if [x for x, _ in at] != sorted(place): bad.append('places.h is not in order')
    bad += [f'{x:X} -> {y:X}: other instructions' for x, y in at if x < 0xC7AEBC and y and x not in none and kind(new.word(x)) != kind(old.word(y))]
    return bad
def bare(sources):                                                     # -> addresses of 1.06 that are used as they stand
    out = []; no = { int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]+)', re.search(r'NOT = (\{.*?\})', (R / 'tools/version/find.py').read_text('utf8'), re.S)[1]) }      # colours, sizes
    for name, text in sources.items():
        if name == 'effects_geometry.cpp': continue                    # works in local store only: its numbers are places there and words for the graphics chip
        for n, l in enumerate(text.splitlines(), 1):
            c = l.split('//')[0]
            if name == 'places.cpp' or 'Hook all_hooks[] =' in c or '#define PAUSE_HOOKS' in c: continue      # the lists themselves: what stands there goes through place_of()
            out += [f'{name} line {n}: {x[0]} without AT(..)' for x in re.finditer(r'(?<![\w#])0x([0-9A-Fa-f]{5,8})[uUlL]{0,3}\b', c) if 0x10200 <= int(x[1], 16) < 0x1AF1E30 and int(x[1], 16) not in no and not re.search(r'(\bAT\(|\bWORD\(|\bcase |\bat == )$', c[:x.start()])]      # case, at ==: the name of a place that the generated code gives
    return out
if __name__ == '__main__':
    given = dict(x.split('=', 1) for x in sys.argv[2:]); wrong = 0
    if len(sys.argv) < 3: sys.exit(__doc__)
    def say(ok, what): global wrong; wrong += not ok; print('ok  ' if ok else 'BAD ', what)
    new = Elf(sys.argv[1]); rd = lambda f: (R / f).read_text('utf8'); places = rd('runtime/src/places.h'); p106 = rd('tools/ppu/patches.txt'); hooks = {int(x, 16) for x in re.findall(r'0x00([0-9A-F]{6})\b', rd('tools/ppu/hooks.h'))}; V = [(v, f) for v, f in re.findall(r'\{ 0x[0-9A-F]+, "([\d.]+)", "(v\d+)"', places) if v != '1.06']; entry = {v: int(e, 16) for e, v in re.findall(r'\{ 0x([0-9A-F]+), "([\d.]+)", "v\d+"', places)}
    with tempfile.TemporaryDirectory() as t:
        def spu(name, elf): r = subprocess.run([sys.executable, '-I', '-X', 'utf8', str(R / 'tools/scan/spu_programs.py'), str(Path(elf).resolve()), f'{t}/{name}'], capture_output=True, text=True); return r.stderr if r.returncode else {f.name: json.loads(f.read_text())['programs'] if f.suffix == '.json' else f.read_bytes() for f in Path(t, name).glob('*')}
        mine = spu('own', sys.argv[1]); say(len(mine) == 43 and new.entry == entry['1.06'], f'1.06: {len(mine) - 1} programs of the SPUs')
        for k, (v, folder) in enumerate(V):
            if v not in given: print('--  ', v, 'was not given'); continue
            old = Elf(given[v]); text = rd(f'tools/ppu/patches_{folder[1:]}.txt'); bad = check(new, old, p106, text, places, hooks, k); say(not bad, f'{v}: {len(lines(text))} of {len(lines(p106))} lines, {len(hooks)} hooks, {len(column(places, k))} places' + ''.join('\n     ' + x for x in bad[:20])); say(old.entry == entry[v], f'{v}: that program')
            words = [(int(a, 16), [int(x, 16) for x in b.split(',')]) for a, b in re.findall(r'\{ 0x([0-9A-F]+), \{ ([^}]+) \} \}', re.search(r'kWords\[\] = \{(.*)\};', places)[1])]; place = dict(column(places, k)); bad = [f'{a:X}' for a, w in words if new.word(a) != w[0] or old.word(place.get(a, 0)) != w[k + 1]]; say(not bad and len(words) > 8, f'{v}: {len(words)} words by which the runtime knows its places ' + ' '.join(bad))
            up = int(re.search(r'"%s", "%s", 0x([0-9A-F]+)' % (re.escape(v), folder), places)[1], 16); x = spu(v, given[v]); say(x == mine and all(new.word(q['va'] + o) == old.word(q['va'] - up + o) for q in mine['index.json'] for o in range(0, 256, 4)), f'{v}: the same programs of the SPUs, {up:X} lower' + (x if isinstance(x, str) else ''))
    src = {f.name: f.read_text('utf8') for f in sorted((R / 'runtime/src').iterdir()) if f.suffix in ('.cpp', '.h') and not f.name.endswith('_shaders.h') and f.name not in ('places.h', 'effects_sound.cpp')}; bad = bare(src); say(not bad, f'{len(src)} files of the runtime: every address of the game is a name' + ''.join('\n     ' + x for x in bad[:20]))
    v = '1.00' if '1.00' in given else next(iter(given)); k = [x for x, _ in V].index(v); old = Elf(given[v]); T = [p106, rd(f'tools/ppu/patches_{v.replace(".", "")}.txt'), places]
    def plant(what, i, find, put):
        t = list(T); n = len(re.findall(find, t[i], re.M)); t[i] = re.sub(find, put, t[i], count=1, flags=re.M); say(n and t[i] != T[i] and check(new, old, *t, hooks, k), 'noticed: ' + what)
    first = lambda add: (lambda x: x[1] + ', '.join('0x%X' % (int(y, 16) + (add if n == k else 0)) for n, y in enumerate(x[2].split(','))) + x[3])
    plant('a line only in patches.txt', 0, r'\Z', '\n10200 %08X tick FPS ; planted\n' % new.word(0x10200)); plant('a line lost in patches_100.txt', 1, r'^[0-9A-F]{8} [0-9A-F]{8} tick .*\n', ''); plant('another rule', 1, r'^([0-9A-F]{8} [0-9A-F]{8}) tick ', r'\1 step '); plant('another group', 1, r' FPS =', ' FIX =')
    plant('the rule for another register', 1, r' ([~^*])f(\d+) ', lambda x: f' {x[1]}f{(int(x[2]) + 1) % 32} '); plant('the place one instruction further', 1, r'^([0-9A-F]{8})(?= [0-9A-F]{8} )', lambda x: '%08X' % (int(x[1], 16) + 4)); plant('a hook lost', 1, r'^[0-9A-F]{8} hook .*\n', '')
    plant('a place of a function in places.h', 2, r'(\{ 0x680C60, \{ )([^}]+)( \} \})', first(4)); plant('a place of a rule in places.h', 2, r'(\{ 0x8A104, \{ )([^}]+)( \} \})', first(12))
    for f, find, put in [(f, *x) for f, x in (('sync.cpp', ('AT(0xA3D4C0)', '0xA3D4C0u')), ('rate.cpp', ('m + AT(0x17DFD70)', 'm + 0x17DFD70')), ('sync.cpp', ('namespace tmx::rt {', 'namespace tmx::rt { static u32 planted(u8* m) { return (u32)ld32(m + 0x12BB0F0ull); }'))) if f in src]:
        n = src[f].count(find); say(n and bare(src | {f: src[f].replace(find, put, 1)}), f'noticed: {put[-40:]} in {f}')
    print('all right' if not wrong else f'{wrong} BAD'); sys.exit(wrong != 0)
