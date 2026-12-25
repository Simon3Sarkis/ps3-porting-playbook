#!/bin/bash
# Control flow on hand-made programs, with the AVX-512 programs (where the processor has it) and with the AVX2 ones: bash tests/spu/flow.sh        needs build/spu/spu.lib
cd "$(dirname "$0")/../.."; T=build/tests/spu/flow; mkdir -p $T; CL="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang-cl.exe"
MSYS_NO_PATHCONV=1 "$CL" -nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Iruntime/include tests/spu/flow.cpp build/spu/spu.lib -Fe$T/flow.exe -Fo$T/ -link -STACK:33554432 || exit 2
e=0; for n in 0 1; do [ $n = 1 ] && export TMX_SPU_NARROW=1; timeout 60 $T/flow.exe > $T/$n.txt; r=$?; [ $r = 0 ] || e=1; grep WRONG $T/$n.txt; echo "$([ $n = 1 ] && echo AVX2 || echo 'best '): $(grep -c right $T/$n.txt) right, $(grep -c WRONG $T/$n.txt) wrong, exit $r"; done; exit $e
