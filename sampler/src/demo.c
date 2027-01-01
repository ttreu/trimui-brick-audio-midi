// Demo on the Mac: real sound out through SDL, made-up inputs
#define au_scan outScan
#include "../../synth/src/out_demo.c"
#undef au_scan
#include <math.h>
int au_fast; // SAMPLER_OPPOSITE=1: an input with left and right opposite
static void add(Devs *d, const char *s, int usb) { Dev *x = &d->in[d->nin++]; snprintf(x->label, 64, "%s", s); snprintf(x->pcm, 96, "%s", s); x->usb = usb; }
void au_scan(Devs *d, const char *r) { outScan(d, r); add(d, "USB input 1 (Mono)", 1); add(d, "USB input 2 (Stereo)", 1); add(d, "Brick microphone", 0); }
typedef struct { double t; } In;
void *au_open(const Dev *d, int cap, char *e, int el) { (void)cap; if (!d->usb) { snprintf(e, (size_t)el, "Invalid argument"); return NULL; } return SDL_calloc(1, sizeof(In)); }
int au_read(void *hh, int16_t *b, int n) { // half a second of silence, then falling tones
    In *h = hh; if (n > 480) n = 480; SDL_Delay(10); static int op = -1; if (op < 0) op = SDL_getenv("SAMPLER_OPPOSITE") != NULL;
    for (int i = 0; i < n; i++, h->t += 1. / RATE) { double u = fmod(h->t, .5), v = h->t < .5 ? 0 : .4 * exp(-u * 7) * sin(2 * M_PI * (220 + 110 * floor(fmod(h->t, 2) * 2)) * h->t); b[2 * i] = (int16_t)(v * 32767); b[2 * i + 1] = (int16_t)(v * (op ? -32767 : 26000)); }
    return n;
}
int au_write(void *h, const int16_t *b, int n) { (void)h; (void)b; return n; }
void au_drain(void *h) { (void)h; }
void au_close(void *h) { SDL_free(h); }
const char *au_error(int e) { (void)e; return "Error"; }
