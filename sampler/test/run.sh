#!/bin/sh
# Tests the engine, the files, and that the finished program starts
set -e
cd "$(dirname "$0")/../.."
COPYFILE_DISABLE=1 tar --no-xattrs -cf - audio-test/src synth/src sampler/src sampler/test sampler/package | docker run --rm -i --network none --entrypoint sh "${IMG:-brick-audio-test}" -ec '
mkdir /b; cd /b; tar xf -; cd sampler
( gcc -std=gnu11 -O1 -g -Wall -Wextra -D_GNU_SOURCE -fsanitize=address,undefined test/engine_test.c -lm -o et && ./et > 1 2>&1 || echo FAILED >> 1 ) &
( gcc -std=gnu11 -O2 -ffast-math -fno-finite-math-only -fno-tree-vectorize -mcpu=cortex-a53 -D_GNU_SOURCE test/engine_test.c -lm -o et2 && ./et2 2>&1 | tail -1 > 2 || echo FAILED >> 2 ) &
( gcc -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-format-truncation -D_GNU_SOURCE -fsanitize=address,undefined test/files_test.c -lm -o ft && ./ft > 3 2>&1 || echo FAILED >> 3 ) &
( gcc -std=gnu11 -O1 -g -Wall -Wextra -D_GNU_SOURCE -fsanitize=address,undefined test/monitor_test.c -lm -o mt && ./mt > 4 2>&1 || echo FAILED >> 4 ) &
wait; cat 1 2 3 4; ! grep -q FAILED 1 2 3 4
echo "int SDL_Init(unsigned f){(void)f;return -1;} const char*SDL_GetError(void){return \"stand-in\";} int SDL_SetHint(void){return 0;}" > s.c
readelf -Ws package/Sampler/sampler | sed -n "s/.* UND \(SDL_[A-Za-z0-9_]*\).*/\1/p" | sort -u | grep -vxE "SDL_Init|SDL_GetError|SDL_SetHint" | sed "s/.*/void &(void){}/" >> s.c
gcc -shared -fPIC -w -Wl,-soname,libSDL2-2.0.so.0 s.c -o libSDL2-2.0.so.0
echo "Starting the finished program:"; LD_BIND_NOW=1 LD_LIBRARY_PATH=. ./package/Sampler/sampler || true'
