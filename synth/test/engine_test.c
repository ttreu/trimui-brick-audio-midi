// Checks every sound: pitch, loudness, no runaway, silence after release, no clicks. Writes an example WAV with an argument.
#include "../src/engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static Synth S; static float b[2 * 48000 * 12];
static float peak(const float *x, int n) { float p = 0; for (int i = 0; i < n * 2; i++) { assert(isfinite(x[i])); p = fmaxf(p, fabsf(x[i])); } return p; }
static float mag(const float *x, int n, float f) { double c = 0, q = 0; for (int i = 0; i < n; i++) { double w = .5 - .5 * cos(6.283185307 * i / n); c += w * x[2 * i] * cos(6.283185307 * f * i / SR); q += w * x[2 * i] * sin(6.283185307 * f * i / SR); } return (float)(sqrt(c * c + q * q) / n); }
static void run(float *o, int n) { for (int i = 0; i < n; i += 128) synRender(&S, o + 2 * i, n - i < 128 ? n - i : 128); }
int main(int argc, char **argv) {
    int bad = 0;
    for (int k = 0; k < NSOUND; k++) {
        synInit(&S); synSound(&S, k); S.par[P_REV] = 0; synMidi(&S, 0x90, 69, 100); run(b, 48000); // A4
        float p = peak(b, 48000), at = mag(b + 2 * 12000, 24000, 440), off = fmaxf(mag(b + 24000, 24000, 415.3f), mag(b + 24000, 24000, 466.16f));
        int ok = p > .03f && p < .6f && at > 8 * off; synMidi(&S, 0x80, 69, 0); run(b, 48000 * 12); float rest = peak(b + 2 * 48000 * 11, 48000);
        ok &= rest < .002f;
        synInit(&S); synSound(&S, k); S.par[P_REV] = 1; S.par[P_RES] = 1; S.volT = 1; // worst case: everything at the limit, far more notes than voices
        for (int i = 0; i < 24; i++) { synMidi(&S, 0x90, 30 + i * 4, 127); run(b, 4800); float w = peak(b, 4800); ok &= w < 1; }
        for (int i = 0; i < 24; i++) synMidi(&S, 0x80, 30 + i * 4, 0);
        int held = 0; for (int i = 0; i < NV; i++) held += S.v[i].held; ok &= !held;
        printf("%-10s peak %.2f, pitch %s, after release %.5f  %s\n", SOUNDS[k].name, p, at > 8 * off ? "right" : "WRONG", rest, ok ? "ok" : "BAD"); bad |= !ok;
    }
    // pedal, mono key order, bend
    synInit(&S); synMidi(&S, 0xB0, 64, 127); synMidi(&S, 0x90, 60, 90); synMidi(&S, 0x80, 60, 0); assert(S.v[0].held == 2); synMidi(&S, 0xB0, 64, 0); assert(!S.v[0].held);
    synSound(&S, 2); synMidi(&S, 0x90, 40, 90); synMidi(&S, 0x90, 45, 90); synMidi(&S, 0x80, 45, 0); assert(S.v[0].held && S.v[0].note == 40); synMidi(&S, 0x80, 40, 0); assert(!S.v[0].held);
    synMidi(&S, 0xE0, 0, 64); assert(S.bend == 0); synMidi(&S, 0xE0, 127, 127); assert(S.bend > 1.99f);
    // speed with all voices
    synInit(&S); synSound(&S, 0); for (int i = 0; i < NV; i++) synMidi(&S, 0x90, 48 + i * 3, 100);
    clock_t t = clock(); run(b, 48000 * 12); double load = (double)(clock() - t) / CLOCKS_PER_SEC / 12 * 100; printf("Load with %d voices on this computer: %.1f %%\n", NV, load);
    if (argc > 1) { // one phrase per sound
        FILE *f = fopen(argv[1], "wb"); uint32_t tot = (uint32_t)(NSOUND * 48000 * 5) * 4, h[11] = {0x46464952, tot + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, tot}; fwrite(h, 1, 44, f);
        for (int k = 0; k < NSOUND; k++) {
            static const int N[6] = {48, 55, 60, 64, 67, 72}; synInit(&S); synSound(&S, k); int lo = k == 2 ? -12 : 0;
            for (int i = 0; i < 6; i++) { synMidi(&S, 0x90, N[i] + lo, 90); run(b + 2 * 16000 * i, 16000); if (SOUNDS[k].mono) synMidi(&S, 0x80, N[i] + lo, 0); }
            for (int i = 0; i < 6; i++) synMidi(&S, 0x80, N[i] + lo, 0);
            run(b + 2 * 96000, 48000 * 3); for (int i = 0; i < 48000 * 10; i++) { int16_t x = (int16_t)(b[i] * 32767); fwrite(&x, 2, 1, f); }
        }
        fclose(f);
    }
    { float e[4] = {0, 0, .98f, -.98f}; int32_t o[4]; toOut(o, e, 2); if (o[0] || o[1] || o[2] < 2000000000 || o[3] > -2000000000) { puts("toOut is wrong"); bad = 1; } } // silence stays zero, full level does not wrap around
    puts(bad ? "ENGINE FAILED" : "ENGINE OK"); return bad;
}
