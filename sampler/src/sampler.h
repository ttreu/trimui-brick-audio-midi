// Sampler engine: plain C, no operating system, no allocation. 16 notes from one sample, filter, reverb, limiter.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#define SR 48000.f
#define NV 24      // 16 notes at once, the rest is room for old notes to fade out
#define POLY 16
#define MAXBLOCK 1024
#define MAXF 2880000 // frames, one minute at 48 kHz
#define LEV 4      // the sample in full, half, quarter and eighth resolution, so high notes do not sound harsh
#define PAD 4
#define LOOK 32    // the limiter looks 0.7 ms ahead
enum { P_CUT, P_RES, P_ATT, P_REL, P_REV, P_N };
enum { M_HELD, M_LOOP, M_END, M_N };
typedef struct { int n, rate; float gain; int16_t d[2 * (MAXF * 2 + 64)]; } Sample;
#define OWN 128 // added to the note: a button of the Brick, mod strip and bend of the keyboard do not touch it
typedef struct { int on, held, note, kill, st, a, b, xf, lev, loop, toend; unsigned age; const Sample *s; double pos, rate; float vel, amp, env, s1[2], s2[2], last[2]; } Voice;
typedef struct {
    Voice v[NV]; const Sample *smp; int a, b, mode, pitch, sus; unsigned age; // a, b = start and end of the part that is played
    float bend, mod, lfo, par[P_N], cut, res, by, vol, volT, rest[2];
    float dl[8][4096], lp[8]; int dp; float peak;
    float ahead[LOOK][2], red[LOOK], low; int lat, hold;
} Smp;
static const int RLEN[8] = {1499, 1777, 2053, 2339, 2633, 2917, 3253, 3583};
static float attSec(float x) { return .002f * powf(1500, x); } // 2 ms to 3 s
static float relSec(float x) { return .02f * powf(400, x); }   // 20 ms to 8 s
static float cutHz(float x) { return 40 * powf(400, x); }      // 40 Hz to 16 kHz, 100 % = no filter

/* ---------- Sample ---------- */
static int levLen(int n, int k) { return (n + (1 << k) - 1) >> k; }
static int levAt(int n, int k) { int o = PAD; for (int i = 0; i < k; i++) o += levLen(n, i) + 2 * PAD; return o; } // where a resolution begins
static void smpPrepare(Sample *s) { // after the full resolution was written to d + 2 * PAD
    enum { T = 15 }; float h[T + 1], sum = .5f; h[0] = .5f;
    for (int i = 1; i <= T; i++) { h[i] = i & 1 ? sinf(1.57079633f * i) / (3.14159265f * i) * (.54f + .46f * cosf(3.14159265f * i / (T + 1))) : 0; sum += 2 * h[i]; }
    int top = 1; for (int i = 0; i < 2 * s->n; i++) { int a = s->d[2 * PAD + i]; if (a < 0) a = -a; if (a > top) top = a; }
    s->gain = fminf(.8f * 32768 / (float)top, 8); // quiet recordings are played louder, up to 18 dB
    memset(s->d, 0, 2 * PAD * sizeof *s->d); memset(s->d + 2 * (PAD + s->n), 0, 2 * PAD * sizeof *s->d);
    for (int k = 1; k < LEV; k++) {
        const int16_t *q = s->d + 2 * levAt(s->n, k - 1); int16_t *w = s->d + 2 * levAt(s->n, k); int m = levLen(s->n, k - 1), n = levLen(s->n, k);
        memset(w - 2 * PAD, 0, 2 * PAD * sizeof *w); memset(w + 2 * n, 0, 2 * PAD * sizeof *w);
        for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
            float y = h[0] * q[2 * (2 * i) + c];
            for (int t = 1; t <= T; t += 2) y += h[t] * ((2 * i - t >= 0 ? q[2 * (2 * i - t) + c] : 0) + (2 * i + t < m ? q[2 * (2 * i + t) + c] : 0));
            y /= sum; w[2 * i + c] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : lrintf(y));
        }
    }
}
static inline void fetch(const Sample *s, int at, int n, double p, float *y) { // four points, smooth curve
    if (p < 0) p = 0;
    int i = (int)p; float t = (float)(p - i); if (i >= n) { y[0] = y[1] = 0; return; }
    const int16_t *d = s->d + 2 * (at + i);
    for (int c = 0; c < 2; c++) { float a = d[c - 2], b = d[c], e = d[c + 2], f = d[c + 4], c1 = .5f * (e - a), c2 = a - 2.5f * b + 2 * e - .5f * f, c3 = .5f * (f - a) + 1.5f * (b - e); y[c] = ((c3 * t + c2) * t + c1) * t + b; }
}

