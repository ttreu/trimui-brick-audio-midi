// Looks for clicks: strength of the high part (third difference) when a note starts, is struck again, or the sound changes,
// compared with the same note while it sounds
#include "../src/engine.h"
#include <stdio.h>
static Synth S; static float b[2 * 48000];
static void run(float *o, int n) { for (int i = 0; i < n; i += 128) synRender(&S, o + 2 * i, n - i < 128 ? n - i : 128); }
static float edge(const float *x, int n) { float p = 0; for (int i = 3; i < n; i++) p = fmaxf(p, fabsf(x[2 * i] - 3 * x[2 * i - 2] + 3 * x[2 * i - 4] - x[2 * i - 6])); return p; }
static float chords(int k) { // many chords with long release: compare the edges right after a key with the rest
    static const int C[6][4] = {{48, 55, 60, 64}, {45, 52, 57, 60}, {41, 48, 53, 57}, {43, 50, 55, 59}, {50, 57, 62, 65}, {52, 59, 64, 67}}; float hit = 0, ref = 1e-5f;
    synInit(&S); synSound(&S, k); S.vol = S.volT = .4f; S.par[P_REV] = 0; S.par[P_REL] = .8f;
    for (int q = 0; q < 12; q++) {
        for (int i = 0; i < 4; i++) synMidi(&S, 0x90, C[q % 6][i] + (q / 6) * 12, 100);
        run(b, 9600); if (q > 2) { hit = fmaxf(hit, edge(b, 480)); ref = fmaxf(ref, edge(b + 2 * 2400, 7000)); }
        for (int i = 0; i < 4; i++) synMidi(&S, 0x80, C[q % 6][i] + (q / 6) * 12, 0);
    }
    return hit / ref;
}
int main(void) {
    int bad = 0;
    for (int k = 0; k < NSOUND; k++) {
        float w[4] = {0}; static const int N[3] = {48, 60, 72};
        for (int j = 0; j < 3; j++) {
            synInit(&S); synSound(&S, k); S.vol = S.volT = .6f; S.par[P_REV] = 0; memset(b, 0, sizeof b); run(b, 4800);
            synMidi(&S, 0x90, N[j], 100); run(b + 2 * 4800, 14400); float a = edge(b + 2 * 4790, 480), ref = edge(b + 2 * 7200, 9600) + 1e-5f;
            synMidi(&S, 0x80, N[j], 0); run(b, 2400); synMidi(&S, 0x90, N[j], 60); run(b + 2 * 2400, 2400); float c = edge(b + 2 * 2390, 480);
            synSound(&S, (k + 1) % NSOUND); S.par[P_REV] = 0; run(b + 2 * 4800, 2400); float d = edge(b + 2 * 4790, 300);
            w[0] = fmaxf(w[0], a / ref); w[1] = fmaxf(w[1], c / ref); w[2] = fmaxf(w[2], d / ref);  w[3] = fmaxf(w[3], ref);
        }
        float ch = chords(k); bad |= ch > 6;
        bad |= w[0] > 6 || w[1] > 6 || w[2] > 20;
        printf("%-10s start %5.1f  again %5.1f  sound change %5.1f  many chords %5.1f  (steady %.5f)\n", SOUNDS[k].name, w[0], w[1], w[2], ch, w[3]);
    }
    puts(bad ? "CLICK FAILED" : "CLICK OK"); return bad;
}
