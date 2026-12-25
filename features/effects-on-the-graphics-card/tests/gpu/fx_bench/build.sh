#!/bin/bash
# in WSL: build.sh TREE_BEFORE OUT     (from the tree with the new version)
C="/usr/lib/llvm-20/bin/clang++ -std=c++20 -O2 -g1 -fms-extensions -stdlib=libc++ -march=haswell -w -Iruntime/linux/include -Ithird_party -Itests/gpu/fx_bench"; O=$2; B=$1/runtime/src; mkdir -p "$O"; set -e
one() { local n=$1 s=$2; shift 2; nice -n 15 $C "$@" -c "$s" -o "$O/$n.o"; }
for f in passes passes_a passes_b; do one b_$f "$B/$f.cpp" -Dpost=post_before "-I$B" & s=runtime/src/$f.cpp; [ $f = passes ] && [ -n "$3" ] && s=$3; one a_$f "$s" -Iruntime/src & done
one b_side tests/gpu/fx_bench/side.cpp -Dpost=post_before -DSIDE=before -DSIDE_NS=before_ "-I$B" & one a_side tests/gpu/fx_bench/side.cpp -DSIDE=after -DSIDE_NS=after_ -Iruntime/src & one main tests/gpu/fx_bench/main.cpp -Iruntime/src & 
nice clang++ -O2 -c tests/gpu/fx_bench/words.cpp -o "$O/words.o" 2>/dev/null || /usr/lib/llvm-20/bin/clang++ -O2 -stdlib=libc++ -c tests/gpu/fx_bench/words.cpp -o "$O/words.o"
for j in $(jobs -p); do wait $j; done
/usr/lib/llvm-20/bin/clang++ -stdlib=libc++ -static-libstdc++ -static-libgcc -fuse-ld=/usr/lib/llvm-20/bin/ld.lld -o "$O/fx_bench" "$O"/*.o /usr/lib/llvm-20/lib/libc++abi.a -lpthread -ldl -lm && ls -la "$O/fx_bench"
