#!/bin/bash
# pack_llvm.sh OUT    clang and lld of this Linux, with every library of theirs but the C library, into OUT (bin, lib, lib/clang/20/include)
set -e; O="$1"; R=/usr/lib/llvm-20; rm -rf "$O"; mkdir -p "$O/bin" "$O/lib/clang/20"; T=$(mktemp -d); trap 'rm -rf $T' EXIT
cp $R/bin/clang-20 $T/clang; cp $R/bin/lld $T/lld
for f in $R/bin/clang-20 $R/bin/lld; do ldd $f | awk '$3 ~ /^\// {print $3}'; done | sort -u | grep -vE '/(libc|libm|ld-linux.*|libdl|libpthread|librt)\.so' | while read l; do cp -L "$l" "$T/$(basename "$l")"; done
strip --strip-unneeded $T/* 2> /dev/null || true
cp $T/clang $T/lld "$O/bin/"; cp $T/*.so* "$O/lib/"; cp -r $R/lib/clang/20/include "$O/lib/clang/20/"; du -sh "$O"; ls -la "$O/lib" "$O/bin"
