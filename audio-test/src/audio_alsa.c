#include "audio.h"
#include <alsa/asoundlib.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>

#ifndef PROC_ASOUND
#define PROC_ASOUND "/proc/asound"
#endif
// Only cards with audio count. Plugging a MIDI keyboard in or out must not interrupt the sound.
unsigned au_signature(void) {
    unsigned h = 5381; glob_t g;
    if (glob(PROC_ASOUND "/card*/pcm*", 0, NULL, &g)) return h;
    for (size_t i = 0; i < g.gl_pathc; i++) {
        const char *p = g.gl_pathv[i]; char fn[256]; int c;
        for (const char *q = p; *q; q++) h = h * 33 + (unsigned char)*q;
        snprintf(fn, sizeof fn, "%.*s/id", (int)(strrchr(p, '/') - p), p);
        FILE *f = fopen(fn, "r"); if (!f) continue;
        while ((c = fgetc(f)) != EOF) h = h * 33 + (unsigned)c;
        fclose(f);
    }
    globfree(&g); return h;
}

// Channels the device supports natively (no conversion)
static int probe(FILE *r, int card, int dev, snd_pcm_stream_t st) {
    char n[32]; snd_pcm_t *p; snd_pcm_hw_params_t *hw; unsigned lo = 0, hi = 0, r1 = 0, r2 = 0; int dir = 0;
    snprintf(n, sizeof n, "hw:%d,%d", card, dev);
    int e = snd_pcm_open(&p, n, st, SND_PCM_NONBLOCK);
    if (e < 0) { fprintf(r, "    cannot open: %s\n", snd_strerror(e)); return 0; }
    snd_pcm_hw_params_alloca(&hw);
    if (snd_pcm_hw_params_any(p, hw) >= 0) {
        snd_pcm_hw_params_get_channels_min(hw, &lo); snd_pcm_hw_params_get_channels_max(hw, &hi);
        snd_pcm_hw_params_get_rate_min(hw, &r1, &dir); snd_pcm_hw_params_get_rate_max(hw, &r2, &dir);
        fprintf(r, "    %u to %u channels, %u to %u Hz, 16 bit: %s, 24 bit: %s\n", lo, hi, r1, r2,
            snd_pcm_hw_params_test_format(p, hw, SND_PCM_FORMAT_S16_LE) == 0 ? "yes" : "no",
            snd_pcm_hw_params_test_format(p, hw, SND_PCM_FORMAT_S24_3LE) == 0 ? "yes" : "no");
    }
    snd_pcm_close(p);
    return (int)hi;
}

