#!/bin/sh
# Builds the app for the Brick (Linux, aarch64) in a Docker image with gcc and libasound2-dev.
# SDL2 comes from the Brick itself, an empty stand-in with the same names is enough here.
# Files go in and out through tar, no folder is mounted.
set -e
cd "$(dirname "$0")"
IMG="${IMG:-brick-audio-test}"
W=$(mktemp -d); mkdir "$W/sdl"
cp -RL "$(sdl2-config --prefix)/include/SDL2/." "$W/sdl/"; cp -R src test "$W/"
COPYFILE_DISABLE=1 tar -C "$W" --no-xattrs -cf - . | docker run --rm -i --network none --entrypoint sh "$IMG" -ec '
mkdir /b; cd /b; tar xf -; T=/b/o; mkdir $T
F="-std=gnu11 -O2 -fno-tree-vectorize -Wall -Wextra -Wno-format-truncation -fno-stack-protector -U_FORTIFY_SOURCE -Isdl -Isrc -D_REENTRANT"
exec 3>&1 1>&2
for f in main audio_alsa start; do gcc $F -fPIE -c src/$f.c -o $T/$f.o; done
nm -u $T/main.o | sed -n "s/.* \(SDL_[A-Za-z0-9_]*\)$/void \1(void){}/p" > $T/s.c
gcc -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 $T/s.c -o $T/libSDL2.so
gcc -pie -nostartfiles -s $T/start.o $T/main.o $T/audio_alsa.o -L$T -lSDL2 -lasound -lm -Wl,--as-needed -o audiotest
readelf -d audiotest | grep NEEDED
echo "Newest glibc needed:"; readelf -V audiotest | grep -o "GLIBC_[0-9.]*" | sort -Vu | tail -1
tar cf - audiotest >&3' | tar -C package/Audio-Test -xf -
rm -r "$W"
