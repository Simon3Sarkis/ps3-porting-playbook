#!/bin/bash
# play.sh [DATA] [for the game ..]    starts the installed game. DATA: the folder in which it was made; RecompLauncher always names it. Without it (by hand, in a terminal) the game is looked for:
# the installation that this file lies in, what RecompLauncher has made beside this download, then every place that the setup knows (desk.finished)
H=$(dirname "$(readlink -f "$0")"); D=
whole() { [ -f "$1/start.sh" ] && [ -f "$1/files.json" ]; }
ours() {                                                               # is it this game that lies there? Two ports may have been unpacked into one folder. The list of an installation names its program; of an older list without the name the setup knows it
  local p; p=$(sed -n 's/^.*"program": *"\([^"]*\)".*$/\1/p' "$1/files.json" | head -n 1)
  if [ -n "$p" ]; then grep -qF -e "'$p'" -e "\"$p\"" "$H/game/game.py"; else bash "$H/setup.sh" --ours "$1" > /dev/null 2>&1; [ $? -ne 3 ]; fi
}
go() { D=$1; shift; exec bash "$D/start.sh" "$@"; }                    # through bash: some programs for archives and drives lose the mark of a program
case "$1" in
  ''|-*) [ $# -gt 0 ] && [ -z "$1" ] && shift; for q in "${H%/*}" "${H%/*}/recompdata"; do whole "$q" && ours "$q" && go "$q" "$@"; done
    D=$(bash "$H/setup.sh" --where) && whole "$D" && go "$D" "$@"
    echo "The installed game was not found. Start the setup: $H/setup.sh. If the game is installed already, name its folder: play.sh \"FOLDER\"" >&2
    [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && exec bash "$H/setup.sh"; exit 2;;
  *) D=${1%/}; shift; case "$D" in /*) ;; *) D="$PWD/$D";; esac; if whole "$D"; then ours "$D" && go "$D" "$@"; echo "Another game is installed in this folder, and it was not started: $D" >&2; exit 2; fi
    echo "The game has not been set up yet, or files of it are missing. Set it up in RecompLauncher, or with $H/setup.sh. Looked in: $D" >&2; exit 2;;
esac
