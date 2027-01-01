// Pretend sound card: plays back while we wait, with one dropout and unplugging at the end
#include "../src/out.h"
#include <alsa/asoundlib.h>
#include <assert.h>
static int fill, run, xrun, gone, opens, busy; static snd_pcm_uframes_t P, B; static char dummy, hwname[64];
int __wrap_snd_pcm_open(snd_pcm_t **p, const char *n, snd_pcm_stream_t s, int m) { (void)m; assert(s == SND_PCM_STREAM_PLAYBACK); opens++; snprintf(hwname, 64, "%s", n); if (busy && strstr(n, "audiocodec")) return -EBUSY; *p = (void *)&dummy; return 0; }
int __wrap_snd_pcm_close(snd_pcm_t *p) { assert((void *)p == (void *)&dummy); opens--; return 0; }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { (void)p; return 0; }
int __wrap_snd_pcm_hw_params_any(snd_pcm_t *p, snd_pcm_hw_params_t *h) { (void)p; (void)h; return 0; }
int __wrap_snd_pcm_hw_params_set_access(snd_pcm_t *p, snd_pcm_hw_params_t *h, snd_pcm_access_t a) { (void)p; (void)h; (void)a; return 0; }
int __wrap_snd_pcm_hw_params_set_format(snd_pcm_t *p, snd_pcm_hw_params_t *h, snd_pcm_format_t a) { (void)p; (void)h; (void)a; return 0; }
int __wrap_snd_pcm_hw_params_set_channels(snd_pcm_t *p, snd_pcm_hw_params_t *h, unsigned a) { (void)p; (void)h; (void)a; return 0; }
int __wrap_snd_pcm_hw_params_set_rate_near(snd_pcm_t *p, snd_pcm_hw_params_t *h, unsigned *a, int *d) { (void)p; (void)h; (void)a; (void)d; return 0; }
int __wrap_snd_pcm_hw_params_set_period_size_near(snd_pcm_t *p, snd_pcm_hw_params_t *h, snd_pcm_uframes_t *a, int *d) { (void)p; (void)h; (void)d; P = *a; return 0; }
int __wrap_snd_pcm_hw_params_set_buffer_size_near(snd_pcm_t *p, snd_pcm_hw_params_t *h, snd_pcm_uframes_t *a) { (void)p; (void)h; B = *a; return 0; }
int __wrap_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h) { (void)p; (void)h; return 0; }
int __wrap_snd_pcm_hw_params_get_period_size(const snd_pcm_hw_params_t *h, snd_pcm_uframes_t *a, int *d) { (void)h; (void)d; *a = P; return 0; }
int __wrap_snd_pcm_hw_params_get_buffer_size(const snd_pcm_hw_params_t *h, snd_pcm_uframes_t *a) { (void)h; *a = B; return 0; }
int __wrap_snd_pcm_sw_params_current(snd_pcm_t *p, snd_pcm_sw_params_t *h) { (void)p; (void)h; return 0; }
int __wrap_snd_pcm_sw_params_set_start_threshold(snd_pcm_t *p, snd_pcm_sw_params_t *h, snd_pcm_uframes_t a) { (void)p; (void)h; (void)a; return 0; }
int __wrap_snd_pcm_sw_params_set_avail_min(snd_pcm_t *p, snd_pcm_sw_params_t *h, snd_pcm_uframes_t a) { (void)p; (void)h; (void)a; return 0; }
int __wrap_snd_pcm_sw_params(snd_pcm_t *p, snd_pcm_sw_params_t *h) { (void)p; (void)h; return 0; }
int __wrap_snd_pcm_start(snd_pcm_t *p) { (void)p; run = 1; return 0; }
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { (void)p; return run ? SND_PCM_STATE_RUNNING : SND_PCM_STATE_PREPARED; }
snd_pcm_sframes_t __wrap_snd_pcm_avail_update(snd_pcm_t *p) { (void)p; if (gone) return -ENODEV; if (xrun) return -EPIPE; return (int)B - fill; }
int __wrap_snd_pcm_wait(snd_pcm_t *p, int ms) { (void)p; (void)ms; if (run) fill = fill > (int)P ? fill - (int)P : 0; return 1; }
int __wrap_snd_pcm_recover(snd_pcm_t *p, int e, int s) { (void)p; (void)s; if (e != -EPIPE) return e; xrun = run = fill = 0; return 0; }
int __wrap_snd_pcm_delay(snd_pcm_t *p, snd_pcm_sframes_t *d) { (void)p; *d = fill; return 0; }
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *b, snd_pcm_uframes_t n) { (void)p; (void)b; assert(fill + (int)n <= (int)B); fill += (int)n; if (fill >= (int)B) run = 1; return (int)n; }
static int dac, hp = 3, ctls; static snd_ctl_t *const C = (void *)&dummy;
int __wrap_snd_ctl_open(snd_ctl_t **c, const char *n, int m) { (void)m; assert(strstr(n, "audiocodec")); ctls++; *c = C; return 0; }
int __wrap_snd_ctl_close(snd_ctl_t *c) { (void)c; ctls--; return 0; }
int __wrap_snd_ctl_elem_read(snd_ctl_t *c, snd_ctl_elem_value_t *v) { (void)c; snd_ctl_elem_value_set_integer(v, 0, !strcmp(snd_ctl_elem_value_get_name(v), "DAC volume") ? dac : hp); return 0; }
int __wrap_snd_ctl_elem_write(snd_ctl_t *c, snd_ctl_elem_value_t *v) { (void)c; int x = (int)snd_ctl_elem_value_get_integer(v, 0); if (!strcmp(snd_ctl_elem_value_get_name(v), "DAC volume")) dac = x; else hp = x; return 0; }
int main(void) {
    OutInfo o; char err[96]; static int32_t b[2048]; void *h = out_open("usb", 256, 2, &o, err, sizeof err); assert(h && o.period == 256 && o.buffer == 512);
    int put = 0; for (int i = 0; i < 2000; i++) { if (i == 1000) xrun = 1; int n = out_ready(h); assert(n >= 0); if (n) { assert(!out_write(h, b, 256)); put += 256; } }
    printf("written %d, dropouts %d\n", put, o.drops); assert(put > 200000 && o.drops == 1);
    gone = 1; assert(out_ready(h) < 0); out_close(h); assert(!opens); gone = run = fill = 0;
    h = out_open("default", 256, 2, &o, err, sizeof err); assert(h && strstr(o.name, "audiocodec") && dac == 160 && hp == 1 && !ctls); // the Brick by name, chip set up
    xrun = 1; run = 1; out_write(h, b, 256); run = 1; out_ready(h); assert(o.drops == 0); out_close(h); // gaps while starting do not count
    busy = 1; h = out_open("default", 256, 2, &o, err, sizeof err); assert(h && !strcmp(o.name, "default")); out_close(h); // taken: the usual way
    busy = 0; hp = 3; h = out_open("default", 256, 2, &o, err, sizeof err); assert(h && dac == 160 && hp == 3); out_close(h); // already set up: leave it alone
    puts("OUTPUT OK"); return 0;
}
