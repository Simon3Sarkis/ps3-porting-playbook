"""The first half of the picture effects (light, both blurs, exposure, edges), all of them together, and their driver in the game, against what the game's own SPU programs wrote.
    python tests/gpu/effects_a.py [--header] [console] [scales] [lines] [larger] [time] [game] [split] [--check]          without a choice: console lines larger game, and split when its material is there
--header: only makes runtime/src/post_a_shaders.h anew from runtime/src/shaders/post_*.comp. --check: with the validation layer.
Material: build/capture/match (TMX_MATCH names another folder): jobs/picture0.jobs, picture1.jobs (recorded SPU jobs with the edge task) and frames/frame01651.tmxf, the same picture as graphics commands.
split: two, three and four players: build/capture/split (TMX_SPLIT names another folder): p2.stages, p3.stages, p4.stages (effects_a/split_stages.py makes them from recorded jobs) and p2.tmxf, p3.tmxf, p4.tmxf."""
import os, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
P = Path(__file__).resolve().parents[2]; H = Path(__file__).resolve().parent; R = P / 'runtime/src'; T = H / 'effects_a'; O = P / 'build/tests/effects_a'; M = Path(os.environ.get('TMX_MATCH', P / 'build/capture/match')); V = Path(os.environ.get('TMX_SPLIT', P / 'build/capture/split')); O.mkdir(parents=True, exist_ok=True)
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -W3 -D_CRT_SECURE_NO_WARNINGS -Wno-unused-function'.split()
MINE = 'photo_soft bright edges_blend edges_find light marks motion smooth smooth_find soft_blur soft_down soft_mix tiles tone one_blend one_blur one_final one_first one_half one_light one_marks one_mix one_motion one_occlusion one_runs one_shade one_soft one_velocity'.split()
def header(to):                                                        # as shaders/make.py, but passes_block.h lies one folder higher: C++ reads it too
    def one(n):
        o = O / f'post_{n}.spv'; c = [['C:/msys64/ucrt64/bin/glslang.exe', '-V', '--target-env', 'vulkan1.3', '-Os', f'-I{R}', R / f'shaders/post_{n}.comp', '-o', o], ['C:/msys64/ucrt64/bin/spirv-val.exe', '--target-env', 'vulkan1.3', o]]
        for x in c:
            if (r := subprocess.run(x, capture_output=True, text=True)).returncode: sys.exit(r.stdout + r.stderr)
        d = o.read_bytes(); w = struct.unpack(f'<{len(d) // 4}I', d); return f'static const uint32_t k_post_{n}_comp[] = {{\n' + '\n'.join(','.join(f'0x{x:X}' for x in w[k:k + 24]) + ',' for k in range(0, len(w), 24)) + '\n};\n'
    to.write_text('// Made by tests/gpu/effects_a.py --header from shaders/post_*.comp: do not edit.\n#pragma once\n#include <cstdint>\nnamespace tmx::rt::gpu {\n' + ''.join(map(one, MINE)) + '}\n', newline='\n')
def build(name, files):
    def one(f):
        o = O / f'{name}_{f.stem}.obj'; r = subprocess.run([CL, *FLAGS, f'-I{R}', f'-I{T}', f'-I{H}', f'-I{P}/runtime/include', f'-I{P}/third_party', '-c', f, f'-Fo{o}'], capture_output=True, text=True, errors='replace'); return o, r.returncode, r.stdout + r.stderr
    with ThreadPoolExecutor(6) as p: made = list(p.map(one, files))
    for _, c, t in made:
        if c: sys.exit(t[:4000])
    e = O / f'{name}.exe'; r = subprocess.run([CL, '-nologo', *[str(o) for o, _, _ in made], f'-Fe{e}', '-link', 'user32.lib', 'gdi32.lib', 'ole32.lib', 'advapi32.lib', 'shell32.lib'], capture_output=True, text=True, errors='replace'); return e if not r.returncode else sys.exit(r.stdout[:3000])
def stages(file, picture, name):                                       # a picture's inputs and results, once put together they are kept
    a, b = O / f'{name}_a.stages', O / f'{name}_b.stages'
    if not a.exists() or not b.exists(): subprocess.run([sys.executable, T / 'stages_a.py', M / 'jobs' / file, a, picture, b], check=True, stdout=subprocess.DEVNULL)
    return f'{a}+{b}'
def run(*c): return subprocess.run([str(x) for x in c], env=dict(os.environ, TMX_SHADERC=os.environ.get('TMX_SHADERC', 'C:/msys64/ucrt64/bin/libshaderc_shared.dll'), VK_ADD_LAYER_PATH='C:/msys64/ucrt64/bin', STORE=str(O / 'store')), timeout=600).returncode
def main(a):
    if '--header' in a: return header(R / 'post_a_shaders.h')
    fresh = O / 'post_a_shaders.h'; header(fresh)
    if fresh.read_text() != (R / 'post_a_shaders.h').read_text(): sys.exit('post_a_shaders.h does not belong to the shaders beside it: run this with --header')
    check = ['--check'] * ('--check' in a); what = [x for x in a if x[0] != '-'] or ['console', 'lines', 'larger', 'game', *['split'] * V.exists()]; bad = 0
    if 'split' not in what and len(a) == ('--check' in a): print(f'two, three and four players are left out: no recordings in {V}')
    modes = [m for w, ms in dict(console=['--passes', '--chain'], scales=['--scales'], lines=['--lines'], larger=['--larger'], time=['--time']).items() if w in what for m in ms]
    if modes: e = build('passes_test', [T / 'passes_test.cpp', T / 'native24.cpp', *[R / f'{n}.cpp' for n in ('passes', 'passes_a', 'passes_b', 'passes_up', 'vk')]]); bad += run(e, *modes, *[stages(f, p, n) for f, p, n in (('picture0.jobs', '#1', 'm01'), ('picture0.jobs', '#0', 'm00'), ('picture1.jobs', '#0', 'm10'))], *check) != 0
    if 'game' in what or 'split' in what: (O / 'store').mkdir(exist_ok=True); game = build('game_test', [T / 'game_test.cpp', *[R / f'{n}.cpp' for n in 'rsx mirror pipes programs surfaces direct shelf shaders decode vk state passes passes_a passes_b passes_up post_game upscale'.split() if (R / f'{n}.cpp').exists()]])
    if 'game' in what: bad += run(game, M / 'frames/frame01651.tmxf', stages('picture0.jobs', '#2', 'm02'), '--fit', *check) != 0
    if 'split' in what:
        e = build('split_test', [T / 'split_test.cpp', *[R / f'{n}.cpp' for n in ('passes', 'passes_a', 'passes_b', 'passes_up', 'vk')]]); players = [V / f'p{n}' for n in (2, 3, 4) if (V / f'p{n}.stages').exists()]; bad += run(e, *[f'{p}.stages' for p in players], *check) != 0
        for p in players: bad += run(game, f'{p}.tmxf', f'{p}.stages', *check) != 0
    print('all right' if not bad else 'WRONG'); return bad
if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
