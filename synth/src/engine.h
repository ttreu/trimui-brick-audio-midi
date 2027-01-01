// Synth engine: plain C, no operating system, no allocation. 16 voices, 2 oscillators or FM, filter, reverb.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#define SR 48000.f
#define NV 20   // 16 notes at once, the rest is room for old notes to fade out
#define POLY 16
#define MAXBLOCK 1024
enum { P_CUT, P_RES, P_ATT, P_REL, P_REV, P_N };
enum { SAW, PULSE, TRI, SINE, FM };
#define LOOK 32 // the limiter looks 0.7 ms ahead
typedef struct {
    const char *name; int w1, w2; float det, oct2, sub, noise;  // oct2 = ratio of oscillator 2
    float dec, sus, fenv, fdec, fsus;                            // amp decay (s), sustain, filter envelope (octaves), decay (s), sustain
    float ratio, index, idec;                                    // FM: ratio, depth, decay (s)
    int mono; float glide, gain, p[P_N];                         // start values for the knobs, 0 to 1
} Sound;
static const Sound SOUNDS[] = {
    {"Warm pad",   SAW,   SAW,   9,  1,  .3f, 0,     2,   .8f, 1.5f, 2.5f, .5f,  0,  0,   0,    0, 0,    .8f, {.48f, .15f, .62f, .66f, .55f}},
    {"Soft keys",  FM,    SINE,  0,  1,  0,   0,     1.6f,.15f,0,    1,    0,    1,  2.2f,.5f,  0, 0,   1.1f, {.80f, .00f, .06f, .42f, .30f}},
    {"Bass",       SAW,   PULSE, 5,  .5f,.5f, 0,     .5f, .6f, 2.5f, .22f, .15f, 0,  0,   0,    1, .03f, 1.7f, {.36f, .30f, .04f, .25f, .05f}},
    {"Lead",       PULSE, SAW,   7,  1,  0,   0,     .4f, .8f, 1.5f, .5f,  .4f,  0,  0,   0,    1, .06f, 1.5f, {.60f, .30f, .08f, .36f, .35f}},
    {"Strings",    SAW,   SAW,   14, 2,  0,   .01f,  1,   .9f, .6f,  1.5f, .6f,  0,  0,   0,    0, 0,    .9f, {.60f, .08f, .55f, .56f, .60f}},
    {"Pluck",      SAW,   PULSE, 4,  1,  0,   0,     .7f, 0,   3.2f, .18f, 0,    0,  0,   0,    0, 0,   1.1f, {.38f, .35f, .02f, .48f, .45f}},
    {"Organ",      SINE,  SINE,  1,  2,  .6f, 0,     .1f, 1,   0,    1,    1,    0,  0,   0,    0, 0,    .8f, {.85f, .00f, .07f, .20f, .30f}},
    {"Bell",       FM,    SINE,  0,  1,  0,   0,     3,   0,   0,    1,    0,    3.5f,2.8f,1.4f,0, 0,    .8f, {.90f, .00f, .02f, .70f, .65f}},
};
#define NSOUND ((int)(sizeof SOUNDS / sizeof *SOUNDS))
typedef struct { int on, held, note; unsigned age; float f, tf, vel, ph[3], amp, env, flt, idx, s1, s2, g, k, last, res, lastx, resx, vs, is, fs; int st, snd, fix, kill; } Voice;
typedef struct {
    Voice v[NV]; int snd, sus; unsigned age; float bend, mod, lfo, par[P_N], cut, vol, volT; uint32_t rnd;
    int keys[16], nkeys; // mono: stack of held keys
    float dl[8][4096], lp[8]; int dp; // reverb
    float peak;
    float ahead[LOOK][2], red[LOOK], low; int lat, hold; // limiter
} Synth;
static float sineTab[2049];
static const int RLEN[8] = {1499, 1777, 2053, 2339, 2633, 2917, 3253, 3583};

