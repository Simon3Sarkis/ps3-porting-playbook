#!/bin/bash
# pack_films.sh ARCHIVE OUT     the film library that goes along with a game: libavcodec and libavutil 4.4 (LGPL 2.1), built from ffmpeg-4.4.tar.xz, with every decoder that the players in runtime/linux ask for. OUT has to be new.
#                               The archive goes into the package too: the licence asks for the sources
# pack_films.sh --check FOLDER  does the library in FOLDER know all of them? Call this in every packing: a library with H.264 alone stopped a released game at its first film on every Linux but SteamOS, whose own library knows more
# (it looks for the decoders' own names: the names of the formats stand in every libavcodec, also in one that cannot play them)
# Begin a build inside a virtual PC through the queue of builds (low.py)
set -e; NEED=(h264 mpeg4 mp3float mp3)      # movie_decoder.inl: H.264; film_decoder.inl: MPEG-4 part 2 and MP3. A new player with another format: add it here and in check
check() { local f="$1/libavcodec.so.62" bad=0 x; [ -f "$f" ] && [ -f "$1/libavutil.so.56" ] || { echo "NOT RIGHT: no film library in $1"; return 1; }
  for x in 'H264 Decoder' 'MPEG4 Video Decoder' mp3float; do LC_ALL=C grep -aqF "$x" "$f" || { echo "NOT RIGHT: the film library does not know $x"; bad=1; }; done; [ $bad = 0 ] && echo "the film library knows H.264, MPEG-4 part 2 and MP3"; return $bad; }
[ "$1" = --check ] && { check "$2"; exit $?; }
A="$1"; O="$2"; [ -f "$A" ] && [ -n "$O" ] && [ ! -e "$O" ] || { echo "pack_films.sh ARCHIVE OUT: the archive has to be there, OUT has to be new"; exit 1; }
A="$(readlink -f "$A")"; mkdir -p "$O"; O="$(readlink -f "$O")"; B="$(mktemp -d)"; trap 'rm -rf "$B"' EXIT; tar -xJf "$A" -C "$B"; cd "$B"
./configure --cc="${CC:-clang}" --disable-everything --disable-programs --disable-doc --disable-static --enable-shared --disable-autodetect --disable-network --disable-avdevice --disable-avformat --disable-avfilter --disable-swresample --disable-swscale --disable-postproc "${NEED[@]/#/--enable-decoder=}" --disable-debug > conf.txt 2>&1 || { tail -n 5 conf.txt; exit 1; }
grep -q '^License: LGPL' conf.txt || { echo "NOT RIGHT: the licence is not LGPL"; exit 1; }
nice -n 10 make -j"${JOBS:-8}" > make.txt 2>&1 || { tail -n 12 make.txt; exit 1; }
for l in avcodec:62 avutil:56; do n=${l%:*}; cp "$(readlink -f lib$n/lib$n.so)" "$O/lib$n.so.${l#*:}"; strip --strip-unneeded "$O/lib$n.so.${l#*:}"; done
check "$O"; ls -la "$O"
