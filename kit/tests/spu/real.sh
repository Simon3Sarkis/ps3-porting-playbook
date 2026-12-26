#!/bin/bash
# The game's own SPU code, translated against interpreted, with the AVX-512 programs (where the processor has it) and with the AVX2 ones:
# bash tests/spu/real.sh [SEED]        needs build/spu_every/spu.lib (TMX_OUT=build/spu_every TMX_FLAGS=-DTMX_SPU_EVERY_CHANNEL python tools/build_spu.py)
K="$(realpath --relative-to=. "$(dirname "$0")/../..")"; [ "$K" != . ] || { echo "start this in the folder of the game"; exit 2; }
CL="$(python -B "$K/tools/where.py" clang-cl | tr -d '\r')"; T=build/tests/spu/real; mkdir -p $T
MSYS_NO_PATHCONV=1 "$CL" -nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS "-DTMX_SPU_EVERY_CHANNEL "-I$K/runtime/include" "$K/tests/spu/real.cpp" build/spu_every/spu.lib -Fe$T/real.exe -Fo$T/ -link -STACK:33554432 || exit 2
N=16; e=0
for n in 0 1; do
    [ $n = 1 ] && export TMX_SPU_NARROW=1; rm -f $T/[0-9]*.txt $T/[0-9]*.rc; echo "$([ $n = 1 ] && echo AVX2 || echo best):"
    for p in $(seq 0 $((N-1))); do (timeout 160 $T/real.exe exe/game/spu $p $N ${1:-1} > $T/$p.txt 2>&1; echo $? > $T/$p.rc) & done; wait
    cat $T/[0-9]*.txt | grep -v ^entries | head -${LINES_MAX:-20}; for p in $(seq 0 $((N-1))); do r=$(cat $T/$p.rc); [ $r = 0 ] || { echo "part $p ended with $r"; e=1; }; done
    cat $T/[0-9]*.txt | awk -v N=$N '/^entries/ {e+=$2; c+=$4; r+=$6; f+=$8; i+=$10; if ($12>l) l=$12; d+=$14; o+=$16; n++} END {print n " parts: " e " entry points, " c " compared, " f " of " r " runs finished, " i " instructions, longest " l ", " d+0 " different, " o " left out because they overwrote code"; exit d>0 || n<N}' || e=1
done; exit $e
