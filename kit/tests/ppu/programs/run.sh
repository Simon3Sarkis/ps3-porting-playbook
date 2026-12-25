#!/bin/bash
# C programs compiled for PowerPC and translated, against the same programs compiled for this PC: bash run.sh
K="$(realpath --relative-to=. "$(dirname "$0")/../../..")"; [ "$K" != . ] || { echo "start this in the folder of the game"; exit 2; }
CL="$(python -B "$K/tools/where.py" clang-cl | tr -d '\r')"; T=build/tests/programs; mkdir -p $T; set -e
cat > $T/ppc.sh <<'S'
[ -f $K/tests/ppu/programs/prog.c ] || exit 1; B=$(ls -d /usr/lib/llvm*/bin | tail -1); T=build/tests/programs; set -e
for o in O1 O2 O3; do
  $B/clang --target=powerpc64-unknown-linux -mcpu=970 -maltivec -mabi=elfv2 -$o -ffreestanding -fno-builtin -fno-jump-tables -ffp-contract=off -fno-pic -w -c $K/tests/ppu/programs/prog.c -o $T/$o.o
  $B/clang --target=powerpc64-unknown-linux -mcpu=970 -mabi=elfv2 -c $K/tests/ppu/programs/jump.s -o $T/jump.o
  $B/ld.lld -static -e t_crc --image-base=0x10000000 $T/$o.o $T/jump.o -o $T/$o.elf
  $B/llvm-nm $T/$o.elf | awk '$2 ~ /[Tt]/ {print $1, $3}' > $T/$o.names
done
S
wsl -d "$(python -B "$K/tools/where.py" wsl | tr -d '\r')" -- env K="$K" bash -s < $T/ppc.sh 2>&1 | tr -d '\0'
F="-nologo -O2 -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -I$K/runtime/include -w"
"$CL" $F -c "$K/tests/ppu/programs/prog.c" -Fo$T/native.obj
one() { ./build/tools/ppu.exe --elf $T/$1.elf $T/$1.names $T/$1 | grep -A4 -E "unsupported|setjmp"; mkdir -p $T/obj$1
  "$CL" $F -std:c++20 -EHsc "$K/tests/ppu/programs/main.cpp" $T/$1/ppu_*.cpp $T/native.obj -Fe$T/$1.exe -Fo$T/obj$1/ > /dev/null && $T/$1.exe $T/$1.elf $T/$1.names; }
for o in O1 O2 O3; do (set +e; one $o > $T/$o.log 2>&1; echo $? > $T/$o.rc) & done; wait
r=0; for o in O1 O2 O3; do echo "-- PowerPC compiled with $o"; cat $T/$o.log; [ "$(cat $T/$o.rc)" = 0 ] || r=1; done; exit $r
