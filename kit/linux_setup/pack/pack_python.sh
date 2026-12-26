#!/bin/bash
# pack_python.sh OUT     Python 3.12 of this Linux, only what the setup and the translators need, with its libraries (not the C library). OUT has to be new
set -e; cd "$(dirname "$0")"; O="$1"; [ -n "$O" ] && [ ! -e "$O" ] || { echo "OUT has to be a new folder"; exit 1; }; S=/usr/lib/python3.12; mkdir -p "$O/bin" "$O/lib/python3.12/lib-dynload"
tar -h -C $S --exclude=__pycache__ --exclude=test --exclude=idlelib --exclude=tkinter --exclude=ensurepip --exclude=lib2to3 --exclude=turtledemo --exclude=pydoc_data --exclude='config-*' --exclude=lib-dynload --exclude=distutils --exclude=unittest --exclude=sqlite3 --exclude=wsgiref --exclude=xmlrpc --exclude=curses --exclude=dbm --exclude=sitecustomize.py --exclude=EXTERNALLY-MANAGED --exclude='turtle.py' -cf - . | tar -C "$O/lib/python3.12" -xf -
for m in _ctypes _ssl _hashlib _json _queue _contextvars _multiprocessing _posixshmem; do f=$S/lib-dynload/$m.cpython-312-x86_64-linux-gnu.so; [ -f "$f" ] && cp "$f" "$O/lib/python3.12/lib-dynload/"; done
for f in /usr/bin/python3.12 "$O"/lib/python3.12/lib-dynload/*.so; do ldd "$f" | awk '$3 ~ /^\// {print $3}'; done | sort -u | grep -vE '/(libc|libm|ld-linux.*)\.so' | while read l; do cp -L "$l" "$O/lib/"; done
strip --strip-unneeded -o "$O/bin/python3" /usr/bin/python3.12; chmod +x "$O/bin/python3"; du -sh "$O"; ls "$O/lib" "$O/lib/python3.12/lib-dynload"
LD_LIBRARY_PATH="$O/lib" PYTHONHOME="$PWD/$O" "$O/bin/python3" -B -c 'import sys, json, zlib, ctypes, ssl, hashlib, urllib.request, concurrent.futures, tempfile, fcntl; print(sys.version, ssl.OPENSSL_VERSION, sys.path)'
