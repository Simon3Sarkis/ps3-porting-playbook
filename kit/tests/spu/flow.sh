#!/bin/bash
# Control flow on hand-made programs, with the AVX-512 programs (where the processor has it) and with the AVX2 ones: bash tests/spu/flow.sh        needs build/spu/spu.lib
K="$(realpath --relative-to=. "$(dirname "$0")/../..")"; [ "$K" != . ] || { echo "start this in the folder of the game"; exit 2; }
CL="$(python -B "$K/tools/where.py" clang-cl | tr -d '\r')"; T=build/tests/spu/flow; mkdir -p $T
MSYS_NO_PATHCONV=1 "$CL" -nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS "-I$K/runtime/include" "$K/tests/spu/flow.cpp" build/spu/spu.lib -Fe$T/flow.exe -Fo$T/ -link -STACK:33554432 || exit 2
e=0; for n in 0 1; do [ $n = 1 ] && export TMX_SPU_NARROW=1; timeout 60 $T/flow.exe > $T/$n.txt; r=$?; [ $r = 0 ] || e=1; grep WRONG $T/$n.txt; echo "$([ $n = 1 ] && echo AVX2 || echo 'best '): $(grep -c right $T/$n.txt) right, $(grep -c WRONG $T/$n.txt) wrong, exit $r"; done; exit $e
