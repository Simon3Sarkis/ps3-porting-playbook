"""Compiles generated/ppu into build/game/ppu.lib: python tools/build_game.py [JOBS]    (translate first: build/tools/ppu.exe exe/v106/EBOOT.elf generated/ppu)"""
import os, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; os.chdir(R); VS = Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools')
LLVM = VS / r'VC\Tools\Llvm\x64\bin'; NINJA = VS / r'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
O = Path('build/game'); O.mkdir(parents=True, exist_ok=True); src = sorted(Path('generated/ppu').glob('ppu_*.cpp'))
flags = '-nologo -std:c++20 -O2 -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -Iruntime/include'
n = f'''ninja_required_version = 1.10
builddir = build/game
rule cc
  command = "{LLVM / 'clang-cl.exe'}" {flags} -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule lib
  command = "{LLVM / 'llvm-lib.exe'}" -nologo -out:$out @$out.rsp
  rspfile = $out.rsp
  rspfile_content = $in_newline
'''
for s in src: n += f'build build/game/ppu/{s.stem}.obj: cc {s.as_posix()}\n'
n += 'build build/game/ppu.lib: lib ' + ' '.join(f'build/game/ppu/{s.stem}.obj' for s in src) + '\n'
(O / 'build.ninja').write_text(n, newline='\n')
sys.exit(subprocess.call([NINJA, '-f', O / 'build.ninja', '-j', sys.argv[1] if len(sys.argv) > 1 else '24', '-k', '20']))
