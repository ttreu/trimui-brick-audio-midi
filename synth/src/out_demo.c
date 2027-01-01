#include "../../audio-test/src/audio.h"
#include "out.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
unsigned au_signature(void) { return 1; }
void au_scan(Devs *d, const char *r) { (void)r; memset(d, 0, sizeof *d); snprintf(d->usbname, 64, "Mac"); d->nout = 3; for (int i = 0; i < 3; i++) { static const char *N[] = {"Interface Headphones", "Interface Out", "Brick"}; snprintf(d->out[i].label, 64, "%s", N[i]); snprintf(d->out[i].pcm, 96, i < 2 ? "plughw:CARD=CB5,DEV=%d" : "default", i); d->out[i].usb = i < 2; } }
typedef struct { SDL_AudioDeviceID d; OutInfo *o; } H;
void *out_open(const char *pcm, int period, int periods, OutInfo *o, char *err, int el) {
    (void)pcm; if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
    SDL_AudioSpec w = {0}, g; w.freq = 48000; w.format = AUDIO_S32LSB; w.channels = 2; w.samples = (Uint16)period;
    H *h = SDL_calloc(1, sizeof *h); h->o = o; memset(o, 0, sizeof *o); o->period = period; o->buffer = period * periods;
    h->d = SDL_OpenAudioDevice(NULL, 0, &w, &g, 0); if (!h->d) { snprintf(err, (size_t)el, "%s", SDL_GetError()); SDL_free(h); return NULL; }
    SDL_PauseAudioDevice(h->d, 0); return h;
}
int out_delay(void *hh) { H *h = hh; return (int)SDL_GetQueuedAudioSize(h->d) / 8; }
int out_ready(void *hh) { H *h = hh; int n = h->o->buffer - out_delay(h); if (n >= h->o->period) return n; SDL_Delay(1); return 0; }
int out_write(void *hh, const int32_t *b, int n) { H *h = hh; return SDL_QueueAudio(h->d, b, (Uint32)n * 8); }
void out_close(void *hh) { H *h = hh; SDL_CloseAudioDevice(h->d); SDL_free(h); }
