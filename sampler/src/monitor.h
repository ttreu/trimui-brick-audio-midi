// Lets you hear the input. Input and output may be two sound cards with slightly different speed,
// so a small store sits in between, and it is read a tiny bit faster or slower to keep it half full.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#define MONN 16384
#define MONPER 480 // the input delivers about 10 ms at once
typedef struct { int16_t d[2 * MONN]; volatile unsigned w; unsigned w0; double r; float avg, g, last[2]; int run; } Mon;
static void monPut(Mon *m, const int16_t *b, int n) { // input thread
    unsigned w = m->w; for (int i = 0; i < n; i++, w++) { m->d[2 * (w % MONN)] = b[2 * i]; m->d[2 * (w % MONN) + 1] = b[2 * i + 1]; }
    __sync_synchronize(); m->w = w;
}
static void monGet(Mon *m, float *o, int n, int on) { // sound thread: n frames, -1 to 1
    unsigned w = m->w; __sync_synchronize(); float want = (float)(MONPER + MONPER / 2 + n), have = (float)((double)w - m->r);
    if (m->run && (have > MONN / 2 || (!on && m->g < .0001f))) { m->run = 0; m->w0 = w; }
    if (!m->run && on && (float)(w - m->w0) > want + 8 && m->g < .0001f) { // start with new sound only, also after a gap
        m->r = (double)w - want; have = want; m->run = 1; m->avg = have; m->g = 0;
    }
    m->avg += (have - m->avg) * .01f; float off = (m->avg - want) / want; if (off > 1) off = 1; if (off < -1) off = -1;
    double rate = 1 + off * .004;
    if (m->run && have < (float)n * 1.005f + 3) { m->run = 0; m->w0 = w; } // empty: fade out, then wait until there is enough again
    for (int i = 0; i < n; i++) {
        if (m->run) {
            unsigned k = (unsigned)m->r; float t = (float)(m->r - k);
            for (int c = 0; c < 2; c++) { float a = m->d[2 * ((k - 1) % MONN) + c], b = m->d[2 * (k % MONN) + c], e = m->d[2 * ((k + 1) % MONN) + c], f = m->d[2 * ((k + 2) % MONN) + c], c1 = .5f * (e - a), c2 = a - 2.5f * b + 2 * e - .5f * f, c3 = .5f * (f - a) + 1.5f * (b - e); m->last[c] = (((c3 * t + c2) * t + c1) * t + b) / 32768; }
            m->r += rate; m->g += ((on ? 1.f : 0.f) - m->g) * .004f;
        } else m->g -= m->g * .02f;
        o[2 * i] = m->last[0] * m->g; o[2 * i + 1] = m->last[1] * m->g;
    }
}
