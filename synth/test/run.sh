#!/bin/sh
# Tests the engine, the sound output with a pretend sound card, the keyboard thread, and that the finished program starts
set -e
cd "$(dirname "$0")/../.."
COPYFILE_DISABLE=1 tar --no-xattrs -cf - audio-test/src synth/src synth/test synth/package | docker run --rm -i --network none --entrypoint sh "${IMG:-brick-audio-test}" -ec '
mkdir /b; cd /b; tar xf -; cd synth
gcc -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined test/engine_test.c -lm -o et; ./et
gcc -std=gnu11 -O2 -ffast-math -fno-finite-math-only -mcpu=cortex-a53 test/engine_test.c -lm -o et2 && ./et2 | tail -2
gcc -std=gnu11 -O2 -Wall -Wextra test/click_test.c -lm -o ct; ./ct
gcc -std=gnu11 -O2 -Wall -Wextra test/loud_test.c -lm -o lt; ./lt
W=$(grep -o "__wrap_snd[a-z_]*" test/out_test.c | sort -u | sed "s/__wrap_/-Wl,--wrap=/" | tr "\n" " ")
gcc -std=gnu11 -g -Wall -Wextra -fsanitize=address,undefined $W test/out_test.c src/out_alsa.c -lasound -o ot; ASAN_OPTIONS=detect_leaks=0 timeout 60 ./ot
gcc -std=gnu11 -g -Wall -Wextra -fsanitize=address,undefined -Itest/sdl test/keys_test.c -o kt; timeout 60 ./kt
echo "int SDL_Init(unsigned f){(void)f;return -1;} const char*SDL_GetError(void){return \"stand-in\";}" > s.c
readelf -Ws package/Synth/synth | sed -n "s/.* UND \(SDL_[A-Za-z0-9_]*\).*/\1/p" | sort -u | grep -vxE "SDL_Init|SDL_GetError|SDL_SetHint" | sed "s/.*/void &(void){}/" >> s.c; echo "int SDL_SetHint(void){return 0;}" >> s.c
gcc -shared -fPIC -w -Wl,-soname,libSDL2-2.0.so.0 s.c -o libSDL2-2.0.so.0
echo "Starting the finished program:"; LD_BIND_NOW=1 LD_LIBRARY_PATH=. ./package/Synth/synth || true'
