"""The draw distance (runtime/src/distance.cpp, distance.h), without the game, about half a minute: python tests/distance/run.py [--mutate]
A made-up game, lists recorded in the real one (lists.bin.z), and whether the option is connected: its name in the menu, in the settings and in connect.cpp, and the call in main.cpp.
--mutate plants the mistakes below one at a time in a copy; every one has to be noticed. TMX_ROOT, TMX_SRC, TMX_TEST_OUT: another project, source, output."""
import os, re, shutil, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; R = Path(os.environ.get('TMX_ROOT', T.parents[1])); os.chdir(R); SRC = Path(os.environ.get('TMX_SRC', 'runtime/src')); O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/distance'))
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; FLAGS = '-nologo -std:c++20 -O1 -EHsc -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -Ithird_party -w'.split()
WIRES = {'options.cpp': Path('launcher/src/options.cpp'), 'connect.cpp': Path('launcher/overlay/connect.cpp'), 'settings.cpp': SRC / 'settings.cpp', 'main.cpp': SRC / 'main.cpp', 'menu_texts.cpp': SRC / 'menu_texts.cpp'}
def wires(text):                                                       # what is wrong with the connections, from the source as it is
    bad = []; bare = {k: '\n'.join(l for l in v.splitlines() if not l.lstrip().startswith('//')) for k, v in text.items()}
    row = re.search(r'^\s*\{ "draw_distance", "Graphics", "Draw distance", "([^"]+)", "(\w+)", "(\w+)", "(\w+)", \w+, live, \{(.*)\} \},$', bare['options.cpp'], re.M); s = re.search(r'\{ "(\w+)", "(\w+)", "TMX_DRAW_DISTANCE", "(\w+)", "([^"]+)"', bare['settings.cpp']); c = re.search(r'part == "(\w+)" && name == "(\w+)" && !distance_set\(v\)', bare['connect.cpp'])
    if not row: bad.append('no row in the menu, or it does not count at once')
    if not s: bad.append('no line in the settings')
    if not c: bad.append('the menu does not call distance_set')
    if row and s and c:
        if not row.groups()[1:3] == s.groups()[:2] == c.groups(): bad.append(f'three names: menu {row.groups()[1:3]}, settings {s.groups()[:2]}, connection {c.groups()}')
        values = re.findall(r'\{ "[^"]*", "(\w+)", "[^"]*" \}', row[5]); known = re.search(r'One of: ([\w, ]+)', s[4])
        if row[4] != s[3] or row[4] != '100' or values[:1] != ['100']: bad.append('the default is not the original')
        if not known or known[1].split(', ') != values: bad.append(f'menu {values}, settings {known and known[1]}')
        for t in [row[1], 'Draw distance'] + [x for x in re.findall(r'\{ "[^"]*", "\w+", "([^"]*)" \}', row[5])]:
            if f'{{ "{t}", "' not in bare['menu_texts.cpp']: bad.append(f'no French and Spanish for: {t}')
    if 'v == "maximum" || v == "300"' not in bare['settings.cpp']: bad.append('an older file with 300 would be refused')
    a, b = bare['main.cpp'].rfind(' settings_load('), bare['main.cpp'].rfind('    distance_start();')
    if b < 0 or a > b: bad.append('main.cpp does not start it after the settings')
    return bad
