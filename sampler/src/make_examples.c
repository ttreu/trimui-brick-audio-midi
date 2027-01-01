// Makes the three example samples with the engine of Synth, so they are free to use: cc make_examples.c -lm && ./a.out <folder>
#include "../../synth/src/engine.h"
#include <stdio.h>
#include <stdlib.h>
static Synth S; static float f[2 * 48000 * 6];
static void out(const char *dir, const char *n, int len) {
    char fn[300]; snprintf(fn, sizeof fn, "%s/%s", dir, n); FILE *o = fopen(fn, "wb"); if (!o) exit(1);
    float top = 0; for (int i = 0; i < 2 * len; i++) top = fmaxf(top, fabsf(f[i]));
    unsigned b = (unsigned)len * 4, v[11] = {0x46464952, b + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, b}; fwrite(v, 4, 11, o);
    for (int i = 0; i < len; i++) { float e = fminf(1, (float)(len - i) / 2400); for (int c = 0; c < 2; c++) { int16_t x = (int16_t)lrintf(f[2 * i + c] / top * .85f * 32767 * e); fwrite(&x, 2, 1, o); } }
    fclose(o);
}
static void play(int snd, int at, int note, int held, int len) { synInit(&S); synSound(&S, snd); (void)at; synMidi(&S, 0x90, note, 110); synRender(&S, f, held); synMidi(&S, 0x80, note, 0); synRender(&S, f + 2 * held, len - held); }
int main(int c, char **a) {
    const char *d = c > 1 ? a[1] : ".";
    play(7, 0, 60, 48000, 48000 * 3); out(d, "example-bell.wav", 48000 * 3);
    play(4, 0, 60, 48000 * 3, 48000 * 4); out(d, "example-strings.wav", 48000 * 4);
    int st = 48000 * 60 / 96 / 4, len = st * 16; uint32_t r = 1; float hp = 0; for (int i = 0; i < 2 * len; i++) f[i] = 0; // one bar, 96 beats per minute
    for (int k = 0; k < 16; k++) for (int i = 0; i < st * 4 && k * st + i < len; i++) {
        float t = i / 48000.f, y = 0; r = r * 1664525u + 1013904223u; float w = (int32_t)r / 2147483648.f, h = w - hp; hp = w;
        if (k == 0 || k == 7 || k == 10) y += .9f * sinf(6.2831853f * (48 * t + 9 * (1 - expf(-t * 28)))) * expf(-t * 9);
        if (k == 4 || k == 12) y += (.35f * w + .4f * sinf(6.2831853f * 185 * t)) * expf(-t * 17);
        if (k % 2 == 0) y += .16f * h * expf(-t * (k == 14 ? 14 : 55));
        y *= fminf(1, i / 48.f); f[2 * (k * st + i)] += y * (k % 4 == 2 ? .8f : 1); f[2 * (k * st + i) + 1] += y * (k % 4 == 2 ? 1 : .9f);
    }
    out(d, "example-beat.wav", len); return 0;
}
