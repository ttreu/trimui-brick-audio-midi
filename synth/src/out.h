// Sound output with little delay: ALSA on the Brick (out_alsa.c), SDL on the Mac (out_demo.c)
#pragma once
#include <stdint.h>
typedef struct { int period, buffer, drops; char name[96]; } OutInfo;
void *out_open(const char *pcm, int period, int periods, OutInfo *o, char *err, int el);
int out_ready(void *h);                               // free frames, 0 = not yet, <0 = device gone
int out_write(void *h, const int32_t *stereo, int n); // 0 = ok, <0 = device gone
int out_delay(void *h);                               // frames still waiting to be heard
void out_close(void *h);