static inline float sine(float p) { p = (p - floorf(p)) * 2048; int i = (int)p; return sineTab[i] + (sineTab[i + 1] - sineTab[i]) * (p - i); } // p in turns
static inline float blep(float t, float dt) { // rounds off the steps, otherwise high notes sound harsh
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}
static inline float osc(int w, float *ph, float dt) {
    float p = *ph, y; *ph += dt; if (*ph >= 1) *ph -= 1;
    if (w == SAW) return 2 * p - 1 - blep(p, dt);
    if (w == PULSE) { float q = p + .55f; if (q >= 1) q -= 1; y = p < .45f ? 1 : -1; return .8f * (y + blep(p, dt) - blep(q, dt)); }
    if (w == TRI) return 4 * fabsf(p - .5f) - 1;
    return sine(p);
}
static float attSec(float x) { return .002f * powf(1500, x); } // 2 ms to 3 s
static float relSec(float x) { return .02f * powf(400, x); }   // 20 ms to 8 s
static float cutHz(float x) { return 40 * powf(400, x); }      // 40 Hz to 16 kHz
static float noteHz(int n) { return 440 * powf(2, (n - 69) / 12.f); }

static void synSound(Synth *s, int i) { s->snd = i; memcpy(s->par, SOUNDS[i].p, sizeof s->par); for (int k = 0; k < NV; k++) s->v[k].held = 0; s->nkeys = 0; }
static void synInit(Synth *s) {
    for (int i = 0; i < 2049; i++) sineTab[i] = sinf(i * 6.28318531f / 2048);
    memset(s, 0, sizeof *s); s->rnd = 1; s->vol = s->volT = .3f; s->low = 1; for (int i = 0; i < LOOK; i++) s->red[i] = 1; synSound(s, 0); s->cut = cutHz(s->par[P_CUT]);
}
static void start(Synth *s, Voice *v, int note, float vel, int legato) {
    v->kill = 0; v->note = note; v->held = 1; v->tf = noteHz(note); v->age = ++s->age; v->vel = vel;
    if (legato) return;
    v->fix = v->on && (v->fix || v->snd != s->snd); v->snd = s->snd; // a voice that still sounds: bridge the jump, see synRender
    // amp keeps its value, so a stolen voice does not click
    if (!v->on) { v->amp = v->env = v->last = v->res = v->lastx = v->resx = 0; v->vs = vel; v->is = v->fs = 1; v->s1 = v->s2 = 0; v->ph[0] = 0; v->ph[1] = SOUNDS[s->snd].w1 == FM ? 0 : .37f; v->ph[2] = 0; }
    if (!SOUNDS[s->snd].mono || !v->on) v->f = v->tf;
    v->on = 1; v->st = 0; v->flt = 1; v->idx = 1;
}
static void synOn(Synth *s, int note, int vel) {
    const Sound *d = &SOUNDS[s->snd]; float a = .25f + .75f * vel / 127.f;
    if (d->mono) {
        for (int i = 1; i < NV; i++) s->v[i].held = 0;
        int leg = s->nkeys > 0 && s->v[0].on && s->v[0].held;
        for (int i = 0; i < s->nkeys; i++) if (s->keys[i] == note) { memmove(s->keys + i, s->keys + i + 1, sizeof(int) * (size_t)(s->nkeys - i - 1)); s->nkeys--; break; }
        if (s->nkeys == 16) { memmove(s->keys, s->keys + 1, sizeof(int) * 15); s->nkeys--; }
        s->keys[s->nkeys++] = note; start(s, &s->v[0], note, a, leg); return;
    }
    Voice *b = NULL;
    int n = 0;
    for (int i = 0; i < NV; i++) if (s->v[i].on && !s->v[i].kill) { n++; if (s->v[i].note == note && s->v[i].snd == s->snd) b = &s->v[i]; } // same key again
    if (!b && n >= POLY) { // all taken: fade out the quietest released note, or the oldest one
        Voice *o = NULL;
        for (int i = 0; i < NV; i++) { Voice *v = &s->v[i]; if (v->on && !v->kill && !v->held && (!o || v->amp * v->vel < o->amp * o->vel)) o = v; }
        if (!o) for (int i = 0; i < NV; i++) { Voice *v = &s->v[i]; if (v->on && !v->kill && (!o || v->age < o->age)) o = v; }
        o->kill = 1; o->held = 0;
    }
    for (int i = 0; i < NV && !b; i++) if (!s->v[i].on) b = &s->v[i];
    if (!b) for (int i = 0; i < NV; i++) if (s->v[i].kill && (!b || s->v[i].env < b->env)) b = &s->v[i]; // more new notes than room: the one that faded most
    start(s, b, note, a, 0);
}
static void synOff(Synth *s, int note) { // held: 1 = key down, 2 = only the pedal holds it
    if (SOUNDS[s->snd].mono) {
        for (int i = 0; i < s->nkeys; i++) if (s->keys[i] == note) { memmove(s->keys + i, s->keys + i + 1, sizeof(int) * (size_t)(s->nkeys - i - 1)); s->nkeys--; break; }
        if (s->nkeys) { start(s, &s->v[0], s->keys[s->nkeys - 1], s->v[0].vel, 1); return; }
    }
    for (int i = 0; i < NV; i++) if (s->v[i].held == 1 && s->v[i].note == note) s->v[i].held = s->sus ? 2 : 0;
}
static void synQuiet(Synth *s) { s->nkeys = 0; s->sus = 0; for (int i = 0; i < NV; i++) s->v[i].held = 0; }
static void synMidi(Synth *s, int st, int a, int b) {
    st &= 0xF0;
    if (st == 0x90 && b) synOn(s, a, b);
    else if (st == 0x80 || st == 0x90) synOff(s, a);
    else if (st == 0xE0) s->bend = ((b << 7 | a) - 8192) / 8192.f * 2; // two semitones
    else if (st == 0xB0 && a == 1) s->mod = b / 127.f;
    else if (st == 0xB0 && a == 64) { s->sus = b >= 64; if (!s->sus) for (int i = 0; i < NV; i++) if (s->v[i].held == 2) s->v[i].held = 0; }
    else if (st == 0xB0 && (a == 120 || a == 123)) synQuiet(s);
}
static void synRender(Synth *s, float *out, int n) { // stereo, interleaved
    float mix[16][2];
    float ka = 1 - expf(-1 / (attSec(s->par[P_ATT]) * .4f * SR)), kr = 1 - expf(-1 / (relSec(s->par[P_REL]) * .25f * SR));
    float kdV[NV], kfV[NV], kiV[NV], kgV[NV], detV[NV];
    for (int j = 0; j < NV; j++) { // a ringing voice keeps its own sound when another one is chosen
        const Sound *d = &SOUNDS[s->v[j].snd]; kdV[j] = 1 - expf(-1 / (d->dec * .4f * SR)); kfV[j] = 1 - expf(-1 / (d->fdec * .5f * SR)); kiV[j] = d->idec > 0 ? 1 - expf(-1 / (d->idec * .5f * SR)) : 0;
        detV[j] = powf(2, d->det / 1200); kgV[j] = d->glide > 0 ? 1 - expf(-16 / (d->glide * .4f * SR)) : 1;
    }
    float fb = .70f + .24f * s->par[P_REV], wet = s->par[P_REV] * .55f; s->peak = 0;
    for (int at = 0; at < n; at += 16) {
        int m = n - at < 16 ? n - at : 16; memset(mix, 0, sizeof mix);
        s->cut += (cutHz(s->par[P_CUT]) - s->cut) * .05f; s->lfo += 5.2f * 16 / SR; if (s->lfo >= 1) s->lfo -= 1;
        float pitch = powf(2, (s->bend + s->mod * .4f * sine(s->lfo)) / 12);
        for (int j = 0; j < NV; j++) {
            Voice *v = &s->v[j]; if (!v->on) continue;
            const Sound *d = &SOUNDS[v->snd]; float det = detV[j], kd = kdV[j], kf = kfV[j], ki = kiV[j], kg = kgV[j];
            v->f += (v->tf - v->f) * kg; v->fs += (v->flt - v->fs) * .3f;
            float f = v->f * pitch, d1 = f / det / SR, d2 = f * det * d->oct2 / SR, d3 = f * .5f / SR;
            if (d->w1 == FM) { d1 = f / SR; d2 = f * d->ratio / SR; }
            if (d1 > .45f) d1 = .45f;
            if (d2 > .45f) d2 = .45f;
            float fc = s->cut * powf(2, d->fenv * v->fs * v->vs + (v->note - 60) / 24.f); if (fc > 18000) fc = 18000; if (fc < 30) fc = 30;
            float g = tanf(3.14159265f * fc / SR), k = 2 - 1.9f * s->par[P_RES], pan = .5f + ((j & 1) ? 1 : -1) * (d->mono ? 0 : .06f + .03f * (j >> 1)), pl = sqrtf(1 - pan) * 1.414f, pr = sqrtf(pan) * 1.414f;
            if (v->g == 0) { v->g = g; v->k = k; }
            float gs = (g - v->g) / 16, ks = (k - v->k) / 16;
            for (int i = 0; i < m; i++) {
                float x; v->vs += (v->vel - v->vs) * .01f; v->is += (v->idx - v->is) * .01f; // velocity and FM depth never jump
                if (d->w1 == FM) { float o = sine(v->ph[1]) * d->index * (.25f + .75f * v->vs) * v->is * .159f; v->ph[1] += d2; if (v->ph[1] >= 1) v->ph[1] -= 1; x = sine(v->ph[0] + o) * 1.2f; v->ph[0] += d1; if (v->ph[0] >= 1) v->ph[0] -= 1; v->idx -= v->idx * ki; }
                else x = (osc(d->w1, &v->ph[0], d1) + osc(d->w2, &v->ph[1], d2)) * .5f;
                if (d->sub > 0) x += d->sub * osc(SINE, &v->ph[2], d3);
                if (d->noise > 0) { s->rnd = s->rnd * 1664525u + 1013904223u; x += d->noise * ((int32_t)s->rnd / 2147483648.f); }
                if (v->fix) v->resx = v->lastx - x;
                x += v->resx; v->resx *= .99f; v->lastx = x;
                v->g += gs; v->k += ks; // filter, low-pass
                float a1 = 1 / (1 + v->g * (v->g + v->k)), a2 = v->g * a1, v3 = x - v->s2, v1 = a1 * v->s1 + a2 * v3, v2 = v->s2 + a2 * v->s1 + v->g * a2 * v3;
                v->s1 = 2 * v1 - v->s1; v->s2 = 2 * v2 - v->s2;
                if (v->kill) v->amp -= v->amp * .004f; // gone in about 20 ms
                else if (!v->held) v->amp -= v->amp * kr;
                else if (!v->st) { v->amp += (1.2f - v->amp) * ka; if (v->amp >= 1) { v->amp = 1; v->st = 1; } }
                else v->amp += (d->sus - v->amp) * kd;
                v->flt += (d->fsus - v->flt) * kf;
                v->env += (v->amp - v->env) * .02f; // about 1 ms, so no note starts with a corner
                float y = v2 * v->env * v->vs * d->gain * .3f;
                if (v->fix) { v->res = v->last - y; v->fix = 0; }
                y += v->res; v->res *= .99f; v->last = y; mix[i][0] += y * pl; mix[i][1] += y * pr;
            }
            if (v->amp < .00005f && v->env < .00005f && (!v->held || (v->st && d->sus == 0))) { v->on = 0; v->g = 0; }
        }
        for (int i = 0; i < m; i++) { // reverb: eight delay lines that feed each other
            float o[8], sum = 0, l = 0, r = 0;
            for (int q = 0; q < 8; q++) { o[q] = s->dl[q][(s->dp - RLEN[q]) & 4095]; s->lp[q] += (o[q] - s->lp[q]) * .45f; sum += s->lp[q]; if (q & 1) r += o[q]; else l += o[q]; }
            sum *= .25f;
            for (int q = 0; q < 8; q++) s->dl[q][s->dp] = (q & 1 ? mix[i][1] : mix[i][0]) * .5f + (s->lp[q] - sum) * fb + 1e-15f;
            s->dp = (s->dp + 1) & 4095; s->vol += (s->volT - s->vol) * .002f;
            float y[2] = {(mix[i][0] + l * wet) * s->vol, (mix[i][1] + r * wet) * s->vol};
            // One note never reaches the limit, even at full volume. Big chords are turned down as a whole, so the wave keeps its shape.
            float top = fmaxf(fabsf(y[0]), fabsf(y[1])), need = top > .9f ? .9f / top : 1, g = 0;
            if (need <= s->low) { s->low = need; s->hold = LOOK; } else if (s->hold > 0) s->hold--; else s->low += (1 - s->low) * .0001f; // back in about 0.2 s
            s->red[s->lat] = s->low; for (int q = 0; q < LOOK; q++) g += s->red[q] * (1.f / LOOK);
            s->ahead[s->lat][0] = y[0]; s->ahead[s->lat][1] = y[1]; s->lat = (s->lat + 1) % LOOK; y[0] = s->ahead[s->lat][0] * g; y[1] = s->ahead[s->lat][1] * g;
            for (int c = 0; c < 2; c++) {
                float a = fabsf(y[c]); if (a > .98f) { a = .98f; y[c] = y[c] < 0 ? -a : a; } // safety only
                out[2 * (at + i) + c] = y[c]; if (a > s->peak) s->peak = a;
            }
        }
    }
}
// 32 bit for the sound card. The limiter stays below .98, so nothing wraps around.
static inline void toOut(int32_t *s, const float *f, int n) { for (int i = 0; i < n * 2; i++) s[i] = (int32_t)(f[i] * 2122000000.f); }
