"""Compiles the runtime and links the game: python ../kit/tools/build_runtime.py [JOBS]    in the folder of the game  ->  build/runtime/tmx.exe, for development; the program for players: launcher/build.py   (first: tools/build_game.py, tools/build_spu.py)"""
import os, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import game_file, where; K = where.enter().as_posix(); G = game_file.make(); sys.path.insert(0, f'{K}/tools/nid'); import imports
SRC = where.sources(K)                                                 # TMX_SRC: changed files, taken instead of those of the same name
O = Path(os.environ.get('TMX_OUT', 'build/runtime')); B = O.as_posix().replace(':', '$:'); O.mkdir(parents=True, exist_ok=True); known = imports.names()
names = '#include <tmx/ppu.h>\nnamespace tmx::rt { const char* library_name(u32 n) { switch (n) {\n' + ''.join(f'case 0x{n:08X}: return "{x}";\n' for n, x in sorted(known.items())) + 'default: return ""; } } }\n'
if not (O / 'names.cpp').exists() or (O / 'names.cpp').read_text() != names: (O / 'names.cpp').write_text(names, newline='\n')
src = SRC.glob('*.cpp') + [Path(f'{K}/launcher/code/parts.cpp'), O / 'names.cpp', Path('build/made/game_text.cpp')]; libs = [p for l in G.libraries for p in sorted(Path('generated', l.name).glob('*.cpp'))]
flags = '-nologo -std:c++20 -O2 -Z7 -EHsc -W4 -Werror=return-type -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Wno-unused-function ' + ' '.join([f'-I{K}/runtime/include', f'-I{K}/third_party', f'-I{K}/third_party/fsr3/made', '-Ibuild/made', '-I.', *SRC.includes]) + ' ' + os.environ.get('TMX_FLAGS_MORE', '')
n = f'''ninja_required_version = 1.10
builddir = {O.as_posix()}
rule cc
  command = "{where.CLANG_CL}" {flags} -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule lib
  command = "{where.CLANG_CL}" -nologo -std:c++20 -O2 -arch:AVX2 -clang:-march=x86-64-v3 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -I{K}/runtime/include -Ibuild/made -w {os.environ.get('TMX_FLAGS_MORE', '')} -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule link
  command = "{where.LLD_LINK}" -nologo -out:$out @$out.rsp -debug -opt:ref -stack:67108864 {os.environ.get('TMX_LINK_MORE', '')} user32.lib gdi32.lib shell32.lib bcrypt.lib winhttp.lib
  rspfile = $out.rsp
  rspfile_content = $in_newline
'''
for s in src: n += f'build {B}/{s.stem}.obj: cc {s.as_posix().replace(":", "$:")}\n'
for s in libs: n += f'build {B}/{s.parent.name}_{s.stem}.obj: lib {s.as_posix()}\n'
lib = Path(os.environ.get('TMX_SPU_OUT', 'build/spu')) / 'spu.lib'; late = [f for f in Path('generated/spu').glob('*') if lib.exists() and f.suffix in ('.cpp', '.h') and f.stat().st_mtime > lib.stat().st_mtime]
if late: print(f'WARNING: {len(late)} files of the SPU programs are newer than {lib.as_posix()}, which is only linked here: tools/build_spu.py first, or the program runs OLD SPU code')
n += f'build {B}/tmx.exe: link ' + ' '.join([f'{B}/{s.stem}.obj' for s in src] + [f'{B}/{s.parent.name}_{s.stem}.obj' for s in libs]) + ''.join(f' {os.environ.get("TMX_GAME_OUT", "build/game")}/{Path(p.code).name}.lib' for p in G.programs) + f' {os.environ.get("TMX_SPU_OUT", "build/spu")}/spu.lib\n'
(O / 'build.ninja').write_text(n, newline='\n')
env = dict(os.environ)
if 'LIB' not in env:                                                  # lld-link finds the Windows libraries through the developer prompt's settings
    out = subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, text=True).stdout
    env.update(l.split('=', 1) for l in out.splitlines() if '=' in l)
for d in (Path(where.SHADER_TOOLS) / 'libshaderc_shared.dll',):          # the compiler for the game's shaders lies beside the program (Apache 2.0)
    if not (O / d.name).exists() and d.exists(): shutil.copy2(d, O / d.name)
if 'overlay_start' in (SRC / 'main.cpp').read_text('utf8'):          # launcher/connect.py was here: the performance overlay and the settings belong in too
    sys.exit(subprocess.call([sys.executable, f'{K}/launcher/build.py', 'developer', *(['--input-layer'] if (SRC / 'input.cpp').exists() else []), '--out', str(O), '--jobs', sys.argv[1] if len(sys.argv) > 1 else '16']))
sys.exit(subprocess.call([where.NINJA, '-f', O / 'build.ninja', '-j', sys.argv[1] if len(sys.argv) > 1 else '16', '-k', '0'], env=env))
