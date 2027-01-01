#!/bin/sh
# Test the ALSA layer, MIDI and port switch, and check that the finished program starts
set -e
cd "$(dirname "$0")/.."
COPYFILE_DISABLE=1 tar --no-xattrs -cf - src test package | docker run --rm -i --network none --entrypoint sh "${IMG:-brick-audio-test}" -ec '
mkdir /b; cd /b; tar xf -; cp test/asound.conf /etc/asound.conf
W=$(grep -o "__wrap_snd[a-z_]*" test/alsa_test.c | sort -u | sed "s/__wrap_/-Wl,--wrap=/" | tr "\n" " ")
gcc -std=gnu11 -g -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined -DPROC_ASOUND=\"/tmp/pa\" $W test/alsa_test.c src/audio_alsa.c -lasound -lm -o t
ASAN_OPTIONS=detect_leaks=0 timeout 60 ./t; cat /tmp/r2.txt
W=$(grep -o "__wrap_snd[a-z_]*" test/start_test.c | sort -u | sed "s/__wrap_/-Wl,--wrap=/" | tr "\n" " ")
gcc -std=gnu11 -g -Wall -Wextra -fsanitize=address,undefined $W test/start_test.c src/audio_alsa.c -lasound -lm -o st; ASAN_OPTIONS=detect_leaks=0 timeout 60 ./st
sh test/role_test.sh
gcc -std=gnu11 -g -Wall -Wextra -fsanitize=address,undefined test/midi_test.c -o mt; ASAN_OPTIONS=detect_leaks=0 timeout 60 ./mt 2>/dev/null
echo "int SDL_Init(unsigned f){(void)f;return -1;} const char*SDL_GetError(void){return \"stand-in\";}" > s.c
readelf -Ws package/Audio-Test/audiotest | sed -n "s/.* UND \(SDL_[A-Za-z0-9_]*\).*/\1/p" | sort -u | grep -vxE "SDL_Init|SDL_GetError" | sed "s/.*/void &(void){}/" >> s.c
gcc -shared -fPIC -w -Wl,-soname,libSDL2-2.0.so.0 s.c -o libSDL2-2.0.so.0
echo "Starting the finished program:"; LD_BIND_NOW=1 LD_LIBRARY_PATH=. ./package/Audio-Test/audiotest || true'
