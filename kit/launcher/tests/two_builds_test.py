"""The narrow and the wide build of the SPU programs may share no function: the linker would keep one of the two, and the wide one stops a processor without AVX-512.
  python launcher/tests/two_builds_test.py DATA_FOLDER [llvm-nm.exe]      (DATA_FOLDER: prepared; about 5 s)"""
import re, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where
O = Path(sys.argv[1]) / 'build/code/obj'; nm = sys.argv[2] if len(sys.argv) > 2 else str(where.LLVM_RELEASE / 'bin/llvm-nm.exe'); files = sorted(p.name for p in O.glob('*.obj')); wide = [f for f in files if re.match(r'spu_p\d+.*w\.obj$', f)]
def names(fs):
    r = {}
    for i in range(0, len(fs), 80):
        for l in subprocess.run([nm, '--defined-only', '-g', *fs[i:i + 80]], capture_output=True, text=True, cwd=O).stdout.splitlines():
            x = l.split()
            if len(x) == 3 and x[1] in 'TtWV': r.setdefault(x[2], x[1])
    return r
w, n = names(wide), names([f for f in files if f not in wide]); both = sorted(set(w) & set(n)); print(f'{len(wide)} wide files with {len(w)} functions, {len(files) - len(wide)} others with {len(n)}; in both: {len(both)}', *both[:20])
sys.exit(not wide or not w or bool(both))
