// At full volume the wave must keep its shape: compare it with the same notes played quietly
#include "../src/engine.h"
#include <assert.h>
#include <stdio.h>
#define N 44160
static Synth S; static float a[N * 2], b[N * 2];
static void play(float *o, int snd, int notes, int base, float vol) {
    static const int C[] = {0, 7, 12, 16, 19, 24, 28, 31};
    synInit(&S); synSound(&S, snd); S.vol = S.volT = vol; for (int k = 0; k < notes; k++) synMidi(&S, 0x90, base + C[k], 127);
    for (int i = 0; i < N; i += 128) synRender(&S, o + 2 * i, 128);
}
int main(void) {
    for (int s = 0; s < 8; s++) {
        float pk = 0, e1 = 0;
        for (int n = 36; n <= 96; n += 6) { play(a, s, 1, n, 1); play(b, s, 1, n, .1f); for (int i = 0; i < N * 2; i++) { pk = fmaxf(pk, fabsf(a[i])); e1 = fmaxf(e1, fabsf(a[i] - 10 * b[i])); } }
        printf("sound %d: one note peak %.2f, changed by %.5f", s, pk, e1); assert(pk < .9f && e1 < .001f);
        for (int n = 3; n <= 8; n += 5) { // chords: in every 3 ms only the level may differ
            play(a, s, n, 48, 1); play(b, s, n, 48, .1f); double err = 0, all = 0; float top = 0;
            for (int i = 0; i < N * 2; i += 256) { double ab = 0, bb = 1e-20; for (int k = i; k < i + 256; k++) { ab += a[k] * b[k]; bb += b[k] * b[k]; } for (int k = i; k < i + 256; k++) { double d = a[k] - ab / bb * b[k]; err += d * d; all += a[k] * a[k]; top = fmaxf(top, fabsf(a[k])); } }
            double p = 100 * sqrt(err / all); printf("; %d notes peak %.2f, distortion %.2f %%", n, top, p); assert(top <= .98f && p < (n == 3 ? 1 : 2.5)); // eight hard notes at once: the level has to move a little
        }
        puts("");
    }
    puts("LOUD OK"); return 0;
}
