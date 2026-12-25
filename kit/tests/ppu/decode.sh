# usage, in build/tests: wsl bash -s < decode.sh with words (hex) in words.txt; writes words.dis, one line per word
[ -f words.txt ] || exit 1; B=$(ls -d /usr/lib/llvm*/bin | tail -1)
split -n l/16 words.txt /tmp/tmw.
for f in /tmp/tmw.??; do (sed -E 's/^(..)(..)(..)(..).*/0x\1 0x\2 0x\3 0x\4/' $f | $B/llvm-mc -disassemble -triple=powerpc64-unknown-linux -mcpu=970 -mattr=+altivec,+ldbrx 2>$f.err | grep -v '^\s*\.text' > $f.dis) & done; wait
cat /tmp/tmw.??.dis > words.dis; cat /tmp/tmw.??.err | grep -c warning; wc -l words.txt words.dis; rm -f /tmp/tmw.*
