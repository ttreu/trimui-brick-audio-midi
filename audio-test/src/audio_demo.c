// Demo on the Mac: made-up devices and signals, no real sound
#include "audio.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int demo_plugged = 1, demo_rescan;
unsigned au_signature(void) { return (unsigned)(demo_plugged + 1 + demo_rescan * 2); }
static void add(Dev *l, int *n, const char *s, int ch, int item) { Dev *d = &l[(*n)++]; snprintf(d->label, 64, "%s", s); d->chans = ch; d->item = item; }
void au_scan(Devs *d, const char *r) {
    (void)r; memset(d, 0, sizeof *d);
    if (demo_plugged) {
        snprintf(d->usbname, 64, "Example adapter");
        add(d->in, &d->nin, "USB input 1 (Mono)", 1, 1); add(d->in, &d->nin, "USB input 2 (Stereo)", 2, 2);
        add(d->out, &d->nout, "Interface Headphones", 2, 0);
    }
    add(d->in, &d->nin, "Brick microphone", 1, 0); add(d->out, &d->nout, "Brick", 2, 0);
}
typedef struct { int k; double t; } H;
void *au_open(const Dev *d, int cap, char *e, int el) { (void)cap; if (d->item == 0 && cap) { snprintf(e, (size_t)el, "Device or resource busy"); return NULL; } H *h = SDL_calloc(1, sizeof *h); h->k = d->item; return h; }
int au_read(void *hh, int16_t *b, int n) {
    H *h = hh; SDL_Delay((Uint32)(n * 1000 / RATE));
    for (int i = 0; i < n; i++, h->t += 1.0 / RATE) {
        double l = .35 * sin(h->t * 2765) * (.6 + .4 * sin(h->t * 5)), r = h->k == 1 ? l : .2 * sin(h->t * 4147) * (.6 + .4 * sin(h->t * 3));
        b[2 * i] = (int16_t)(l * 32767); b[2 * i + 1] = (int16_t)(r * 32767);
    }
    return n;
}
int au_write(void *h, const int16_t *b, int n) { (void)h; (void)b; SDL_Delay((Uint32)(n * 1000 / RATE)); return n; }
void au_drain(void *h) { (void)h; }
void au_close(void *h) { SDL_free(h); }
const char *au_error(int e) { (void)e; return "Error"; }
