"""Tests the native versions of SPU programs: python tests/spu/native.py [FILES] [settings of native.cpp]
    --src DIR   the sources, default runtime/src     --include DIR   runtime/include   --lib FILE   the translated programs, default build/spu_every/spu.lib (TMX_OUT=build/spu_every TMX_FLAGS=-DTMX_SPU_EVERY_CHANNEL python tools/build_spu.py: every channel goes through the test)     --out DIR   default build/tests/spu/native
FILES: default build/capture/jobs/some*.jobs. Without settings: --random 4 --loop 20000. --mutate plants mistakes, each has to be noticed"""
import os, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[2] if (Path(__file__).resolve().parents[2] / 'runtime').exists() else Path('F:/port'); os.chdir(R)
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -W4 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -DTMX_SPU_EVERY_CHANNEL -DNOMINMAX -Wno-unused-label -Wno-unused-function'.split()
T = Path(__file__).resolve().parent; INC = 'runtime/include'
def take(a, name, default):
    if name not in a: return default
    i = a.index(name); v = a[i + 1]; del a[i:i + 2]; return v
def build(out, src, lib):
    out.mkdir(parents=True, exist_ok=True); exe = out / 'native.exe'; files = [T / 'native.cpp', *sorted(Path(src).glob('effects_*.cpp'))]
    if exe.exists() and exe.stat().st_mtime > max(p.stat().st_mtime for p in [*files, *Path(src).glob('effects_*.h'), *Path(INC).glob('tmx/*.h'), Path(lib)]): return exe
    r = subprocess.run([CL, *FLAGS, f'-I{src}', f'-I{INC}', *map(str, files), str(lib), f'-Fe{exe}', f'-Fo{out}\\', '-link', '-stack:67108864'], capture_output=True, text=True)
    print((r.stdout + r.stderr)[-6000:] if r.returncode or 'warning' in r.stdout + r.stderr else '', end='')
    if r.returncode: sys.exit(1)
    return exe
