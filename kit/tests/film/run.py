"""The MPEG-2 decoder: python ../kit/tests/film/run.py [FILM.m2v] [--mutate]      without a film: tables, exactness, made-up streams; --mutate plants mistakes and expects the test to notice them"""
import subprocess, sys; from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import where; K = Path(__file__).resolve().parents[2]; O = Path('build/tests/film'); O.mkdir(parents=True, exist_ok=True); H = (K / 'runtime/src/mpeg2.h').read_text(encoding='utf8')
def build(name, text):
    d = O / name; d.mkdir(exist_ok=True); (d / 'mpeg2.h').write_text(text, encoding='utf8'); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O2', '-EHsc', '-D_CRT_SECURE_NO_WARNINGS', f'-I{d}', str(K / 'tests/film/mpeg2_test.cpp'), f'-Fe{d / "test.exe"}', f'-Fo{d}\\'], capture_output=True, text=True)
    if r.returncode: sys.exit((r.stdout + r.stderr)[:3000])
    return d / 'test.exe'
a = [x for x in sys.argv[1:] if x != '--mutate']; r = subprocess.run([str(build('right', H)), *a]); bad = r.returncode != 0
if '--mutate' in sys.argv:
    M = [('{"00100111",1,4}', '{"00100111",1,5}'), ('(p[i] + p[i + 1] + p[i + step] + p[i + step + 1] + 2) >> 2', '(p[i] + p[i + 1] + p[i + step] + p[i + step + 1] + 1) >> 2'), ('if (p < -f) p += 2 * f;', ''), ('a[1][j * n + i] + 1) >> 1', 'a[1][j * n + i]) >> 1'), ('if (kind_now == \'P\') { way[0] = {};', 'if (kind_now == \'P\') {'), ('if (minus) v = -v;', ''), ('0.35355339059327376', '0.3536'), ('dc += v;', 'dc = v;'), ('{"0001",3}', '{"0001",4}')]
    n = 0
    for k, (old, new) in enumerate(M):
        if old not in H: sys.exit(f'not there: {old}')
        x = subprocess.run([str(build(f'm{k}', H.replace(old, new, 1)))], capture_output=True, text=True); seen = x.returncode != 0; n += seen; print('noticed    ' if seen else 'NOT NOTICED', old[:70])
    print(f'{n} of {len(M)} mistakes noticed'); bad |= n != len(M)
sys.exit(bad)
