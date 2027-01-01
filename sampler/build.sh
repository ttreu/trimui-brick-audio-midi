#!/bin/sh
# Builds the app for the Brick (Linux, aarch64) in a Docker image with gcc and libasound2-dev. Shares files with ../audio-test and ../synth.
set -e
cd "$(dirname "$0")"
IMG="${IMG:-brick-audio-test}"
cp ../audio-test/package/Audio-Test/usb-role.sh package/Sampler/
W=$(mktemp -d); mkdir -p "$W/sdl" "$W/audio-test" "$W/synth" "$W/sampler"
cp -RL "$(sdl2-config --prefix)/include/SDL2/." "$W/sdl/"; cp -R ../audio-test/src "$W/audio-test/"; cp -R ../synth/src "$W/synth/"; cp -R src "$W/sampler/"
COPYFILE_DISABLE=1 tar -C "$W" --no-xattrs -cf - . | docker run --rm -i --network none --entrypoint sh "$IMG" -ec '
mkdir /b; cd /b; tar xf -; T=/b/o; mkdir $T; cd sampler; A=../audio-test/src
F="-std=gnu11 -O2 -ffast-math -fno-finite-math-only -fno-tree-vectorize -mcpu=cortex-a53 -Wall -Wextra -Wno-format-truncation -fno-stack-protector -U_FORTIFY_SOURCE -I../sdl -D_GNU_SOURCE -D_REENTRANT -include $A/old-glibc.h"
exec 3>&1 1>&2
for f in src/main.c ../synth/src/out_alsa.c $A/audio_alsa.c $A/start.c; do gcc $F -fPIE -c $f -o $T/$(basename $f .c).o; done
nm -u $T/main.o | sed -n "s/.* \(SDL_[A-Za-z0-9_]*\)$/void \1(void){}/p" > $T/s.c
gcc -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 $T/s.c -o $T/libSDL2.so
gcc -pie -nostartfiles -s $T/start.o $T/main.o $T/out_alsa.o $T/audio_alsa.o -L$T -lSDL2 -lasound -lm -lpthread -Wl,--as-needed -o sampler
readelf -d sampler | grep NEEDED
echo "Newest glibc needed:"; readelf -V sampler | grep -o "GLIBC_[0-9.]*" | sort -Vu | tail -1
readelf -Ws sampler | grep -E "UND.*GLIBC_2\.(2[0-9]|3[0-9])" || true
tar cf - sampler >&3' | tar -C package/Sampler -xf -
rm -r "$W"