MUTANTS = [('distance.cpp', a, b) for a, b in [
    (' || !right(m)', ''), ('w >> 26 != p.kind || ', ''), (' || (w & 0xFFFF) != (p.low & 0xFFFF)', ''), ('{ AT(0x3BC57C), 14, kState }, ', ''), ('{ AT(0x3C06CC), 48, kScale }, ', ''), ('s / (k * k)', 's / k'), ('s / (k * k)', 's'), (' * 1.0001f) / d', ' * 1.0001f)'), ('from * from * 1.0001f', '0.f'), ('before_[I](c, m); st32(m + kScale, old); }', 'before_[I](c, m); }'), ('before_[I](c, m); st32(m + kScale, old); }', 'before_[0](c, m); st32(m + kScale, old); }'),
    ('if (q < 1 || inside) return look_nearer();', 'if (q < 1 || inside) return before_[I](c, m);'), ('if (s < from * from || !(d > 0)) return before_[I](c, m);', ''), ('q < 1 || inside', 'q < 1'), ('st32(m + kRoom, std::min(room, n + left)); ', ''), ('st32(m + kRoom, room); inside = false;', 'inside = false;'), ('st32(m + kRoom, room); inside = false;', 'st32(m + kRoom, room);'), ('inside = true; ', ''), ('walk(c, m, waited); ', ''), ('if (left <= 0) { reach.cut |= mine; if', 'if (false) { reach.cut |= mine; if'),
    ('if (n <= waited) return;', 'if (!n) return;'), ('memcpy(m + kState, e, 32);', ''), ('st32(e, at + 4 * on);', 'st32(e, at);'), ('st32(m + kWaiting, n + on);', 'st32(m + kWaiting, n);'), ('st32(e + 4, more);', ''), ('m + place + 48 + i', 'm + kFrames + 48 + i'), (' - lf(m + kEye + i)', ''), ('float s = d * lf(m + kScale)', 'float s = d'), ('    if (k > 1) take_over();\n    if (asked', '    take_over();\n    if (asked'), ('if (!taken) { taken = true;', '{'), ('i < 4; i++) { Fn*& e', 'i < 3; i++) { Fn*& e'),
    ('if (*end || ', 'if ('), ('!(k >= 1 && ', '!('), (' && k <= distance::kMost', ''), ('/ 100; if', '/ 10; if'), ('!distance_set(!strcmp(s, "maximum") || !strcmp(s, "300") ? "200" : s)', 'false'), ('"200" : s', '"300" : s'), (' || !strcmp(s, "300")', ''), ('picture - w.picture < 2', 'false'), ('w.node == node && w.who == who && picture - w.picture < 2', 'true'), ('w = { node, who, picture }; ', ''), ('(int)ld32(m + kRoom), left', '4096, left'), ('reach.left(room, (u32)ld32(m + kMemory + 16) / (float)std::max<u32>((u32)ld32(m + kMemory + 8), 1))', 'reach.left(room, 0)'), ('if (picture != number) reach.picture', 'if (false) reach.picture'), ('number = picture; ', ''), ('open_ = list; ', ''), ('reach.close(things(open_))', 'reach.close(0)'), ('reach.extra(more);', ''), ('reach.want(q);', ''), ('jump = true;', ''), ('i < 3 ? 60 : 0.3f', '0.3f'), ('i < 3 ? 60 : 0.3f', '60'), ('w[i] = x; } return', '} return'),
]] + [('distance.h', a, b) for a, b in [
    ('kOriginals = 3100', 'kOriginals = 1500'), ('jump || list >= many', 'list >= many'), ('jump || list >= many', 'true'), (' + 120 + (int)(4500 * step)', ''), ('4500 * step', '20000 * step'), ('(int)(together * 1.1f)', '0'), ('plain += before[l] = lists[l].plain;', 'plain += lists[l].plain;'), ('plain += before[l] = lists[l].plain;', 'before[l] = lists[l].plain;'), ('kOriginalsAll = 10000', 'kOriginalsAll = 2000'), (' - at->kept - at->extras, room', ' - at->kept, room'), (', room_for_all() - all', ', 99999'), ('memory > 0.8f ? 0 : ', ''), ('(int)originals + 100', '0'), ('at->extras) none = 2', 'at->extras) none = 0'), ('kPicture) none = 2', 'kPicture) none = 0'), (' else weight += (4 - weight) * t;', ''), ('none ? kList : ', ''), ('if (none) none--;', ''), ('at->extras += things; ', ''), ('all += things; ', ''), ('at->drawn++;', ''), ('at->plain = things - at->extras', 'at->plain = things'), ('if (lists[i].id == id)', 'if (i == 0)'), ('k = std::min(k, asked);', ''), ('best = asked,', 'best = kMost,'),
    ('std::min(k * (1 + t * (soon ? 1.f : 0.1f)), best)', 'best'), ('soon ? 1.f : 0.1f', '1.f'), ('if (rising) k =', 'if (false) k ='), ('full = 0.8f', 'full = 9.f'), ('full = 0.8f', 'full = 0.3f'), ('fit(asked, 0.92f)', 'fit(asked, 9.f)'), ('fit(asked, 0.92f)', 'fit(asked, 0.3f)'), ('std::clamp(t, 0.f, 0.1f)', 't'), ('best < std::min(k * 1.15f, asked)', 'false'), ('used = all = 0; at', 'all = 0; at'), ('used = all = 0; at', 'used = 0; at'), ('cut = false;\n', '\n'), ('* kSteps / 2)', '* kSteps)'),
]]
LINES = [('connect.cpp', 'name == "draw_distance"', 'name == "drawdistance"'), ('main.cpp', '    distance_start();\n', ''), ('main.cpp', '    distance_start();\n', '    // distance_start();\n'), ('settings.cpp', '"picture", "draw_distance"', '"picture", "drawdistance"'), ('options.cpp', '"picture", "draw_distance", "100"', '"picture", "draw_distance", "150"'), ('options.cpp', '{ "200%", "200"', '{ "200%", "201"'), ('settings.cpp', 'v == "maximum" || v == "300"', 'v == "maximum"'), ('connect.cpp', '!distance_set(v)', '!v.empty()'), ('menu_texts.cpp', '{ "Draw distance", ', '{ "Draw distances", ')]
def lists():
    out = O / 'lists.bin'; new = zlib.decompress((T / 'lists.bin.z').read_bytes()); O.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_bytes() != new: out.write_bytes(new)
    return str(out.resolve())