/* ---------- Notes ---------- */
static void smpInit(Smp *s) { static const float P[P_N] = {1, 0, 0, .15f, .1f}; memset(s, 0, sizeof *s); memcpy(s->par, P, sizeof P); s->vol = s->volT = .3f; s->cut = cutHz(1); s->by = 1; s->low = 1; for (int i = 0; i < LOOK; i++) s->red[i] = 1; }
static void smpQuiet(Smp *s) { s->sus = 0; for (int i = 0; i < NV; i++) s->v[i].held = s->v[i].toend = 0; }
static void smpUse(Smp *s, const Sample *q) { for (int i = 0; i < NV; i++) if (s->v[i].on) s->v[i].kill = 1; s->smp = q; s->a = 0; s->b = q ? q->n : 0; }
static int smpUses(const Smp *s, const Sample *q) { if (s->smp == q) return 1; for (int i = 0; i < NV; i++) if (s->v[i].on && s->v[i].s == q) return 1; return 0; }
static void smpOn(Smp *s, int note, int vel) {
    const Sample *q = s->smp; if (!q || q->n < 2) return;
    int n = 0; Voice *b = NULL, *o = NULL;
    for (int i = 0; i < NV; i++) { Voice *v = &s->v[i]; if (!v->on || v->kill) continue; if (v->note == note) { v->kill = 1; v->held = 0; } else n++; } // same key again: the old note fades out
    if (n >= POLY) { // all taken: fade out the quietest released note, or the oldest one
        for (int i = 0; i < NV; i++) { Voice *v = &s->v[i]; if (v->on && !v->kill && !v->held && !v->toend && (!o || v->amp * v->vel < o->amp * o->vel)) o = v; }
        if (!o) for (int i = 0; i < NV; i++) { Voice *v = &s->v[i]; if (v->on && !v->kill && (!o || v->age < o->age)) o = v; }
        o->kill = 1; o->held = 0;
    }
    for (int i = 0; i < NV && !b; i++) if (!s->v[i].on) b = &s->v[i];
    if (!b) { for (int i = 0; i < NV; i++) if (s->v[i].kill && (!b || s->v[i].env < b->env)) b = &s->v[i]; s->rest[0] += b->last[0]; s->rest[1] += b->last[1]; } // no room: bridge the jump
    memset(b, 0, sizeof *b); b->s = q; b->note = note; b->held = 1; b->age = ++s->age; b->vel = .25f + .75f * vel / 127.f;
    b->a = s->a < 0 ? 0 : s->a; b->b = s->b > q->n ? q->n : s->b; if (b->b - b->a < 2) return;
    b->loop = s->mode == M_LOOP; b->toend = s->mode == M_END; b->pos = b->a; b->xf = (b->b - b->a) / 4; if (b->xf > q->rate * 3 / 100) b->xf = q->rate * 3 / 100;
    b->rate = (double)powf(2, (float)((note & 127) - 60 + (note == OWN + 60 ? 0 : s->pitch)) / 12) * q->rate / SR;
    for (double r = b->rate; r > 1.3 && b->lev < LEV - 1; r /= 2) b->lev++;
    b->on = 1;
}
static void smpMidi(Smp *s, int st, int a, int b) { // held: 1 = key down, 2 = only the pedal holds it
    st &= 0xF0;
    if (st == 0x90 && b) smpOn(s, a, b);
    else if (st == 0x80 || st == 0x90) { for (int i = 0; i < NV; i++) if (s->v[i].held == 1 && s->v[i].note == a) s->v[i].held = s->sus ? 2 : 0; }
    else if (st == 0xE0) s->bend = ((b << 7 | a) - 8192) / 8192.f * 2; // two semitones
    else if (st == 0xB0 && a == 1) s->mod = b / 127.f;
    else if (st == 0xB0 && a == 64) { s->sus = b >= 64; if (!s->sus) for (int i = 0; i < NV; i++) if (s->v[i].held == 2) s->v[i].held = 0; }
    else if (st == 0xB0 && (a == 120 || a == 123)) smpQuiet(s);
}

