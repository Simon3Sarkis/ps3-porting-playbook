#!/bin/bash
# The setup: our own Python runs engine/app.py. Nothing of the system is used but the C library; no administrator, nothing outside of the game's folder but the entries in the menu and in Steam
H=$(dirname "$(readlink -f "$0")"); P="$H/python"
say() { echo "$1" >&2; for t in "kdialog --error" "zenity --error --text" "xmessage" "notify-send"; do command -v ${t%% *} > /dev/null && { $t "$1" 2> /dev/null; break; }; done; exit 1; }
[ "$(uname -m)" = x86_64 ] || say "This needs a 64 bit PC (x86_64)."
for f in python/bin/python3 tools/ppu/ppu llvm/bin/clang llvm/bin/lld window; do [ -e "$H/$f" ] || say "The download is not complete: $f is missing. Unpack it once more, all of it."; [ -x "$H/$f" ] || chmod +x "$H/$f" 2> /dev/null; done
E=$(LD_LIBRARY_PATH="$P/lib" PYTHONHOME="$P" "$P/bin/python3" -B -c 'import zlib, ctypes, ssl' 2>&1) || case "$E" in *GLIBC*) say "This Linux is too old: glibc 2.38 or newer is needed (SteamOS 3.7, Ubuntu 24.04, Fedora 39, Debian 13 or newer).";; *ermission*) say "Programs may not be started from this drive. Copy the folder to the device itself, for example into your home folder.";; *"No module"*) say "The download was not unpacked completely, files of the setup are missing. Delete the unpacked folder and unpack the download once more, in a terminal: tar xzf NAME-OF-THE-DOWNLOAD.tar.gz";; *) say "The setup cannot start: $E";; esac
export PORT_LD="$LD_LIBRARY_PATH" PORT_PRELOAD="$LD_PRELOAD" PORT_PYTHON="$P"; unset LD_PRELOAD      # Steam gives its games libraries of its own; they are for the game, not for the setup, and desk.outside() gives them back
exec env LD_LIBRARY_PATH="$P/lib" PYTHONHOME="$P" "$P/bin/python3" -B -s -X utf8 "$H/engine/app.py" "$@"
