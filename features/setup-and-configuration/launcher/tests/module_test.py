"""The player's half of the program (launcher/code/module.cpp) starts, tried without the game: python launcher/tests/module_test.py [RELEASE_FOLDER] [--mutate]
Compiled and linked exactly as the setup does it on the player's PC (tools/code/split/prepare.txt), with module_stubs.cpp in place of the translated code; then a new process, in which nothing is set yet,
loads the DLL and makes the first call as the runtime does (parts.cpp). With a release folder its own compiler, headers and files are used, as tools/make_release.ps1 does at its end; else those of the project.
Why: on 22 December 2026 the packed game crashed at every start, because the first line of tmx_game_code had become a call of memcpy before the runtime's memcpy was known. tmx.exe has no such half and ran.
--mutate plants that mistake and others; every one has to be noticed. About 2 s, processor only."""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent
if sys.argv[1:2] == ['--call']:                                       # the new process: python takes the runtime's place
    import ctypes as C
    d = C.CDLL(sys.argv[2]); c = C.CDLL('ucrtbase'); p = lambda n: C.cast(getattr(c, n), C.c_void_p).value; ask = C.CFUNCTYPE(C.c_char_p, C.c_char_p)(lambda n: b'yes' if n == b'TMX_MODULE_TEST' else None); states = (C.c_uint64 * 64)(); code = (C.c_void_p * 2)()
    never = C.CFUNCTYPE(None)(lambda: print('a function of the runtime was called that nothing needs yet', flush=True)); named = (C.c_void_p * 7)(C.cast(ask, C.c_void_p).value, *map(p, ('memset', 'memcpy', 'memmove', 'memcmp', 'exp2f', 'log2f')))
    size = d.side_size(); side = (C.c_uint64 * (size // 8))(); d.side_fill(side, named, never, code, states); f = d.tmx_game_code; f.restype = C.c_void_p; f.argtypes = [C.c_void_p, C.c_uint32]; version = int(sys.argv[3])
    if f(side, version - 1): sys.exit('another version was not refused')
    r = f(side, version)                                              # an access violation here ends the process with what Windows says
    if not r: sys.exit('the right version was refused')
    w = C.cast(r, C.POINTER(C.c_uint32)); q = C.cast(r, C.POINTER(C.c_uint64))
    if w[0] != version or not all(w[1:4]): sys.exit(f'wrong sizes: {w[0:4]}')
    for i, at in enumerate((0x10000, 0x2000000, 0x2040000)):          # struct Part: a pointer, four numbers, a pointer, a number
        k = 2 + i * 5
        if not q[k] or w[2 * k + 2:2 * k + 6] != [2, at, at + 8, at] or not q[k + 3] or w[2 * k + 8] != 1: sys.exit(f'the tables of part {i} are wrong')
    spu = C.cast(q[17], C.POINTER(C.c_uint64)); name = C.cast(C.cast(spu[0], C.POINTER(C.c_uint64))[0], C.c_char_p).value if spu[0] else None
    if name != b'two': sys.exit(f'the list of SPU programs was not filled, or not with what the runtime said: {name}')
    d.inside.argtypes = [C.c_void_p, C.c_void_p]; x = d.inside(code, states); sys.exit(f'check {x} of inside() in module_stubs.cpp failed' if x else 0)
MISTAKES = [('tmx_memcpy = from->memcpy; __asm__ volatile("" ::: "memory"); r = *from;', 'r = *from;', 'the old line: copied before memcpy is known'), ('__asm__ volatile("" ::: "memory"); r = *from;', 'fill_variables(); r = *from;', 'variables filled before the functions are known'),
    (' fill_variables();\n', '\n', 'variables never filled'), ('tmx_memmove = r.memmove;', '', 'memmove left out'), ('tmx_memset = r.memset;', '', 'memset left out'), ('code_states = r.states;', '', 'the switches left out'), ('spu_functions(r.functions);', '', 'the native functions left out'), ('if (version != kSplitVersion) return nullptr;', '', 'any version is taken')]
def build(where, change=None):
    """-> the DLL, or what went wrong"""
    split = R / 'bin/tools/code/split' if R else P / 'launcher/code'; llvm = R / 'bin/tools/llvm' if R else Path(os.environ.get('TMX_LLVM', r'C:\Program Files\LLVM')); inc = R / 'bin/tools/code/include' if R else P / 'runtime/include'
    lines = [[x.strip() for x in l.split('|')] for l in (split / 'prepare.txt').read_text(encoding='utf8').splitlines() if l and l[0] != ';']; own = next(l[2] for l in lines if l[0] == 'code' and l[1].endswith('split/module.cpp')); text = (split / 'module.cpp').read_text(encoding='utf8')
    if change:
        if text.count(change[0]) != 1: return f'NOT PLANTED: the text is there {text.count(change[0])} times'
        text = text.replace(*change)
    (where / 'module.cpp').write_text(text, encoding='utf8'); shutil.copy2(H / 'module_stubs.cpp', where); shutil.copy2(split / 'parts.h', where)
    flags = [x.replace('tools/code/split', str(split)).replace('tools/code/include', str(inc)).replace('{llvm}', str(llvm)) for x in f'{next(l[1] for l in lines if l[0] == "flags")} {own}'.split()]
    for n in ('module', 'module_stubs'):
        r = subprocess.run([str(llvm / 'bin/clang-cl.exe'), *flags, '-c', f'{n}.cpp', f'-Fo{n}.obj'], cwd=where, capture_output=True, text=True, errors='replace')
        if r.returncode: return f'{n}.cpp: ' + (r.stdout + r.stderr)[:1500]
    r = subprocess.run([str(llvm / 'bin/lld-link.exe'), *next(l[1] for l in lines if l[0] == 'link').split(), '-out:t.dll', 'module.obj', 'module_stubs.obj'], cwd=where, capture_output=True, text=True, errors='replace'); return 'link: ' + (r.stdout + r.stderr)[:1500] if r.returncode else where / 't.dll'
def one(change=None):
    with tempfile.TemporaryDirectory(prefix='tmx_module_') as t:
        d = build(Path(t), change)
        if isinstance(d, str): return d
        v = re.search(r'kSplitVersion = (\d+)', (Path(t) / 'parts.h').read_text(encoding='utf8'))[1]; r = subprocess.run([sys.executable, '-X', 'utf8', __file__, '--call', str(d), v], capture_output=True, text=True, errors='replace', timeout=60); return '' if r.returncode == 0 else ((r.stdout + r.stderr).strip().splitlines() or [''])[-1] or f'ended with {r.returncode & 0xFFFFFFFF:X}'
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--mutate']; R = Path(a[0]).resolve() if a else None; P = H.parents[1]; e = one()
    if e: sys.exit(f'the player\'s half of the program does NOT start: {e}')
    print('the player\'s half of the program starts')
    if '--mutate' in sys.argv:
        bad = 0
        for *change, what in MISTAKES: e = one(change); ok = e and not e.startswith(('NOT PLANTED', 'module', 'link')); bad += not ok; print('noticed    ' if ok else 'NOT NOTICED', what, '|', e[:160])
        print(f'{len(MISTAKES) - bad} of {len(MISTAKES)} planted mistakes noticed'); sys.exit(bad != 0)
