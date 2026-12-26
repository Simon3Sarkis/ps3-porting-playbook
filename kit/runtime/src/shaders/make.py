"""Compiles the small shaders of the renderer (and of its tests) into a header: python -I runtime/src/shaders/make.py FOLDER_OF_SOURCES OUTPUT.h [FILES]
Here: python -I runtime/src/shaders/make.py runtime/src/shaders runtime/src/surfaces_shaders.h"""
import subprocess, sys, tempfile, struct
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools')); import where
B = where.SHADER_TOOLS; src = Path(sys.argv[1]); out = '// Made by shaders/make.py from the shaders beside it: do not edit.\n#pragma once\n#include <cstdint>\nnamespace tmx::rt::gpu {\n'
with tempfile.TemporaryDirectory() as t:
    for n in sys.argv[3:] or ['convert.comp', 'convert.comp:PLAIN', 'pack.comp', 'pack.comp:DEPTH', 'stretch.vert', 'stretch.frag', 'depth_as_colour.frag', 'shrink.frag', 'enlarge.frag', 'enlarge.frag:LIGHT', 'hdr_show.frag']:
        f, _, d = n.partition(':'); o = Path(t) / 'x.spv'; subprocess.run([B / 'glslang.exe', '-V', '--target-env', 'vulkan1.3', '-Os', *([f'-D{d}'] if d else []), f'-I{src.parent}', src / f, '-o', o], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([B / 'spirv-val.exe', '--target-env', 'vulkan1.3', o], check=True); w = struct.unpack(f'<{o.stat().st_size // 4}I', o.read_bytes())
        out += f'static const uint32_t k_{n.replace(".", "_").replace(":", "_")}[] = {{\n' + '\n'.join(','.join(f'0x{x:X}' for x in w[i:i + 24]) + ',' for i in range(0, len(w), 24)) + '\n};\n'
Path(sys.argv[2]).write_text(out + '}\n', newline='\n')