def one(out, src, real):
    out.mkdir(parents=True, exist_ok=True); r = subprocess.run([CL, *FLAGS, f'-I{src}', f'-I{SRC}', str(T / 'distance_test.cpp'), str(src / 'distance.cpp'), f'-Fo{out}/', f'-Fe{out}/distance_test.exe', '-link', 'user32.lib'], capture_output=True, text=True)
    if r.returncode: return None, r.stdout + r.stderr
    said = ''; wrong = False; exe = str((out / 'distance_test.exe').resolve())
    for x in ([real], *(['version', str(k)] for k in range(26))):
        try: a = subprocess.run([exe, *x], capture_output=True, text=True, timeout=240)
        except subprocess.TimeoutExpired: return True, said + 'no end'
        said += a.stdout; wrong |= a.returncode != 0
        if wrong and out != O: break
    return wrong, said
def mutant(i, real):
    f, a, b = MUTANTS[i]; d = O / f'm{i}'; s = d / 'src'; s.mkdir(parents=True, exist_ok=True)
    for x in ('distance.cpp', 'distance.h'): shutil.copy2(SRC / x, s / x)
    t = (s / f).read_text(encoding='utf8')
    if t.count(a) != 1: return i, f'the place is there {t.count(a)} times: {a}'
    (s / f).write_text(t.replace(a, b), encoding='utf8'); r, text = one(d, s, real); return i, 'noticed' if r else f'does not compile\n{text[:600]}' if r is None else f'NOT NOTICED: {a} -> {b}'
if __name__ == '__main__':
    real = lists(); r, text = one(O, SRC, real); print(re.sub(r'(version \d+: right\n)+', '26 wrong versions: right\n', text).strip()[:6000]); source = {k: p.read_text(encoding='utf8').replace('\r\n', '\n') for k, p in WIRES.items()}; w = wires(source); print('connected: ' + ('WRONG: ' + '; '.join(w) if w else 'right'))
    if r is not False or w: sys.exit(1)
    if '--mutate' in sys.argv:
        n = 0
        for f, a, b in LINES:
            assert source[f].count(a) == 1, (f, a, source[f].count(a)); ok = bool(wires({**source, f: source[f].replace(a, b)})); n += ok
            if not ok: print(f'NOT NOTICED: {f}: {a} -> {b}')
        with ThreadPoolExecutor(2) as ex: all_ = list(ex.map(lambda i: mutant(i, real), range(len(MUTANTS))))
        for i, t in all_:
            if t != 'noticed': print(i, t)
        n += sum(t == 'noticed' for _, t in all_); total = len(all_) + len(LINES); print(f'{n} of {total} planted mistakes noticed'); sys.exit(n != total)