# mistakes: file, old, new, what is run. Each has to be noticed; "random" ones cannot be seen in the recordings
R4 = ['--random', '6']; LOOP = ['--loop', '20000', '--only', '99']
MISTAKES = [
    ('effects_ao.cpp', 'kApron + dx; m[l] = rows[-dy] + kApron - dx;', 'kApron + dx; m[l] = rows[-dy] + kApron - dx + (k == 240);', []), ('effects_ao.cpp', '0x3F7D70A4u', '0x3F7D70A3u', R4), ('effects_ao.cpp', 'if (edges & 4) memcpy(p, p + 4, 16);', 'if (edges & 4) memcpy(p, p + 5, 16);', []),
    ('effects_ao.cpp', 'O::fma(D1, D1, m), q2', 'O::fma(D1, D1, O::mul(m, all(1.001f))), q2', R4), ('effects_ao.cpp', 'bool exact = _mm256_movemask_ps(bad) ||', 'bool exact =', ['--random', '100', '--only', '32']),
    ('effects_velocity.cpp', 'py = X::add(py, all(1.0f));', 'py = X::add(y0, X::add(y, all((float)(row_ + 2))));', []), ('effects_velocity.cpp', 'q.half_w, q.mid_x)', 'q.half_w, _mm256_add_ps(q.mid_x, all(0x1p-13f)))', []), ('effects_velocity.cpp', 'y <= &m.near_offset; y++) exact |= wild(i(*y));', 'y <= &m.near_offset; y++) exact |= y == nullptr;', ['--random', '60', '--only', '23']), ('effects_velocity.cpp', 'if (wild(v)) odd[k / 16] = some_odd = true;', '', ['--random', '1500', '--seed', '11', '--only', '23', 'build/capture/jobs/some0.jobs']),
    ('effects_velocity.cpp', 'memcpy(rt::g + depth + pitch * row_, kept, w * 4); run', 'run', R4),
    ('effects_tone.cpp', '0x3E59B3D0u', '0x3E59B3D1u', R4), ('effects_tone.cpp', 'l ? end ? line[1] : line[2] : line[0]', 'l ? line[2] : line[0]', R4), ('effects_tone.cpp', 'O::min1(O::fma(xs, xs, yy))', 'O::fma(xs, xs, yy)', R4),
    ('effects_glow.cpp', 'all(rim ? 0u : ~0u)', 'all(~0u)', []), ('effects_glow.cpp', 'raw[7] = raw[8];', '_mm256_store_ps(raw, all(raw[8]));', R4), ('effects_glow.cpp', 'X::mul(H, all(-0.5f))', 'X::mul(H, all(0.5f))', []), ('effects_glow.cpp', '0xD8)), all(0x1p-10f)', '0xD8)), all(0.0009765624f)', R4),
    ('effects_simd.h', '_mm256_min_epi32(n, all(255u))', '_mm256_min_epi32(n, all(254u))', R4), ('effects_simd.h', '(_MM_EXCEPT_INVALID | _MM_EXCEPT_OVERFLOW | _MM_EXCEPT_DIV_ZERO)', '0', R4),
    ('effects_cull.cpp', 'keep = front & (good | ~whole)', 'keep = front & good', LOOP), ('effects_cull.cpp', '), one), gt(', '), all(0x1.000002p0f)), gt(', LOOP), ('effects_cull.cpp', 'if (!there(n)) done--;', '', LOOP), ('effects_cull.cpp', 'if (oldest) old |=', 'if (0) old |=', LOOP), ('effects_cull.cpp', '(_MM_EXCEPT_INVALID | _MM_EXCEPT_OVERFLOW)', '0', LOOP), ('effects_cull.cpp', '(0x2400 - used) / 48 }', '(0x2400 - used) / 48 + 1 }', LOOP),
]
def one_mistake(n, files, src, lib, out):
    f, old, new, args = MISTAKES[n]; d = out / f'm{n}'; shutil.rmtree(d / 'src', ignore_errors=True); shutil.copytree(src, d / 'src', ignore=lambda _, names: [x for x in names if not x.startswith('effects_')]); p = d / 'src' / f; s = p.read_text(encoding='utf-8')
    if s.count(old) != 1: return n, f'mistake {n} in {f}: "{old}" is there {s.count(old)} times', False
    p.write_text(s.replace(old, new), encoding='utf-8', newline='\n'); exe = build(d, d / 'src', lib); r = subprocess.run([str(exe.resolve()), *([] if args and args[-1].endswith('.jobs') else files), '--some', '64', *args], capture_output=True, text=True); lines = [l for l in r.stdout.splitlines() if 'DIFFERENT' in l or 'REFUSED' in l]
    return n, f'mistake {n:2} {f}: {old[:60]} -> {new[:60]}: ' + (f'noticed, {lines[0][:110]}' if lines else f'noticed, exit {r.returncode & 0xFFFFFFFF:X}' if r.returncode else 'NOT NOTICED'), r.returncode != 0
if __name__ == '__main__':
    a = sys.argv[1:]; src = take(a, '--src', 'runtime/src'); lib = take(a, '--lib', 'build/spu_every/spu.lib'); INC = take(a, '--include', 'runtime/include'); out = Path(take(a, '--out', 'build/tests/spu/native')); files = [x for x in a if x.endswith('.jobs')]; a = [x for x in a if not x.endswith('.jobs')]
    files = files or [str(p) for p in ([Path('build/capture/jobs/picture1.jobs')] if '--mutate' in a else sorted(Path('build/capture/jobs').glob('some*.jobs')))]
    if '--mutate' in a:
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(4) as pool: rs = list(pool.map(lambda n: one_mistake(n, files, Path(src), lib, out), range(len(MISTAKES))))
        for _, text, _ in rs: print(text)
        print(f'{sum(ok for *_, ok in rs)} of {len(rs)} planted mistakes noticed'); sys.exit(not all(ok for *_, ok in rs))
    sys.exit(subprocess.call([str(build(out, src, lib).resolve()), *files, *(a or ['--random', '4', '--loop', '20000'])]))
