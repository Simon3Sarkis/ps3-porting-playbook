#!/bin/bash
# Builds the PPU translator into build/tools of the game. Start it in the folder of the game: bash ../kit/build_tools.sh
K="$(realpath --relative-to=. "$(dirname "$0")")"; [ "$K" != . ] || { echo "start this in the folder of the game"; exit 2; }
mkdir -p build/tools; CL="$(python -B "$K/tools/where.py" clang-cl | tr -d '\r')"
"$CL" -nologo -std:c++20 -O2 -EHsc -W4 -D_CRT_SECURE_NO_WARNINGS "$K/tools/ppu/main.cpp" "$K/tools/ppu/analyze.cpp" "$K/tools/ppu/emit.cpp" "$K/tools/ppu/scratch.cpp" -Febuild/tools/ppu.exe -Fobuild/tools/
