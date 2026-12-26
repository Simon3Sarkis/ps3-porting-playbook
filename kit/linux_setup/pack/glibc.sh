#!/bin/bash
# glibc.sh FILE ..   the newest version of each system library that a program asks for
for f in "$@"; do echo "$(basename $f): $(objdump -T "$f" 2>/dev/null | grep -oE '(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -uV | awk -F_ '{m[$1]=$0} END{for(k in m) printf "%s ",m[k]}')"; done
