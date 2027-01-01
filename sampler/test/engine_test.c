// Plays test samples through the engine: pitch, loops without jumps, clean ends, high notes, many notes
#include "../src/sampler.h"
#include <stdio.h>
#include <stdlib.h>
static Sample A, B; static Smp S; static float o[2 * 480000];
static int bad; static void ok(const char *w, int y, double v) { printf("%-46s %10.5f  %s\n", w, v, y ? "ok" : "WRONG"); bad |= !y; }
static void tone(Sample *s, double hz, int rate, double sec, double amp) { s->n = (int)(rate * sec); s->rate = rate; for (int i = 0; i < s->n; i++) { int16_t x = (int16_t)lrint(amp * 32767 * sin(2 * M_PI * hz * i / rate)); s->d[2 * (PAD + i)] = x; s->d[2 * (PAD + i) + 1] = (int16_t)(x / 2); } smpPrepare(s); }
static void fresh(const Sample *q) { smpInit(&S); S.par[P_REV] = 0; S.vol = S.volT = .25f; smpUse(&S, q); }
static void run(int at, int n) { while (n) { int m = n > 128 ? 128 : n; smpRender(&S, o + 2 * at, m); at += m; n -= m; } }
static double level(int a, int n, double hz) { double x = 0, y = 0; for (int i = 0; i < n; i++) { double w = .5 - .5 * cos(2 * M_PI * i / n); x += w * o[2 * (a + i)] * cos(2 * M_PI * hz * i / SR); y += w * o[2 * (a + i)] * sin(2 * M_PI * hz * i / SR); } return 4 * sqrt(x * x + y * y) / n; }
static double rms(int a, int n) { double s = 0; for (int i = 0; i < n; i++) s += o[2 * (a + i)] * (double)o[2 * (a + i)]; return sqrt(s / n); }
static double other(int a, int n, double hz) { double l = level(a, n, hz), s = 0; for (int i = 0; i < n; i++) { double w = .5 - .5 * cos(2 * M_PI * i / n); s += w * w * o[2 * (a + i)] * (double)o[2 * (a + i)]; } s = s / n / .375 - l * l / 2; return sqrt(s > 0 ? s : 0) / (l / sqrt(2)); } // everything besides the tone
static double jump(int a, int n) { double m = 0; for (int i = a + 2; i < a + n; i++) { double d = fabs(o[2 * i] - 2. * o[2 * i - 2] + o[2 * i - 4]); if (d > m) m = d; } return m; } // bend of the wave, clicks stand out
int main(void) {
    tone(&A, 440, 48000, 3, .5); fresh(&A); ok("quiet recording is turned up, gain", fabs(A.gain - 1.6) < .01, A.gain);
    run(0, 100); ok("silence before the first note", rms(0, 100) == 0, rms(0, 100));
    smpMidi(&S, 0x90, 60, 127); run(0, 48000); double full = level(24000, 16000, 440); ok("key C4 plays the original pitch, level", full > .05 && full < .2, full); ok("  everything else", other(24000, 16000, 440) < .0005, other(24000, 16000, 440));
    ok("  right side keeps its own level", fabs(o[2 * 30000 + 1] / o[2 * 30000] - .5) < .01, o[2 * 30000 + 1] / o[2 * 30000]);
    smpMidi(&S, 0x80, 60, 0); run(0, 48000); ok("silent after release", rms(40000, 8000) < 1e-5, rms(40000, 8000));
    static const int K[] = {36, 48, 67, 72, 84, 96}; for (int i = 0; i < 6; i++) { char w[64]; double hz = 440 * pow(2, (K[i] - 60) / 12.); fresh(&A); S.mode = M_LOOP; smpMidi(&S, 0x90, K[i], 127); run(0, 40000); double r = level(8000, 4096, hz) / full; snprintf(w, sizeof w, "key %d plays %.0f Hz, level", K[i], hz); ok(w, r > .7 && r < 1.1, r); }
    tone(&A, 440, 48000, 3, .5); fresh(&A); S.pitch = 7; smpMidi(&S, 0xB0, 1, 127); smpMidi(&S, 0xE0, 0, 127); smpMidi(&S, 0x90, OWN + 60, 127); run(0, 48000); ok("button A: original, whatever the keyboard does", other(24000, 16000, 440) < .0005, other(24000, 16000, 440));
    smpMidi(&S, 0x80, OWN + 60, 0); run(0, 48000); ok("  and it stops when let go", rms(40000, 8000) < 1e-5, rms(40000, 8000));
    tone(&B, 440, 44100, 2, .5); fresh(&B); smpMidi(&S, 0x90, 60, 127); run(0, 48000); ok("44.1 kHz file keeps its pitch", other(24000, 16000, 440) < .001, other(24000, 16000, 440));
    tone(&B, 9000, 48000, 2, .5); fresh(&B); smpMidi(&S, 0x90, 84, 127); run(0, 48000); ok("too high a tone disappears instead of folding back", rms(8000, 8000) < .003, rms(8000, 8000) / .07);
    tone(&B, 440.37, 48000, 1, .5); fresh(&B); S.a = 1000; S.b = 9321; S.mode = M_LOOP; smpMidi(&S, 0x90, 60, 127); run(0, 200000); double clean = 440.37 * 2 * M_PI / SR; clean *= clean * full; ok("loop runs on without a click", jump(3000, 190000) < clean * 1.6, jump(3000, 190000) / clean); ok("  and does not stop", rms(190000, 8000) > .04, rms(190000, 8000));
    fresh(&B); S.a = 20027; S.b = 30011; smpMidi(&S, 0x90, 60, 127); run(0, 20000); ok("part starts and ends without a click", jump(0, 20000) < clean * 4, jump(0, 20000) / clean); ok("  stops at the end", rms(10200, 9000) < 1e-6 && rms(8000, 1500) > .04, rms(10200, 9000)); ok("  voice is free again", !S.v[0].on, S.v[0].on);
    fresh(&B); S.mode = M_END; smpMidi(&S, 0x90, 60, 127); run(0, 480); smpMidi(&S, 0x80, 60, 0); run(480, 40000); ok("\"to the end\" ignores letting go", rms(30000, 8000) > .04, rms(30000, 8000)); smpMidi(&S, 0xB0, 123, 0); run(0, 20000); ok("  all notes off stops it", rms(15000, 5000) < 1e-5, rms(15000, 5000));
    fresh(&A); S.mode = M_LOOP; S.volT = S.vol = 1; double top = 0; srand(1); for (int i = 0; i < 400; i++) { smpMidi(&S, rand() % 3 ? 0x90 : 0x80, 40 + rand() % 50, 1 + rand() % 127); if (i % 50 == 0) smpMidi(&S, 0xB0, 64, i % 100 ? 0 : 127); run(0, 1 + rand() % 2000); for (int k = 0; k < 4000; k++) { if (!(fabs(o[k]) <= .981)) bad = 1; if (fabs(o[k]) > top) top = fabs(o[k]); } } ok("wild playing at full volume stays below the limit", top <= .981, top);
    int on = 0; for (int i = 0; i < NV; i++) on += S.v[i].on && !S.v[i].kill; ok("  no more than 16 notes", on <= POLY, on);
    fresh(&A); S.mode = M_LOOP; for (int i = 0; i < 16; i++) smpMidi(&S, 0x90, 50 + i, 100); run(0, 4800); smpUse(&S, &B); ok("changing the sample: still in use", smpUses(&S, &A), 1); run(0, 48000); ok("  free after the old notes faded", !smpUses(&S, &A), 0);
    B.n = 5; smpPrepare(&B); fresh(&B); for (int i = 0; i < M_N; i++) { S.mode = i; smpMidi(&S, 0x90, 100, 100); run(0, 4800); } B.n = 0; smpPrepare(&B); smpUse(&S, &B); smpMidi(&S, 0x90, 60, 100); run(0, 480); // tiny and empty samples
    A.n = MAXF; A.rate = 48000; smpPrepare(&A); fresh(&A); S.a = MAXF - 4000; for (int i = 0; i < 4; i++) { smpMidi(&S, 0x90, 60 + 12 * i, 100); run(0, 4800); } // longest sample: no reading past the end
    fresh(&A); S.par[P_CUT] = .5f; S.par[P_RES] = 1; smpMidi(&S, 0x90, 60, 127); run(0, 48000); ok("full resonance stays stable", rms(40000, 8000) < .9, rms(40000, 8000));
    float e[4] = {0, 0, .98f, -.98f}; int32_t w[4]; toOut(w, e, 2); ok("full level does not wrap around", !w[0] && w[2] > 2000000000 && w[3] < -2000000000, w[2] / 2147483648.);
    puts(bad ? "ENGINE FAILED" : "ENGINE OK"); return bad;
}
