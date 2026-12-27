"""memory_check.py: any test of the kit with AddressSanitizer in it: reading and writing beyond a piece of memory, or after it was given back, stops at the very line.
    python tools/memory_check.py [--undefined] -- python tests/small/small_test.py        --undefined: also what C++ leaves open (shifts, overflows of signed numbers), only told, not stopped
The compiler takes the switch from its variable _CL_, so no test has to know of it. Only for what is compiled anew in that run. For tests of pieces, not for the whole game: that catches its own access faults and lays 4 GB at a fixed place.
Slower by two to four times. Leaks are not looked for (not on Windows)."""
import os, subprocess, sys; from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import where
def main(a):
    if '--' not in a: print(__doc__); return 2
    b = Path(where.CLANG_CL).resolve().parents[1] / 'lib/clang'; d = sorted(b.glob('*/lib/windows/clang_rt.asan_dynamic-x86_64.dll')); v = next((q for q in Path(where.CLANG_CL).resolve().parents if (q / 'MSVC').is_dir()), None); m = sorted(v.glob('MSVC/*/bin/Hostx64/x64/clang_rt.asan_dynamic-x86_64.dll')) if v else []      # Microsoft's linker takes Microsoft's library, which has more in it; then its DLL has to come first (else: C0000139 at the start)
    if not d: print(f'no AddressSanitizer beside {where.CLANG_CL}'); return 2
    s = '-fsanitize=address -Z7 -D_DISABLE_VECTOR_ANNOTATION -D_DISABLE_STRING_ANNOTATION' + (' -fsanitize=undefined -fno-sanitize=alignment,vptr,function -fsanitize-recover=undefined' if '--undefined' in a[:a.index('--')] else '')
    e = dict(os.environ, _CL_=s, _LINK_='-debug -incremental:no', PATH=os.pathsep.join([*(str(q.parent) for q in m[-1:] + d[-1:]), os.environ['PATH']]), ASAN_OPTIONS='halt_on_error=1:abort_on_error=0:symbolize=1:allocator_may_return_null=1', PORT_CHECKED='1'); sym = Path(where.CLANG_CL).with_name('llvm-symbolizer.exe')
    if sym.exists(): e['ASAN_SYMBOLIZER_PATH'] = str(sym)
    p = subprocess.Popen(a[a.index('--') + 1:], env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf8', errors='replace'); found = 0
    for l in p.stdout:
        if l.startswith('SUMMARY: AddressSanitizer') or ': runtime error:' in l: found += 1
        if l.startswith('SUMMARY: AddressSanitizer') and l.rstrip().endswith(' in ruin'): found -= 1; print('(planted: tests/system/failures.cpp breaks its stack on purpose)')
        sys.stdout.write(l)
    c = p.wait(); print(f'memory check: {found} faults found, the test ended with {c}'); return c or bool(found)
if __name__ == '__main__': sys.stdout.reconfigure(encoding='utf-8', errors='replace'); sys.exit(main(sys.argv[1:]))