/* ---------- Sound ---------- */
static void smpRender(Smp *s, float *out, int n) { // stereo, interleaved
    float mix[16][2], ka = 1 - expf(-1 / (attSec(s->par[P_ATT]) * .4f * SR)), kr = 1 - expf(-1 / (relSec(s->par[P_REL]) * .25f * SR));
    float fb = .70f + .24f * s->par[P_REV], wet = s->par[P_REV] * .55f; s->peak = 0;
    for (int at = 0; at < n; at += 16) {
        int m = n - at < 16 ? n - at : 16; memset(mix, 0, sizeof mix);
        float c0 = s->cut, r0 = s->res, y0 = s->by; s->cut += (cutHz(s->par[P_CUT]) - s->cut) * .05f; s->res += (s->par[P_RES] - s->res) * .05f; s->by += ((s->par[P_CUT] > .995f && s->par[P_RES] < .005f) - s->by) * .02f;
        s->lfo += 5.2f * 16 / SR; if (s->lfo >= 1) s->lfo -= 1;
        double pitch = powf(2, (s->bend + s->mod * .4f * sinf(6.2831853f * s->lfo)) / 12);
        float g0 = tanf(3.14159265f * c0 / SR), gs = (tanf(3.14159265f * s->cut / SR) - g0) / 16, k0 = 1.414f - 1.35f * r0, ks = (1.414f - 1.35f * s->res - k0) / 16, ys = (s->by - y0) / 16;
        for (int j = 0; j < NV; j++) {
            Voice *v = &s->v[j]; if (!v->on) continue;
            const Sample *q = v->s; int base = levAt(q->n, v->lev), len = levLen(q->n, v->lev), L = v->b - v->a - v->xf; double inv = 1. / (1 << v->lev), rate = v->note >= OWN ? v->rate : v->rate * pitch; float gain = q->gain / 32768.f * .5f * v->vel, fade = 1 / (float)(rate * 144);
            for (int i = 0; i < m; i++) {
                float x[2], g = g0 + gs * i, k = k0 + ks * i, by = y0 + ys * i, e = 1;
                fetch(q, base, len, v->pos * inv, x);
                if (v->loop) { double over = v->pos - (v->b - v->xf); if (over > 0) { float z[2], t = (float)(over / v->xf); fetch(q, base, len, (v->pos - L) * inv, z); x[0] += (z[0] - x[0]) * t; x[1] += (z[1] - x[1]) * t; } } // blend the end into the start
                else { e = (float)(v->b - v->pos) * fade; e = e > 1 ? 1 : e < 0 ? 0 : e; } // last 3 ms
                v->pos += rate; if (v->loop) while (v->pos >= v->b) v->pos -= L;
                if (v->kill) v->amp -= v->amp * .004f; // gone in about 20 ms
                else if (!v->held && !v->toend) v->amp -= v->amp * kr;
                else if (!v->st) { v->amp += (1.2f - v->amp) * ka; if (v->amp >= 1) { v->amp = 1; v->st = 1; } }
                v->env += (v->amp - v->env) * .03f; e *= v->env * gain;
                float a1 = 1 / (1 + g * (g + k)), a2 = g * a1;
                for (int c = 0; c < 2; c++) {
                    float v3 = x[c] - v->s2[c], v1 = a1 * v->s1[c] + a2 * v3, v2 = v->s2[c] + a2 * v->s1[c] + g * a2 * v3; v->s1[c] = 2 * v1 - v->s1[c]; v->s2[c] = 2 * v2 - v->s2[c];
                    mix[i][c] += v->last[c] = (v2 + (x[c] - v2) * by) * e;
                }
            }
            if ((!v->loop && v->pos >= v->b) || (v->env < .00005f && v->amp < .00005f && ((!v->held && !v->toend) || v->kill))) v->on = 0;
        }
        for (int i = 0; i < m; i++) {
            for (int c = 0; c < 2; c++) { mix[i][c] += s->rest[c]; s->rest[c] *= .99f; }
            float o[8], sum = 0, l = 0, r = 0; // reverb: eight delay lines that feed each other
            for (int q = 0; q < 8; q++) { o[q] = s->dl[q][(s->dp - RLEN[q]) & 4095]; s->lp[q] += (o[q] - s->lp[q]) * .45f; sum += s->lp[q]; if (q & 1) r += o[q]; else l += o[q]; }
            sum *= .25f;
            for (int q = 0; q < 8; q++) s->dl[q][s->dp] = (q & 1 ? mix[i][1] : mix[i][0]) * .5f + (s->lp[q] - sum) * fb + 1e-15f;
            s->dp = (s->dp + 1) & 4095; s->vol += (s->volT - s->vol) * .002f;
            float y[2] = {(mix[i][0] + l * wet) * s->vol, (mix[i][1] + r * wet) * s->vol};
            float top = fmaxf(fabsf(y[0]), fabsf(y[1])), need = top > .9f ? .9f / top : 1, g = 0; // loud chords are turned down as a whole, so the wave keeps its shape
            if (need <= s->low) { s->low = need; s->hold = LOOK; } else if (s->hold > 0) s->hold--; else s->low += (1 - s->low) * .0001f;
            s->red[s->lat] = s->low; for (int q = 0; q < LOOK; q++) g += s->red[q] * (1.f / LOOK);
            s->ahead[s->lat][0] = y[0]; s->ahead[s->lat][1] = y[1]; s->lat = (s->lat + 1) % LOOK; y[0] = s->ahead[s->lat][0] * g; y[1] = s->ahead[s->lat][1] * g;
            for (int c = 0; c < 2; c++) { float a = fabsf(y[c]); if (a > .98f) { a = .98f; y[c] = y[c] < 0 ? -a : a; } out[2 * (at + i) + c] = y[c]; if (a > s->peak) s->peak = a; }
        }
    }
}
// 32 bit for the sound card. The limiter stays below .98, so nothing wraps around.
static inline void toOut(int32_t *s, const float *f, int n) { for (int i = 0; i < n * 2; i++) s[i] = (int32_t)(f[i] * 2122000000.f); }