// List the controls. On the USB adapter: turn on muted capture and headphone switches.
// On the Brick: if it starts with a USB adapter on top, the adapter becomes card 0 and the stock firmware
// does not set up its own chip. "DAC Swap" then stays on and left and right are swapped, so turn it off.
static unsigned controls(FILE *r, snd_ctl_t *ctl, int usb, char items[][32], int *nitems) {
    snd_ctl_elem_list_t *l; unsigned found = 0;
    snd_ctl_elem_list_alloca(&l);
    *nitems = 0;
    if (snd_ctl_elem_list(ctl, l) < 0) return 0;
    unsigned n = snd_ctl_elem_list_get_count(l);
    if (snd_ctl_elem_list_alloc_space(l, n) < 0) return 0;
    if (snd_ctl_elem_list(ctl, l) < 0) n = 0;
    if (n > snd_ctl_elem_list_get_used(l)) n = snd_ctl_elem_list_get_used(l);
    for (unsigned i = 0; i < n; i++) {
        snd_ctl_elem_info_t *in; snd_ctl_elem_value_t *v;
        snd_ctl_elem_info_alloca(&in); snd_ctl_elem_value_alloca(&v);
        unsigned id = snd_ctl_elem_list_get_numid(l, i);
        snd_ctl_elem_info_set_numid(in, id);
        if (snd_ctl_elem_info(ctl, in) < 0) continue;
        const char *name = snd_ctl_elem_info_get_name(in);
        snd_ctl_elem_type_t t = snd_ctl_elem_info_get_type(in);
        unsigned cnt = snd_ctl_elem_info_get_count(in);
        snd_ctl_elem_value_set_numid(v, id);
        int ok = snd_ctl_elem_info_is_readable(in) && snd_ctl_elem_read(ctl, v) >= 0;
        fprintf(r, "    Control %u \"%s\"", id, name);
        if (t == SND_CTL_ELEM_TYPE_BOOLEAN && ok) {
            int off = 0;
            for (unsigned c = 0; c < cnt; c++) { int b = snd_ctl_elem_value_get_boolean(v, c); fprintf(r, " %s", b ? "on" : "off"); off |= !b; }
            int want = strstr(name, "Capture Switch") || !strcmp(name, "PCM Playback Switch") ||
                       !strcmp(name, "Headphone Playback Switch") || !strcmp(name, "Speaker Playback Switch") || !strcmp(name, "Headset Playback Switch");
            if (usb && off && want && snd_ctl_elem_info_is_writable(in)) {
                for (unsigned c = 0; c < cnt; c++) snd_ctl_elem_value_set_boolean(v, c, 1);
                fprintf(r, snd_ctl_elem_write(ctl, v) >= 0 ? " -> turned on" : " -> could not be turned on");
            }
        } else if (t == SND_CTL_ELEM_TYPE_INTEGER && ok) {
            for (unsigned c = 0; c < cnt && c < 8; c++) fprintf(r, " %ld", snd_ctl_elem_value_get_integer(v, c));
            fprintf(r, " (%ld to %ld)", snd_ctl_elem_info_get_min(in), snd_ctl_elem_info_get_max(in));
        } else if (t == SND_CTL_ELEM_TYPE_ENUMERATED) {
            int m = (int)snd_ctl_elem_info_get_items(in);
            int pick = usb && !found && strstr(name, "Source") && !strstr(name, "Playback") && snd_ctl_elem_info_is_writable(in);
            fprintf(r, " [");
            for (int k = 0; k < m; k++) {
                snd_ctl_elem_info_set_item(in, (unsigned)k);
                if (snd_ctl_elem_info(ctl, in) < 0) continue;
                const char *s = snd_ctl_elem_info_get_item_name(in);
                fprintf(r, "%s%s", k ? ", " : "", s);
                if (pick && k < 6) { snprintf(items[k], 32, "%s", s); *nitems = k + 1; }
            }
            fprintf(r, "]"); if (ok) fprintf(r, " set to %u", snd_ctl_elem_value_get_enumerated(v, 0));
            if (!usb && ok && !strcmp(name, "DAC Swap") && snd_ctl_elem_value_get_enumerated(v, 0) == 1) {
                snd_ctl_elem_value_set_enumerated(v, 0, 0);
                fprintf(r, snd_ctl_elem_write(ctl, v) >= 0 ? " -> turned off" : " -> could not be turned off");
            }
            if (pick && *nitems) found = id;
        }
        fprintf(r, "\n");
    }
    snd_ctl_elem_list_free_space(l);
    return found;
}

