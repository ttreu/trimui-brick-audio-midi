#include "out.h"
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <string.h>
typedef struct { snd_pcm_t *p; OutInfo *o; int run; long put; } H;
static snd_pcm_t *try(const char *pcm, int period, int periods, snd_pcm_uframes_t *per, snd_pcm_uframes_t *buf, int *err) {
    snd_pcm_t *p; snd_pcm_hw_params_t *hw; snd_pcm_sw_params_t *sw; unsigned rate = 48000; int e, dir = 0;
    if ((e = snd_pcm_open(&p, pcm, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK)) < 0) { *err = e; return NULL; }
    snd_pcm_hw_params_alloca(&hw); snd_pcm_sw_params_alloca(&sw);
    *per = (snd_pcm_uframes_t)period; *buf = (snd_pcm_uframes_t)(period * periods);
    if ((e = snd_pcm_hw_params_any(p, hw)) < 0 || (e = snd_pcm_hw_params_set_access(p, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 ||
        (e = snd_pcm_hw_params_set_format(p, hw, SND_PCM_FORMAT_S32_LE)) < 0 || (e = snd_pcm_hw_params_set_channels(p, hw, 2)) < 0 ||
        (e = snd_pcm_hw_params_set_rate_near(p, hw, &rate, &dir)) < 0 || (e = snd_pcm_hw_params_set_period_size_near(p, hw, per, &dir)) < 0 ||
        (e = snd_pcm_hw_params_set_buffer_size_near(p, hw, buf)) < 0 || (e = snd_pcm_hw_params(p, hw)) < 0 ||
        (e = snd_pcm_hw_params_get_period_size(hw, per, &dir)) < 0 || (e = snd_pcm_hw_params_get_buffer_size(hw, buf)) < 0 ||
        (e = snd_pcm_sw_params_current(p, sw)) < 0 || (e = snd_pcm_sw_params_set_start_threshold(p, sw, *buf)) < 0 ||
        (e = snd_pcm_sw_params_set_avail_min(p, sw, *per)) < 0 || (e = snd_pcm_sw_params(p, sw)) < 0 || (e = rate == 48000 ? 0 : -EINVAL) < 0) {
        fprintf(stderr, "Output %s: %s\n", pcm, snd_strerror(e)); *err = e; snd_pcm_close(p); return NULL;
    }
    fprintf(stderr, "Output %s: period %lu, buffer %lu frames (%.1f ms)\n", pcm, *per, *buf, (double)*buf / 48);
    char id[32], path[96], line[96]; int dev; FILE *f; // what really goes to the sound card
    if (sscanf(pcm, "plughw:CARD=%31[^,],DEV=%d", id, &dev) == 2 && snprintf(path, sizeof path, "/proc/asound/%s/pcm%dp/sub0/hw_params", id, dev) && (f = fopen(path, "r"))) { while (fgets(line, sizeof line, f)) if (!strncmp(line, "format", 6) || !strncmp(line, "rate", 4)) fprintf(stderr, "  %s", line); fclose(f); }
    return p;
}
// If the Brick starts with a USB sound card on top, the stock firmware does not set up its own chip: "DAC volume" stays 0 and
// "Headphone Volume" 3. Use the values it sets otherwise (160 and 1, read on the Brick). Lasts until the next restart.
static int ctl(snd_ctl_t *c, const char *name, long v, int write) { // read, or write both sides; -1 = not there
    snd_ctl_elem_value_t *x; snd_ctl_elem_value_alloca(&x); snd_ctl_elem_value_set_interface(x, SND_CTL_ELEM_IFACE_MIXER); snd_ctl_elem_value_set_name(x, name);
    if (snd_ctl_elem_read(c, x) < 0) return -1;
    int old = (int)snd_ctl_elem_value_get_integer(x, 0); if (!write) return old;
    snd_ctl_elem_value_set_integer(x, 0, v); snd_ctl_elem_value_set_integer(x, 1, v);
    int e = snd_ctl_elem_write(c, x); fprintf(stderr, "%s: %d -> %ld%s\n", name, old, v, e < 0 ? " failed" : ""); return old;
}
static void setUp(void) {
    snd_ctl_t *c; if (snd_ctl_open(&c, "hw:CARD=audiocodec", 0) < 0) return;
    if (ctl(c, "DAC volume", 0, 0) == 0) { ctl(c, "DAC volume", 160, 1); if (ctl(c, "Headphone Volume", 0, 0) == 3) ctl(c, "Headphone Volume", 1, 1); }
    snd_ctl_close(c);
}
void *out_open(const char *pcm, int period, int periods, OutInfo *o, char *err, int el) {
    snd_pcm_uframes_t a, b; int e = 0; snd_pcm_t *p = NULL; memset(o, 0, sizeof *o);
    // With a USB sound card plugged in, the stock firmware may send "default" there. So ask for the chip of the Brick by name.
    if (!strcmp(pcm, "default")) { const char *n = "plughw:CARD=audiocodec,DEV=0"; if ((p = try(n, period, periods, &a, &b, &e))) { snprintf(o->name, sizeof o->name, "%s", n); setUp(); } }
    if (!p) { p = try(pcm, period, periods, &a, &b, &e); snprintf(o->name, sizeof o->name, "%s", pcm); }
    if (!p) { snprintf(err, (size_t)el, "%s", snd_strerror(e)); return NULL; }
    o->period = (int)a; o->buffer = (int)b; H *h = calloc(1, sizeof *h); h->p = p; h->o = o; return h;
}
static int fix(H *h, int e) { // dropout: count it and go on
    if (e == -EAGAIN) return 0;
    if (e == -EPIPE || e == -ESTRPIPE || e == -EINTR) { if (e == -EPIPE && h->run) { if (h->put > 96000) h->o->drops++; else fprintf(stderr, "Short gap while starting\n"); } h->run = 0; e = snd_pcm_recover(h->p, e, 1); }
    return e < 0 ? e : 0;
}
int out_ready(void *hh) {
    H *h = hh; int e, n = (int)snd_pcm_avail_update(h->p);
    if (n < 0) return fix(h, n);
    if (n >= h->o->period) return n;
    if (snd_pcm_state(h->p) == SND_PCM_STATE_PREPARED) { if ((e = snd_pcm_start(h->p)) < 0) return fix(h, e); h->run = 1; }
    if ((e = snd_pcm_wait(h->p, 100)) < 0) return fix(h, e);
    return 0;
}
int out_write(void *hh, const int32_t *b, int n) {
    H *h = hh; int e = (int)snd_pcm_writei(h->p, b, (snd_pcm_uframes_t)n);
    if (e < 0) return fix(h, e);
    h->put += n; if (snd_pcm_state(h->p) == SND_PCM_STATE_RUNNING) h->run = 1;
    return 0;
}
int out_delay(void *hh) { H *h = hh; snd_pcm_sframes_t d; return snd_pcm_delay(h->p, &d) < 0 || d < 0 ? 0 : (int)d; }
void out_close(void *hh) { H *h = hh; snd_pcm_drop(h->p); snd_pcm_close(h->p); free(h); }
