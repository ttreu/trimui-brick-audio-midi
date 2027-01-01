// Audio layer: ALSA on the Brick (audio_alsa.c), a demo on the Mac (audio_demo.c)
#pragma once
#include <stdint.h>
#define RATE 48000
#define MAXDEV 12
typedef struct {
    char label[64];   // name on screen
    char pcm[96];     // ALSA name
    int card, chans, usb;
    unsigned ctl;     // input selector (numid), 0 = none
    int item;         // position of the selector
} Dev;
typedef struct { Dev in[MAXDEV], out[MAXDEV]; int nin, nout; char usbname[64]; } Devs;
unsigned au_signature(void);              // changes when something is plugged in or out
void au_scan(Devs *d, const char *report); // find devices, write report
extern int au_fast; // 1 = input in pieces of 10 ms with the same long buffer, to hear it at once. Normal: 30 ms
void *au_open(const Dev *d, int capture, char *err, int errlen);
int au_read(void *h, int16_t *stereo, int frames);        // frames, 0 = nothing yet, <0 = error
int au_write(void *h, const int16_t *stereo, int frames); // same
const char *au_error(int e);
void au_drain(void *h);
void au_close(void *h);
