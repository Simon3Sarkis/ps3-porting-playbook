"""The camera stays above the ground and out of rocks (runtime/src/camera.cpp), without the game, a few seconds: python tests/camera/run.py [--mutate]
--mutate plants the mistakes below one at a time in a copy, the first is the console's own behaviour; every one has to be noticed. TMX_ROOT, TMX_SRC, TMX_TEST_OUT: another project, source, output."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; R = Path(os.environ.get('TMX_ROOT', T.parents[1])); os.chdir(R); SRC = Path(os.environ.get('TMX_SRC', 'runtime/src')); O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/camera'))
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; FLAGS = '-nologo -std:c++20 -O1 -EHsc -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -Ithird_party -w'.split()
MUTANTS = [('camera.cpp', 'f[1] = to.z;', ''), ('camera.cpp', 'f[3] = to.x; f[2] = to.y; ', ''), ('camera.cpp', 'walls = v != "ground"', 'walls = true'), ('camera.cpp', ' h = first;', ' h = {};'), ('camera.cpp', 'if (found < 0) ', ''), ('camera.cpp', 'camera::lift(to, look', 'camera::lift(eye, look'), ('camera.cpp', '0xFFFFull << 32', '0xFFFFull << 48'), ('camera.cpp', '!= 1 || !(t', '== 0 || !(t'), ('camera.cpp', '|| (any && t >= to.t)', ''), ('camera.cpp', '(c.r[1] - 0x1000) & ~15ull', '(c.r[1] - 0x100) & ~15ull'), ('camera.cpp', 'from >= 0x754F8 && from < 0x7E5B8', 'true'),
    ('camera.cpp', 'c.pad0 = 1; ', ''), ('camera.cpp', 'q->who && q->who != who && q < keep + 7', 'false'), ('camera.cpp', 'off = v == "console"', 'off = false'), ('camera.cpp', 'if (!off && !before)', 'if (!before)'), ('camera.cpp', 'if (!off && !before)', 'if (false)'), ('camera.cpp', '!off && from >=', 'from >='), ('camera.cpp', 'return false; walls', 'return (off = true); walls'), ('camera.cpp', 'h[0] || ', 'h[1] && '), ('camera.h', '|| h.normal.z > kGround) return 0;\n', ') return 0;\n'), ('camera.h', 'far_ * (1 - h.t) + ', ''), ('camera.h', '(reach(eye, look, v, h.normal) + kFree) / std::max(away, 0.05f)', '0'), ('camera.h', '(reach(eye, look, v, h.normal) + kFree) / std::max(away, 0.05f)', 'kFree'), ('camera.h', ' / std::max(away, 0.05f)', ''), ('camera.cpp', 'std::max(all - in, camera::kNear)', '(all - in)'), ('camera.h', 'kNear = 9', 'kNear = 6'), ('camera.h', 'std::max(need, in - kBack * (float)(now - at))', 'need'), ('camera.h', 'std::max(need, in - kBack * (float)(now - at))', 'std::max(in - 0.1f, need)'),
    ('camera.h', 'if (Hit g; ray(eye, { eye.x, eye.y, eye.z - kDeep }, g)) return 0;', ''), ('camera.h', 'dot((f + u', 'dot((u'), ('camera.h', '/ v.shape', ''), ('camera.h', 'return -low;', 'return 0;'), ('camera.h', 'ray(look, eye, h) && h.normal.z > kGround', 'ray(look, eye, h)'),
    ('camera.h', 'top = std::max(eye.z, h.at.z + std::min(2.7f * far_, 0.7f * far_ + 4) + 1);', ''), ('camera.h', 'std::min(2.7f * far_, 0.7f * far_ + 4)', '100'), ('camera.h', 'std::min(2.7f * far_, 0.7f * far_ + 4)', '0.7f * far_'), ('camera.h', 'eye.z - 4 * v.front', 'eye.z'), ('camera.h', 'if (!below) return 0; g = ', 'return 0; g = '), ('camera.h', 'g = { 0, { eye.x, eye.y, h.at.z }, { 0, 0, 1 } };', 'g = h;'), ('camera.h', ' || g.normal.z <= kGround', ''), ('camera.h', '/ g.normal.z)', ')'),
    ('camera.h', 'std::min(up, kMost)', 'up'), ('camera.h', 'up - kFall * (float)(now - at)', '0.f'), ('camera.h', 'std::max(need, up - kFall', 'std::max(0.f * need, up - kFall'), ('camera.h', ' && dot(d, d) < 400', ''), ('camera.h', ' && now - at < 0.25', '')]
def one(out, src):
    out.mkdir(parents=True, exist_ok=True); r = subprocess.run([CL, *FLAGS, f'-I{src}', f'-I{SRC}', str(T / 'camera_test.cpp'), str(src / 'camera.cpp'), f'-Fo{out}/', f'-Fe{out}/camera_test.exe', '-link', 'user32.lib'], capture_output=True, text=True)
    if r.returncode: return None, r.stdout + r.stderr
    a = [subprocess.run([str((out / 'camera_test.exe').resolve()), *x], capture_output=True, text=True, timeout=30) for x in ([], ['ground'], ['console'])]; return any(x.returncode for x in a), a[0].stdout + a[1].stdout + a[2].stdout
def mutant(i):
    f, a, b = MUTANTS[i]; d = O / f'm{i}'; s = d / 'src'; s.mkdir(parents=True, exist_ok=True)
    for x in ('camera.cpp', 'camera.h'): shutil.copy2(SRC / x, s / x)
    t = (s / f).read_text(encoding='utf8')
    if t.count(a) != 1: return i, f'the place is there {t.count(a)} times: {a}'
    (s / f).write_text(t.replace(a, b), encoding='utf8'); r, text = one(d, s); return i, 'noticed' if r else f'does not compile\n{text[:600]}' if r is None else f'NOT NOTICED: {a} -> {b}'
if __name__ == '__main__':
    r, text = one(O, SRC); print(text.strip())
    if r is not False: sys.exit(1)
    if '--mutate' in sys.argv:
        with ThreadPoolExecutor(6) as ex: all_ = list(ex.map(mutant, range(len(MUTANTS))))
        for i, t in all_:
            if t != 'noticed': print(i, t)
        n = sum(t == 'noticed' for _, t in all_); print(f'{n} of {len(all_)} planted mistakes noticed'); sys.exit(n != len(all_))
