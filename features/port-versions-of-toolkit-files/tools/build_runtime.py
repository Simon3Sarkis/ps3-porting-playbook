"""Compiles the runtime and links the game: python tools/build_runtime.py [JOBS]  ->  build/runtime/tmx.exe, for development; the program for players: launcher/build.py   (first: tools/build_game.py, tools/build_spu.py)"""
import os, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; os.chdir(R); sys.path.insert(0, 'tools/nid'); import imports
VS = Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'); LLVM = VS / r'VC\Tools\Llvm\x64\bin'; NINJA = VS / r'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
SRC = os.environ.get('TMX_SRC', 'runtime/src'); O = Path(os.environ.get('TMX_OUT', 'build/runtime')); B = O.as_posix().replace(':', '$:'); O.mkdir(parents=True, exist_ok=True); known = imports.names()
names = 'namespace tmx { extern const char* const kImportNames[] = {\n' + ''.join(f'"{known.get(n, "")}", // {lib} {n:08X}\n' for lib, n, _ in imports.imports()) + '}; }\n#include <tmx/ppu.h>\nnamespace tmx::rt { const char* library_name(u32 n) { switch (n) {\n' + ''.join(f'case 0x{n:08X}: return "{x}";\n' for n, x in sorted(known.items())) + 'default: return ""; } } }\n'
if not (O / 'names.cpp').exists() or (O / 'names.cpp').read_text() != names: (O / 'names.cpp').write_text(names, newline='\n')
src = sorted(Path(SRC).glob('*.cpp')) + [O / 'names.cpp']; libs = [p for l in ('libsre', 'libspurs_jq') for p in sorted(Path('generated', l).glob('*.cpp'))]
flags = '-nologo -std:c++20 -O2 -Z7 -EHsc -W4 -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -Ithird_party -Ithird_party/fsr3/made -Wno-unused-function'
n = f'''ninja_required_version = 1.10
builddir = {O.as_posix()}
rule cc
  command = "{LLVM / 'clang-cl.exe'}" {flags} -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule lib
  command = "{LLVM / 'clang-cl.exe'}" -nologo -std:c++20 -O2 -arch:AVX2 -clang:-march=x86-64-v3 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -w -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule link
  command = "{LLVM / 'lld-link.exe'}" -nologo -out:$out @$out.rsp -debug -opt:ref -stack:67108864 user32.lib gdi32.lib shell32.lib
  rspfile = $out.rsp
  rspfile_content = $in_newline
'''
for s in src: n += f'build {B}/{s.stem}.obj: cc {s.as_posix().replace(":", "$:")}\n'
for s in libs: n += f'build {B}/{s.parent.name}_{s.stem}.obj: lib {s.as_posix()}\n'
n += f'build {B}/tmx.exe: link ' + ' '.join([f'{B}/{s.stem}.obj' for s in src] + [f'{B}/{s.parent.name}_{s.stem}.obj' for s in libs]) + ' build/game/ppu.lib build/spu/spu.lib\n'
(O / 'build.ninja').write_text(n, newline='\n')
env = dict(os.environ)
if 'LIB' not in env:                                                  # lld-link finds the Windows libraries through the developer prompt's settings
    out = subprocess.run(f'"{VS / "VC/Auxiliary/Build/vcvars64.bat"}" >nul && set', shell=True, capture_output=True, text=True).stdout
    env.update(l.split('=', 1) for l in out.splitlines() if '=' in l)
for d in (Path('C:/msys64/ucrt64/bin/libshaderc_shared.dll'),):          # the compiler for the game's shaders lies beside the program (Apache 2.0)
    if not (O / d.name).exists() and d.exists(): shutil.copy2(d, O / d.name)
if 'overlay_start' in Path(SRC, 'main.cpp').read_text('utf8'):          # launcher/connect.py was here: the performance overlay and the settings belong in too
    sys.exit(subprocess.call([sys.executable, 'launcher/build.py', 'developer', *(['--input-layer'] if Path(SRC, 'input.cpp').exists() else []), '--runtime-source', str(Path(SRC).parent), '--out', str(O), '--jobs', sys.argv[1] if len(sys.argv) > 1 else '16']))
sys.exit(subprocess.call([NINJA, '-f', O / 'build.ninja', '-j', sys.argv[1] if len(sys.argv) > 1 else '16', '-k', '0'], env=env))