void au_scan(Devs *d, const char *path) {
    memset(d, 0, sizeof *d);
    FILE *r = fopen(path, "w"); if (!r) r = stderr;
    fprintf(r, "Audio-Test, devices found\n\n");
    Dev intern = {0}; int hasin = 0, usbin = 0, usbout = 0;
    for (int card = -1; snd_card_next(&card) >= 0 && card >= 0;) {
        char n[32], items[6][32]; snd_ctl_t *ctl; snd_ctl_card_info_t *ci; int nitems;
        snprintf(n, sizeof n, "hw:%d", card);
        if (snd_ctl_open(&ctl, n, 0) < 0) continue;
        snd_ctl_card_info_alloca(&ci);
        if (snd_ctl_card_info(ctl, ci) < 0) { snd_ctl_close(ctl); continue; }
        const char *id = snd_ctl_card_info_get_id(ci), *nm = snd_ctl_card_info_get_name(ci);
        int usb = !strcmp(snd_ctl_card_info_get_driver(ci), "USB-Audio");
        fprintf(r, "Card %d: %s (%s), %s%s\n", card, nm, id, snd_ctl_card_info_get_driver(ci), usb ? ", USB" : "");
        unsigned sel = controls(r, ctl, usb, items, &nitems);
        for (int dev = -1; snd_ctl_pcm_next_device(ctl, &dev) >= 0 && dev >= 0;)
            for (int st = 0; st < 2; st++) {
                snd_pcm_info_t *pi; snd_pcm_info_alloca(&pi);
                snd_pcm_stream_t s = st ? SND_PCM_STREAM_CAPTURE : SND_PCM_STREAM_PLAYBACK;
                snd_pcm_info_set_device(pi, (unsigned)dev); snd_pcm_info_set_subdevice(pi, 0); snd_pcm_info_set_stream(pi, s);
                if (snd_ctl_pcm_info(ctl, pi) < 0) continue;
                fprintf(r, "  Device %d %s: %s\n", dev, st ? "input" : "output", snd_pcm_info_get_name(pi));
                if (usb && !d->usbname[0]) snprintf(d->usbname, sizeof d->usbname, "%s", nm); // a pure MIDI keyboard does not count
                if (!usb && (!st || dev)) continue; // built in: output goes through "default"
                int ch = probe(r, card, dev, s);
                Dev x = {0};
                x.card = card; x.chans = ch; x.usb = usb;
                snprintf(x.pcm, sizeof x.pcm, "plughw:CARD=%s,DEV=%d", id, dev);
                if (!usb) { if (!hasin++) { intern = x; snprintf(intern.label, 64, "Brick microphone"); } continue; }
                if (!st) {
                    if (d->nout >= MAXDEV - 1) continue;
                    if (!usbout++) snprintf(x.label, 64, "Interface Headphones"); else if (usbout == 2) snprintf(x.label, 64, "Interface Out"); else snprintf(x.label, 64, "Interface Out %d", usbout - 1); // the second one is the OUT jack of the CB5
                    d->out[d->nout++] = x;
                } else if (sel && dev == 0) {
                    for (int k = 0; k < nitems && d->nin < MAXDEV - 1; k++) {
                        if (!items[k][0]) continue;
                        x.ctl = sel; x.item = k; snprintf(x.label, 64, "USB: %s", items[k]); d->in[d->nin++] = x; usbin++;
                    }
                } else if (d->nin < MAXDEV - 1) {
                    snprintf(x.label, 64, "USB input %d%s", ++usbin, ch == 1 ? " (Mono)" : ch >= 2 ? " (Stereo)" : "");
                    d->in[d->nin++] = x;
                }
            }
        snd_ctl_close(ctl);
    }
    if (hasin) d->in[d->nin++] = intern;
    Dev o = {0}; snprintf(o.label, 64, "Brick"); snprintf(o.pcm, sizeof o.pcm, "default"); o.chans = 2;
    d->out[d->nout++] = o;
    if (r != stderr) fclose(r);
}

typedef struct { snd_pcm_t *p; int cap; } H;

// For debugging: log what the device accepts at all
static void limits(snd_pcm_t *p, const char *name) {
    snd_pcm_hw_params_t *hw; snd_output_t *o; snd_pcm_hw_params_alloca(&hw);
    fprintf(stderr, "Possible on %s:\n", name); fflush(stderr);
    if (snd_pcm_hw_params_any(p, hw) < 0 || snd_output_stdio_attach(&o, stderr, 0) < 0) return;
    snd_pcm_hw_params_dump(hw, o); snd_output_close(o); fflush(stderr);
}

