"""The player's half of the program (launcher/code/module.cpp) starts, tried without the game: python launcher/tests/module_test.py [RELEASE_FOLDER] [--mutate]
Compiled and linked exactly as the setup does it on the player's PC (tools/code/split/prepare.txt), with the parts of the game: those of the release, or of the game.txt in this folder, and then those of a made-up game of two programs,
one library and two native loops (tests/game_file/good.txt); module_stubs.cpp stands in place of the translated code; then a new process, in which nothing is set yet,
loads the DLL and makes the first call as the runtime does (parts.cpp). With a release folder its own compiler, headers and files are used, as tools/make_release.ps1 does at its end; else those of the project.
Why: on 22 December 2026 the packed game crashed at every start, because the first line of tmx_game_code had become a call of memcpy before the runtime's memcpy was known. tmx.exe has no such half and ran.
--mutate plants that mistake and others; every one has to be noticed. About 2 s, processor only."""
import json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent
def where_llvm(): sys.path.insert(0, str(H.parents[1] / 'tools')); import where; return where.LLVM_RELEASE
if sys.argv[1:2] == ['--call']:                                       # the new process: python takes the runtime's place
    import ctypes as C
    d = C.CDLL(sys.argv[2]); c = C.CDLL('ucrtbase'); p = lambda n: C.cast(getattr(c, n), C.c_void_p).value; ask = C.CFUNCTYPE(C.c_char_p, C.c_char_p)(lambda n: b'yes' if n == b'TMX_MODULE_TEST' or n == b'TMX_MODULE_LOOPS' and more[0] else None); more = [False]; want = json.loads(sys.argv[4]); states = (C.c_uint64 * 64)(); code = (C.c_void_p * 2)()
    never = C.CFUNCTYPE(None)(lambda: print('a function of the runtime was called that nothing needs yet', flush=True)); named = (C.c_void_p * 7)(C.cast(ask, C.c_void_p).value, *map(p, ('memset', 'memcpy', 'memmove', 'memcmp', 'exp2f', 'log2f')))
    size = d.side_size(); side = (C.c_uint64 * (size // 8))(); d.side_fill(side, named, never, code, states); f = d.tmx_game_code; f.restype = C.c_void_p; f.argtypes = [C.c_void_p, C.c_uint32]; version = int(sys.argv[3])
    if f(side, version - 1): sys.exit('another version was not refused')
    more[0] = True; d.side_fill(side, named, never, code, states); more[0] = False
    if f(side, version): sys.exit('a runtime with other native loops was not refused')
    d.side_fill(side, named, never, code, states)
    r = f(side, version)                                              # an access violation here ends the process with what Windows says
    if not r: sys.exit('the right version was refused')
    w = C.cast(r, C.POINTER(C.c_uint32)); q = C.cast(r, C.POINTER(C.c_uint64))
    if w[0] != version or not all(w[1:4]): sys.exit(f'wrong sizes: {w[0:4]}')
    if w[6:8] != [len(want['parts']), want['programs']]: sys.exit(f'{w[6]} parts, {w[7]} programs')
    p = C.cast(q[2], C.POINTER(C.c_uint64)); v = C.cast(q[2], C.POINTER(C.c_uint32))
    for i, (name, first) in enumerate(want['parts']):                 # struct Part: a pointer, four numbers, a pointer, two numbers, the name
        at = 0x10000 if not i else 0x2000000 + 0x40000 * (i - 1); k = i * 6
        if not p[k] or v[2 * k + 2:2 * k + 6] != [2, at, at + 8, at] or not p[k + 3] or v[2 * k + 8:2 * k + 10] != [1, first] or C.cast(p[k + 5], C.c_char_p).value.decode() != name: sys.exit(f'the tables of part {i} are wrong')
    if bool(q[5]) != (want['programs'] > 1): sys.exit('the numbers of SPU programs of each program')
    spu = C.cast(q[4], C.POINTER(C.c_uint64)); name = C.cast(C.cast(spu[0], C.POINTER(C.c_uint64))[0], C.c_char_p).value if spu[0] else None
    if name != b'two': sys.exit(f'the list of SPU programs was not filled, or not with what the runtime said: {name}')
    d.inside.argtypes = [C.c_void_p, C.c_void_p]; x = d.inside(code, states); sys.exit(f'check {x} of inside() in module_stubs.cpp failed' if x else 0)
MISTAKES = [('if (!take_shared()) return nullptr;', 'take_shared();', 'another number of native loops is taken'), ('if (k >= r.loop_count) return false; name = (decltype(name))r.loops[k++];', 'if (k++ >= r.loop_count) return false;', 'the native loops are not taken over'), ('all.part, all.count, all.programs', 'all.part, all.count, all.count', 'libraries count as programs'), ('tmx_memcpy = from->memcpy; __asm__ volatile("" ::: "memory"); r = *from;', 'r = *from;', 'the old line: copied before memcpy is known'), ('__asm__ volatile("" ::: "memory"); r = *from;', 'fill_variables(); r = *from;', 'variables filled before the functions are known'),
    (' fill_variables();\n', '\n', 'variables never filled'), ('tmx_memmove = r.memmove;', '', 'memmove left out'), ('tmx_memset = r.memset;', '', 'memset left out'), ('code_states = r.states;', '', 'the switches left out'), ('if (version != kSplitVersion) return nullptr;', '', 'any version is taken')]
def build(where, made, change=None):
    """-> the DLL, or what went wrong"""
    split = R / 'bin/tools/code/split' if R else P / 'launcher/code'; llvm = R / 'bin/tools/llvm' if R else where_llvm(); inc = R / 'bin/tools/code/include' if R else P / 'runtime/include'
    lines = [[x.strip() for x in l.split('|')] for l in (made / 'prepare.txt').read_text(encoding='utf8').splitlines() if l and l[0] != ';']; own = next(l[2] for l in lines if l[0] == 'code' and l[1].endswith('split/module.cpp')); text = (split / 'module.cpp').read_text(encoding='utf8')
    if change:
        if text.count(change[0]) != 1: return f'NOT PLANTED: the text is there {text.count(change[0])} times'
        text = text.replace(*change)
    (where / 'module.cpp').write_text(text, encoding='utf8'); shutil.copy2(H / 'module_stubs.cpp', where); [shutil.copy2(split / f, where) for f in ('parts.h', 'parts_all.h')]; [shutil.copy2(made / f, where) for f in ('parts.inc', 'spu_natives.inc')]
    flags = [x.replace('tools/code/split', str(split)).replace('tools/code/include', str(inc)).replace('{llvm}', str(llvm)) for x in f'{next(l[1] for l in lines if l[0] == "flags")} {own}'.split()]
    for n in ('module', 'module_stubs'):
        r = subprocess.run([str(llvm / 'bin/clang-cl.exe'), *flags, '-c', f'{n}.cpp', f'-Fo{n}.obj'], cwd=where, capture_output=True, text=True, errors='replace')
        if r.returncode: return f'{n}.cpp: ' + (r.stdout + r.stderr)[:1500]
    r = subprocess.run([str(llvm / 'bin/lld-link.exe'), *next(l[1] for l in lines if l[0] == 'link').split(), '-out:t.dll', 'module.obj', 'module_stubs.obj'], cwd=where, capture_output=True, text=True, errors='replace'); return 'link: ' + (r.stdout + r.stderr)[:1500] if r.returncode else where / 't.dll'
def one(change=None, made=None):
    made = made or games[0]; text = (made / 'parts.inc').read_text('utf8'); parts = [(m[1], int(m[2] or 0)) for m in re.finditer(r'(?m)^(?:PROGRAM|LIBRARY)\([\w:]+, "(\w+)"(?:, (\d+))?\)', text)]; want = json.dumps(dict(parts=parts, programs=int(re.search(r'TMX_PROGRAMS (\d+)', text)[1])))
    with tempfile.TemporaryDirectory(prefix='tmx_module_') as t:
        d = build(Path(t), made, change)
        if isinstance(d, str): return d
        v = re.search(r'kSplitVersion = (\d+)', (Path(t) / 'parts.h').read_text(encoding='utf8'))[1]; r = subprocess.run([sys.executable, '-X', 'utf8', __file__, '--call', str(d), v, want], capture_output=True, text=True, errors='replace', timeout=60); return '' if r.returncode == 0 else ((r.stdout + r.stderr).strip().splitlines() or [''])[-1] or f'ended with {r.returncode & 0xFFFFFFFF:X}'
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--mutate']; R = Path(a[0]).resolve() if a else None; P = H.parents[1]; games = []; keep = tempfile.TemporaryDirectory(prefix='tmx_module_made_')
    if R: games = [R / 'bin/tools/code/split']
    else:
        sys.path.insert(0, str(P / 'tools')); import game_file, where
        if (where.GAME / 'game.txt').exists() and where.GAME != P: game_file.make(where.GAME, Path(keep.name) / 'own'); games.append(Path(keep.name) / 'own')
        two = Path(keep.name) / 'two'; two.mkdir(); (two / 'game.txt').write_text((P / 'tests/game_file/good.txt').read_text('utf8').replace('not_in_picture', 'natives = natives.txt\nnot_in_picture'), 'utf8'); [(two / n).write_text('') for n in ('hooks_sea.txt', 'patches_sea.txt', 'states_sea.inc')]; (two / 'natives.txt').write_text(f'a.bin {"0" * 40} 10 spu_one changes 5 reads 6\na.bin {"0" * 40} 20 spu_two changes 7 8 reads\n'); game_file.make(two, two / 'made'); games.append(two / 'made')
    for g in games:
        if e := one(made=g): sys.exit(f'the player\'s half of the program does NOT start ({g.name}): {e}')
    print(f'the player\'s half of the program starts: {len(games)} games')
    if '--mutate' in sys.argv:
        bad = 0
        for *change, what in MISTAKES: e = one(change); ok = e and not e.startswith(('NOT PLANTED', 'module', 'link')); bad += not ok; print('noticed    ' if ok else 'NOT NOTICED', what, '|', e[:160])
        print(f'{len(MISTAKES) - bad} of {len(MISTAKES)} planted mistakes noticed'); sys.exit(bad != 0)
