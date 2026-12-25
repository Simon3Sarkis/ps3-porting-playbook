#!/bin/bash
# bash tests/boot/run.sh [EVENTS] [SECONDS]: needs build/game/ppu.lib (tools/build_game.py)
K="$(realpath --relative-to=. "$(dirname "$0")/../..")"; [ "$K" != . ] || { echo "start this in the folder of the game"; exit 2; }
CL="$(python -B "$K/tools/where.py" clang-cl | tr -d '\r')"; mkdir -p build/tests/boot
python -B "$K/tools/game_file.py" made || exit 2
"$CL" -nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS "-I$K/runtime/include" "-I$K/runtime/src" "$K/tests/boot/probe.cpp" "$K/runtime/src/game_file.cpp" build/made/game_text.cpp build/game/ppu.lib -Febuild/tests/boot/probe.exe -Fobuild/tests/boot/ -link -STACK:67108864 -OPT:REF || exit 2
./build/tests/boot/probe.exe exe/game/EBOOT.elf ${1:-400} ${2:-20}
