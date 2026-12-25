#!/bin/bash
# bash tests/boot/run.sh [EVENTS] [SECONDS]: needs build/game/ppu.lib (tools/build_game.py)
cd "$(dirname "$0")/../.."; mkdir -p build/tests/boot; CL="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang-cl.exe"
"$CL" -nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -D_CRT_SECURE_NO_WARNINGS -Iruntime/include tests/boot/probe.cpp build/game/ppu.lib -Febuild/tests/boot/probe.exe -Fobuild/tests/boot/ -link -STACK:67108864 -OPT:REF || exit 2
./build/tests/boot/probe.exe exe/v106/EBOOT.elf ${1:-400} ${2:-20}
