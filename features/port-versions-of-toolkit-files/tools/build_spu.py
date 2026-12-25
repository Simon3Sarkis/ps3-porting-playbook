"""Compiles generated/spu into build/spu/spu.lib: python tools/build_spu.py [JOBS]    (translate first: python tools/spu/translate.py exe/v106/spu exe/fw492/spu generated/spu)
TMX_GEN, TMX_OUT, TMX_INC, TMX_RUN: other places for the generated code, the objects, the headers and spu_run.cpp. TMX_FLAGS: more compiler options. TMX_WIDE=0: without the AVX-512 build
of the programs (spu.h, SPU_ISA)"""
import os, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; os.chdir(R); E = os.environ.get
VS = Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'); LLVM = VS / r'VC\Tools\Llvm\x64\bin'; q = lambda p: Path(p).as_posix().replace(':', '$:').replace(' ', '$ ')
O = Path(E('TMX_OUT', 'build/spu')); O.mkdir(parents=True, exist_ok=True); src = sorted(Path(E('TMX_GEN', 'generated/spu')).glob('*.cpp')) + [Path(E('TMX_RUN', 'runtime/src/spu_run.cpp'))]
INC = E('TMX_INC', 'runtime/include'); INC = f'"-I{INC}"' if ' ' in INC else f'-I{INC}'
flags = ('' if E('TMX_WIDE', '1') != '0' else '-DTMX_SPU_ONLY_NARROW ') + f'-nologo -std:c++20 -O2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Wno-unused-label {INC} {E("TMX_FLAGS", "")}'
n = f'''builddir = {q(O)}
rule cc
  command = "{LLVM / 'clang-cl.exe'}" {flags} $isa -c $in -Fo$out -showIncludes
  deps = msvc
  description = $in
rule lib
  command = "{LLVM / 'llvm-lib.exe'}" -nologo -out:$out @$out.rsp
  rspfile = $out.rsp
  rspfile_content = $in_newline
'''
WIDE = E('TMX_WIDE', '1') != '0'; wide = [s for s in src if WIDE and s.stem[0] == 'p' and s.stem[1].isdigit()]; objs = [f'{q(O)}/obj/{s.stem}.obj' for s in src] + [f'{q(O)}/obj/{s.stem}w.obj' for s in wide]
for s in wide: n += f'build {q(O)}/obj/{s.stem}w.obj: cc {q(s)}\n  isa = -clang:-march=x86-64-v4 -clang:-mavx512vbmi -clang:-mprefer-vector-width=256\n'
for s in src: n += f'build {q(O)}/obj/{s.stem}.obj: cc {q(s)}\n  isa = -arch:AVX2\n'
n += f'build {q(O)}/spu.lib: lib ' + ' '.join(objs) + '\n'; (O / 'build.ninja').write_text(n, newline='\n')
sys.exit(subprocess.call([VS / r'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe', '-f', O / 'build.ninja', '-j', sys.argv[1] if len(sys.argv) > 1 else '20', '-k', '10']))
