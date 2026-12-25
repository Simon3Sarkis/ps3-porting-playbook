"""Tests of the effect passes in passes_b.cpp (22 23 32 33 11 18 20 35 34) against the recorded SPU programs, without the game:
python effects_b.py [console] [scale] [time] [pictures] [FILE.stages ..] [--header] [--mutate [FIRST LAST]]      default: console and scale; more pictures: stages.py; --header: only makes post_b_shaders.h beside passes_b.cpp
Folders by environment: TMX_POST_SRC (passes.h, passes_b.cpp, shaders), TMX_POST_SHARED (passes.h, passes.glsl, passes_block.h), TMX_POST_CPP (passes.cpp), TMX_TEST_OUT. Recordings: build/capture/jobs."""
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; R = Path(os.environ.get('TMX_ROOT', 'F:/port')); IN = T.parents[1] / 'runtime/src'; IN = IN if (IN / 'passes.h').exists() else None      # installed in the project?
SRC = Path(os.environ.get('TMX_POST_SRC', IN or T.parent / 'src')); SHARED = Path(os.environ.get('TMX_POST_SHARED', IN or T.parents[1])); O = Path(os.environ.get('TMX_TEST_OUT', T.parents[1] / 'build/effects_b' if IN else T.parent / 'out')); VK = Path(os.environ.get('TMX_SRC', IN or 'F:/port/runtime/src'))
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; MSYS = Path('C:/msys64/ucrt64/bin'); PASSES = os.environ.get('TMX_POST_CPP') or str(IN / 'passes.cpp' if IN else T.parents[1] / 'gpu-effects-a/src/passes.cpp')
SHADERS = 'half occlusion occlusion_blur neutral velocity blur halve add lens final'.split()
def spirv(src, name, out):
    f = out / f'{name}.spv'; r = subprocess.run([MSYS / 'glslang.exe', '-V', '--target-env', 'vulkan1.3', '-Os', f'-I{SHARED}', f'-I{SHARED}/shaders', src / f'post_{name}.comp', '-o', f], capture_output=True, text=True)
    if r.returncode: return None, r.stdout + r.stderr
    r = subprocess.run([MSYS / 'spirv-val.exe', '--target-env', 'vulkan1.3', f], capture_output=True, text=True); return (f, '') if not r.returncode else (None, r.stdout + r.stderr)
def header(src, out, to):
    import struct
    out.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(5) as p: made = list(p.map(lambda n: spirv(src, n, out), SHADERS))
    for m, e in made:
        if not m: return e
    text = '// Made by tests/effects_b.py (header) from shaders/post_*.comp: do not edit.\n#pragma once\n#include <cstdint>\nnamespace tmx::rt::gpu {\n'
    for n, (f, _) in zip(SHADERS, made): w = struct.unpack(f'<{f.stat().st_size // 4}I', f.read_bytes()); text += f'static const uint32_t k_post_{n}_comp[] = {{\n' + '\n'.join(','.join(f'0x{x:X}' for x in w[i:i + 24]) + ',' for i in range(0, len(w), 24)) + '\n};\n'
    text += '}\n'
    if not to.exists() or to.read_text() != text: to.write_text(text, newline='\n')
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -W3 -D_CRT_SECURE_NO_WARNINGS -DNOMINMAX -Wno-unused-function'.split()
def build(src, out, base=None):                                    # base: a folder whose test objects can be used again
    e = header(src / 'shaders', out, src / 'post_b_shaders.h')
    if e: return None, e
    objs = []; jobs = []
    for f in [T / 'effects_b_test.cpp', Path(PASSES), VK / 'vk.cpp', src / 'passes_b.cpp']:
        o = (base if base and f.name != 'passes_b.cpp' else out) / (f.stem + '.obj'); objs.append(o); heads = [f, SHARED / 'passes.h', SHARED / 'passes_block.h'] + ([src / 'post_b_shaders.h'] if f.name == 'passes_b.cpp' else [])
        if not o.exists() or o.stat().st_mtime < max(h.stat().st_mtime for h in heads): jobs.append([CL, *FLAGS, f'-I{out}', f'-I{SHARED}', f'-I{VK}', f'-I{Path(PASSES).parent}', '-IF:/port/third_party', '-c', str(f), f'-Fo{o}'])
    with ThreadPoolExecutor(4) as p:
        for r in p.map(lambda j: subprocess.run(j, capture_output=True, text=True, errors='replace'), jobs):
            if r.returncode: return None, r.stdout + r.stderr
            if r.stdout.count('warning'): print(r.stdout[:3000])
    exe = out / 'effects_b_test.exe'; r = subprocess.run([CL, '-nologo', *map(str, objs), f'-Fe{exe}'], capture_output=True, text=True, errors='replace'); return (exe, '') if not r.returncode else (None, r.stdout + r.stderr)
