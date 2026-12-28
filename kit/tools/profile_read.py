"""python profile_read.py FILE PROGRAM.exe [THREAD]    reads what TMX_PROFILE wrote on Windows (runtime/src/profile_windows.cpp), names the places by the program's .pdb
Two tables for each thread: where it is itself, and what is on its way there (a function counts once a line), each in parts of the time looked at."""
import ctypes as C, sys, bisect
from collections import Counter
from ctypes import wintypes as W
D = C.WinDLL('dbghelp'); H = W.HANDLE(0x1234)
class Symbol(C.Structure): _fields_ = [('size', W.ULONG), ('type', W.ULONG), ('r', C.c_uint64 * 2), ('index', W.ULONG), ('bytes', W.ULONG), ('base', C.c_uint64), ('flags', W.ULONG), ('value', C.c_uint64), ('address', C.c_uint64), ('register', W.ULONG), ('scope', W.ULONG), ('tag', W.ULONG), ('length', W.ULONG), ('most', W.ULONG), ('name', C.c_char * 512)]
D.SymInitialize.argtypes = [W.HANDLE, C.c_char_p, W.BOOL]; D.SymLoadModuleEx.argtypes = [W.HANDLE, W.HANDLE, C.c_char_p, C.c_char_p, C.c_uint64, W.DWORD, C.c_void_p, W.DWORD]; D.SymLoadModuleEx.restype = C.c_uint64
D.SymFromAddr.argtypes = [W.HANDLE, C.c_uint64, C.POINTER(C.c_uint64), C.POINTER(Symbol)]
def main(file, program, only=None):
    base = 0x140000000; D.SymSetOptions(0x2 | 0x10); assert D.SymInitialize(H, None, False) and D.SymLoadModuleEx(H, None, program.encode(), None, base, 0, None, 0), 'no symbols'
    threads, modules = {}, []
    for l in open(file + '.modules', encoding='utf8', errors='replace'):
        p = l.rstrip('\n').split(' ', 3 if l.startswith('module') else 2)
        if p[0] == 'thread': threads[p[1]] = p[2]
        else: modules.append((int(p[1], 16), int(p[2], 16), p[3].replace('\\', '/').split('/')[-1]))
    known = {}
    def name(x):
        if x in known: return known[x]
        r = next((m for a, s, m in modules if a <= x < a + s), '?')
        if r.lower() == program.replace('\\', '/').split('/')[-1].lower():
            s = Symbol(); s.size = 88; s.most = 500; off = C.c_uint64(); r = s.name.decode('latin1') if D.SymFromAddr(H, base + x, C.byref(off), C.byref(s)) else f'{x:X}'
        known[x] = r; return r
    self_, way, all_ = {}, {}, Counter()
    for l in open(file):
        p = l.split(); k = p[1]; n = [name(int(a, 16)) for a in p[2:]]; all_[k] += 1
        if n: self_.setdefault(k, Counter())[n[0]] += 1; way.setdefault(k, Counter()).update(set(n))
    for k in sorted(all_):
        if only and not threads[k].startswith(only): continue
        print(f'== {threads[k]}: {all_[k]} looks\n   itself there'); [print(f'{100 * v / all_[k]:6.1f} %  {x[:110]}') for x, v in self_.get(k, Counter()).most_common(22)]
        print('   on the way'); [print(f'{100 * v / all_[k]:6.1f} %  {x[:110]}') for x, v in way.get(k, Counter()).most_common(40)]
if __name__ == '__main__': main(*sys.argv[1:])