int au_fast;
static int fastIn(snd_pcm_t *p) {
    snd_pcm_hw_params_t *q; snd_pcm_hw_params_alloca(&q); snd_pcm_uframes_t per = RATE / 100, buf = RATE * 12 / 100; int e;
    if ((e = snd_pcm_hw_params_any(p, q)) < 0 || (e = snd_pcm_hw_params_set_access(p, q, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 || (e = snd_pcm_hw_params_set_format(p, q, SND_PCM_FORMAT_S16_LE)) < 0 ||
        (e = snd_pcm_hw_params_set_channels(p, q, 2)) < 0 || (e = snd_pcm_hw_params_set_rate(p, q, RATE, 0)) < 0 || (e = snd_pcm_hw_params_set_period_size_near(p, q, &per, NULL)) < 0 ||
        (e = snd_pcm_hw_params_set_buffer_size_near(p, q, &buf)) < 0 || (e = snd_pcm_hw_params(p, q)) < 0) return e;
    fprintf(stderr, "Input: period %lu, buffer %lu frames\n", per, buf); return 0;
}
void *au_open(const Dev *d, int cap, char *err, int el) {
    int e;
    if (cap && d->ctl) { // switch the input on the adapter
        char n[32]; snd_ctl_t *c; snd_ctl_elem_value_t *v;
        snd_ctl_elem_value_alloca(&v); snprintf(n, sizeof n, "hw:%d", d->card);
        if ((e = snd_ctl_open(&c, n, 0)) >= 0) {
            snd_ctl_elem_value_set_numid(v, d->ctl); snd_ctl_elem_value_set_enumerated(v, 0, (unsigned)d->item);
            e = snd_ctl_elem_write(c, v); snd_ctl_close(c);
        }
        if (e < 0) { snprintf(err, (size_t)el, "%s", snd_strerror(e)); return NULL; }
    }
    snd_pcm_t *p;
    if ((e = snd_pcm_open(&p, d->pcm, cap ? SND_PCM_STREAM_CAPTURE : SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK)) < 0) {
        snprintf(err, (size_t)el, "%s", snd_strerror(e)); return NULL;
    }
    if (((e = cap && au_fast ? fastIn(p) : -1) < 0 && (e = snd_pcm_set_params(p, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, 120000)) < 0) ||
        (cap && (e = snd_pcm_start(p)) < 0)) {
        snprintf(err, (size_t)el, "%s", snd_strerror(e)); limits(p, d->pcm); snd_pcm_close(p); return NULL;
    }
    H *h = malloc(sizeof *h); h->p = p; h->cap = cap; return h;
}

// Never wait longer than 100 ms, so "Quit" always works
static int fix(H *h, int e) {
    if (e == -EAGAIN) return 0;
    if (e == -EPIPE || e == -ESTRPIPE || e == -EINTR) {
        if ((e = snd_pcm_recover(h->p, e, 1)) < 0) return e;
        if (h->cap && (e = snd_pcm_start(h->p)) < 0) return e;
        return 0;
    }
    return e;
}
int au_read(void *hh, int16_t *b, int n) {
    H *h = hh; int e = snd_pcm_wait(h->p, 100);
    if (e < 0) return fix(h, e);
    if (!e) return 0;
    e = (int)snd_pcm_readi(h->p, b, (snd_pcm_uframes_t)n);
    return e < 0 ? fix(h, e) : e;
}
// Write first, then wait: before the start ALSA only reports space when a whole period is free.
// With a nearly full buffer playback would never begin, so start it by hand here.
int au_write(void *hh, const int16_t *b, int n) {
    H *h = hh; int e = (int)snd_pcm_writei(h->p, b, (snd_pcm_uframes_t)n);
    if (e > 0) return e;
    if (e < 0 && e != -EAGAIN) return fix(h, e);
    if (snd_pcm_state(h->p) == SND_PCM_STATE_PREPARED && (e = snd_pcm_start(h->p)) < 0) return fix(h, e);
    e = snd_pcm_wait(h->p, 100);
    return e < 0 ? fix(h, e) : 0;
}
const char *au_error(int e) { return snd_strerror(e); }
void au_drain(void *hh) { // play the rest, 400 ms at most
    H *h = hh; snd_pcm_drain(h->p);
    for (int i = 0; i < 40 && snd_pcm_state(h->p) == SND_PCM_STATE_DRAINING; i++) poll(NULL, 0, 10);
}
void au_close(void *hh) { H *h = hh; snd_pcm_drop(h->p); snd_pcm_close(h->p); free(h); }