def pictures():
    O.mkdir(parents=True, exist_ok=True); need = [(O / f'p{n}.stages', f, n) for f, n in (('picture1', 3282), ('picture0', 1602))]; new = max((T / f).stat().st_mtime for f in ('stages.py', 'recorded.py'))
    ps = [subprocess.Popen([sys.executable, str(T / 'stages.py'), str(R / f'build/capture/jobs/{f}.jobs'), str(o), str(n)]) for o, f, n in need if not o.exists() or o.stat().st_mtime < new]
    if any(p.wait() for p in ps): sys.exit('the recordings cannot be put together')
    return [str(o) for o, _, _ in need]
ENV = dict(os.environ, VK_ADD_LAYER_PATH=str(MSYS))
def run(exe, *a, env={}):
    try: r = subprocess.run([str(exe), *a], capture_output=True, text=True, env={**ENV, **env}, timeout=170); return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired: return 77, 'not done after 170 s'
def mutate(first, last):
    names = {}; exec((T / 'effects_b.mutants.py').read_text(encoding='utf-8'), names); M = names['M'][first:last]; files = pictures(); exe, e = build(SRC, O); missed = 0
    if not exe: sys.exit(e)
    def one(k):
        f, a, b, mode = M[k]; d = O / 'mut' / str(k); shutil.rmtree(d, ignore_errors=True); (d / 'src').mkdir(parents=True); shutil.copy(SRC / 'passes_b.cpp', d / 'src'); shutil.copytree(SRC / 'shaders', d / 'src/shaders'); p = d / 'src' / f; t = p.read_text(encoding='utf-8')
        if t.count(a) != 1: return k, f'the place is there {t.count(a)} times', None
        p.write_text(t.replace(a, b), encoding='utf-8', newline='\n'); x, e = build(d / 'src', d, O)
        if not x: return k, 'does not compile: ' + e[-300:], None
        code, text = run(x, mode, *files, env={'TMX_NO_CHECK': '1'}); shutil.rmtree(d, ignore_errors=True); return k, '; '.join(l[:34].strip() + ' ' + ' '.join(l[34:70].split()) for l in text.splitlines() if 'WRONG' in l)[:200] or ('ended with %d' % code if code else ''), code
    with ThreadPoolExecutor(4) as p:
        for k, text, code in p.map(one, range(len(M))): good = bool(code); missed += not good; print(f'{first + k:3} {"noticed" if good else "MISSED "} {M[k][0]}: {M[k][1][:50]!r} -> {M[k][2][:50]!r}: {text}', flush=True)
    print(f'{len(M) - missed} of {len(M)} planted mistakes noticed'); return missed
def main(a):
    if '--mutate' in a and os.environ.get('TMX_MAY_HANG') != '1': sys.exit('planted mistakes run on the real graphics card, which can reset it; TMX_MAY_HANG=1 allows it, only if a frozen PC does not matter')
    if '--mutate' in a: n = [int(x) for x in a if x.isdigit()]; sys.exit(mutate(*(n if len(n) == 2 else (0, None))) != 0)
    if '--header' in a: sys.exit(header(SRC / 'shaders', O, SRC / 'post_b_shaders.h'))
    files = [x for x in a if x.endswith('.stages')] or pictures(); a = [x for x in a if not x.endswith('.stages')]; exe, e = build(SRC, O)
    if not exe: sys.exit(e[:5000])
    bad = 0; a = a or ['console', 'scale']; todo = [(m, [f]) for m in a if m != 'pictures' for f in (files if m != 'time' else files[:1])]
    with ThreadPoolExecutor(1 if 'time' in a else 4) as p:
        for code, text in p.map(lambda x: run(exe, x[0], *x[1]), todo): print(text); bad |= code != 0
    if 'pictures' in a:
        from PIL import Image; import numpy as np
        for f, n in zip(files, ('match', 'menu')):
            d = O / 'pictures' / n; d.mkdir(parents=True, exist_ok=True); code, text = run(exe, 'pictures', f, str(d)); print(text)
            for r in d.glob('*.raw'): b = r.read_bytes(); w, h = np.frombuffer(b, '<u4', 2); Image.fromarray(np.frombuffer(b, np.uint8, offset=8).reshape(h, w, 3)).save(r.with_suffix('.png'), compress_level=1); r.unlink()
    sys.exit(bad)
if __name__ == '__main__': main(sys.argv[1:])
