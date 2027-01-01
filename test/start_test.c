// Mimics the buffer of a real card (5760 frames, period 1440, starts only when the buffer is full).
// This is how a bug on the Brick showed up: playback never started.
#include "../src/audio.h"
#include <alsa/asoundlib.h>
#include <assert.h>
static int fill, run, starts; static char dummy;
int __wrap_snd_pcm_open(snd_pcm_t **p, const char *n, snd_pcm_stream_t s, int m) { (void)n; (void)s; (void)m; *p = (void *)&dummy; return 0; }
int __wrap_snd_pcm_close(snd_pcm_t *p) { (void)p; return 0; }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { (void)p; return 0; }
int __wrap_snd_pcm_set_params(snd_pcm_t *p, snd_pcm_format_t f, snd_pcm_access_t a, unsigned c, unsigned r, int s, unsigned l) { (void)p; (void)f; (void)a; (void)c; (void)r; (void)s; (void)l; return 0; }
int __wrap_snd_pcm_start(snd_pcm_t *p) { (void)p; run = 1; starts++; return 0; }
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { (void)p; return run ? SND_PCM_STATE_RUNNING : SND_PCM_STATE_PREPARED; }
int __wrap_snd_pcm_wait(snd_pcm_t *p, int ms) { (void)p; (void)ms; if (run) fill = fill > 1440 ? fill - 1440 : 0; return 5760 - fill >= 1440; }
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *b, snd_pcm_uframes_t n) {
    (void)p; (void)b; int k = 5760 - fill; if (!k) return -EAGAIN; if ((int)n < k) k = (int)n; fill += k; if (fill == 5760) run = 1; return k;
}
int main(void) {
    Dev d = {0}; char err[96]; static int16_t b[1024]; void *h = au_open(&d, 0, err, sizeof err); int put = 0, z = 0;
    while (put < 72000 && z < 200) { int n = au_write(h, b, 512); assert(n >= 0); if (!n) z++; else put += n; if (!n && !run) break; }
    printf("written %d of 72000, waits %d\n", put, z); au_close(h);
    if (put < 72000) { puts("FAILED: playback does not start"); return 1; }
    puts("START OK"); return 0;
}
