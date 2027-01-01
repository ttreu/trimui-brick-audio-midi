// Sampler for the TrimUI Brick: record or load a sound, choose a part of it, play it with a MIDI keyboard.
#include "../../audio-test/src/audio.h"
#include "../../audio-test/src/font.h"
#include "sampler.h"
#include "files.h"
#include "monitor.h"
#include "../../synth/src/keys.h"
#include "../../synth/src/out.h"
#include "../../synth/src/usbport.h"
#include <math.h>
#include <pthread.h>
#include <time.h>
#define W 1024
#define HH 768

/* ---------- Screen ---------- */
static SDL_Renderer *R; static SDL_Texture *atlas;
typedef struct { Uint8 r, g, b; } C;
static const C BG = {22, 24, 29}, PANEL = {34, 37, 44}, SEL = {58, 63, 75}, TXT = {238, 238, 234}, DIM = {158, 163, 174},
               ORANGE = {240, 122, 52}, GREEN = {112, 206, 140}, RED = {240, 88, 80}, YELLOW = {240, 200, 90};
static void rect(float x, float y, float w, float h, C c) { SDL_FRect q = {x, y, w, h}; SDL_SetRenderDrawColor(R, c.r, c.g, c.b, 255); SDL_RenderFillRectF(R, &q); }
static unsigned utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s; unsigned c = *p++;
    if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
    else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p++; }
    *s = (const char *)p; return c;
}
// Draw text, maxw > 0 shortens with "…". Returns the width.
static float text(int f, float x, float y, const char *s, C c, float maxw) {
    float x0 = x; const char *p = s; unsigned u;
    SDL_SetTextureColorMod(atlas, c.r, c.g, c.b);
    while (*p) {
        u = utf8(&p); const Glyph *g = NULL;
        for (int i = 0; i < NGLYPH; i++) if (glyphs[f][i].code == u) { g = &glyphs[f][i]; break; }
        if (!g) continue;
        int cut = maxw > 0 && *p && x + g->adv * 2.2f - x0 > maxw;
        if (cut) for (int i = 0; i < NGLYPH; i++) if (glyphs[f][i].code == 0x2026) g = &glyphs[f][i];
        SDL_Rect a = {g->x, g->y, g->w, g->h}; SDL_FRect b = {x + g->ox, y + g->oy, g->w, g->h};
        SDL_RenderCopyF(R, atlas, &a, &b); x += g->adv;
        if (cut) break;
    }
    return x - x0;
}
static float width(int f, const char *s) { float w = 0; while (*s) { unsigned u = utf8(&s); for (int i = 0; i < NGLYPH; i++) if (glyphs[f][i].code == u) { w += glyphs[f][i].adv; break; } } return w; }

/* ---------- Messages to the sound thread ---------- */
enum { E_SMP = 1, E_A, E_B, E_MODE, E_PITCH, E_PAR, E_VOL };
static Mon mon; static SDL_atomic_t monOn; // the input, to be heard at once
typedef struct { int st, a, b; double t; } Ev;
static Ev ring[256]; static SDL_atomic_t rd, wr; static SDL_mutex *mx;
static volatile Uint8 down[128];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6; } // ms
static void midiSend(int st, int a, int b) {
    SDL_LockMutex(mx); int w = SDL_AtomicGet(&wr), n = (w + 1) & 255;
    if (n != SDL_AtomicGet(&rd)) { ring[w] = (Ev){st, a, b, now()}; SDL_AtomicSet(&wr, n); }
    int t = st & 0xF0; if (t == 0x90 && b) down[a & 127] = 1; else if (t == 0x80 || t == 0x90) down[a & 127] = 0; else if (t == 0xB0 && a == 123) memset((void *)down, 0, 128);
    SDL_UnlockMutex(mx);
}

/* ---------- Sound (own thread) ---------- */
static Sample smp[2]; static int cur; // one plays, the other one is for loading and recording
static Smp S; static SDL_Thread *sndTh; static SDL_atomic_t sndRun, sndOn, used; // used: bit 0 and 1 = this sample is still heard
static Dev sndDev; static int sndPer, sndCnt; static OutInfo info; static char sndErr[96];
static volatile float load, late, lateMax; static volatile int drops, heads[POLY], nheads;
static void handle(const Ev *e) {
    if (e->st == E_SMP) smpUse(&S, &smp[e->a]); else if (e->st == E_A) S.a = e->a; else if (e->st == E_B) S.b = e->a; else if (e->st == E_MODE) S.mode = e->a; else if (e->st == E_PITCH) S.pitch = e->a;
    else if (e->st == E_PAR) S.par[e->a] = e->b / 100.f; else if (e->st == E_VOL) S.volT = e->b * e->b / 10000.f; else smpMidi(&S, e->st, e->a, e->b);
}
static void publish(void) {
    SDL_AtomicSet(&used, smpUses(&S, &smp[0]) | smpUses(&S, &smp[1]) << 1);
    int n = 0; for (int i = 0; i < NV && n < POLY; i++) if (S.v[i].on && !S.v[i].kill && S.v[i].s == S.smp) heads[n++] = (int)S.v[i].pos;
    nheads = n;
}
static int SDLCALL sndLoop(void *u) {
    (void)u; static float f[MAXBLOCK * 2]; static int32_t s[MAXBLOCK * 2]; char err[96] = ""; int seen = 0;
#ifdef __aarch64__
    __asm__ volatile("msr fpcr, %0" :: "r"(1ul << 24)); // treat tiny numbers as zero, they would slow down the fading reverb
#endif
#ifdef __linux__
    struct sched_param sp = {.sched_priority = 40}; int pr = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp); fprintf(stderr, "Sound thread: %s\n", pr ? "normal priority" : "real-time priority");
#endif
    void *h = out_open(sndDev.pcm, sndPer, sndCnt, &info, err, sizeof err);
    if (h) {
        SDL_AtomicSet(&sndOn, 1); lateMax = 0; late = 0; drops = 0; float avg = 0;
        while (SDL_AtomicGet(&sndRun)) {
            int n = out_ready(h);
            if (info.drops != seen) { int heard = S.peak > .0001f || mon.g > .01f; seen = info.drops; drops += heard; fprintf(stderr, "Dropout %d, load %.0f %%%s\n", seen, avg * 100, heard ? "" : ", in silence, not counted"); } // switching the bottom port disturbs the sound for a moment
            if (n < 0) { snprintf(err, sizeof err, "Connection lost"); break; }
            if (!n) continue;
            n = SDL_min(SDL_min(n, info.period), MAXBLOCK);
            double t0 = now(); int r = SDL_AtomicGet(&rd), w = SDL_AtomicGet(&wr);
            for (; r != w; r = (r + 1) & 255) {
                const Ev *e = &ring[r]; handle(e);
                if ((e->st & 0xF0) == 0x90 && e->b) { float d = (float)(t0 - e->t) + out_delay(h) / 48.f; late = late > 0 ? late * .8f + d * .2f : d; if (d > lateMax) lateMax = d; }
            }
            SDL_AtomicSet(&rd, r);
            smpRender(&S, f, n); publish(); { static float m[MAXBLOCK * 2]; monGet(&mon, m, n, SDL_AtomicGet(&monOn)); for (int i = 0; i < 2 * n; i++) f[i] = SDL_clamp(f[i] + m[i] * S.vol, -.98f, .98f); } toOut(s, f, n);
            float l = (float)(now() - t0) * 48 / n; avg += (l - avg) * .05f; load = avg;
            if (out_write(h, s, n) < 0) { snprintf(err, sizeof err, "Connection lost"); break; }
        }
        out_close(h);
    }
    fprintf(stderr, "Output closed: %s, dropouts %d, %d of them heard, load %.0f %%, key to sound %.1f ms, at most %.1f ms\n", err[0] ? err : "ok", info.drops, drops, load * 100, late, lateMax);
    snprintf(sndErr, sizeof sndErr, "%s", err); SDL_AtomicSet(&sndOn, err[0] ? -1 : 0); return 0;
}

/* ---------- Input (own thread) ---------- */
static Dev inDev; static SDL_Thread *inTh; static SDL_atomic_t inRun, recOn, recN, inEnd; static char inErr[96]; static volatile float inTop; static volatile int inOpp; static Sample *recTo;
static int SDLCALL inLoop(void *u) {
    (void)u; static int16_t b[2 * 1024];
#ifdef __linux__
    struct sched_param sp = {.sched_priority = 30}; pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
#endif
    void *h = au_open(&inDev, 1, inErr, sizeof inErr);
    while (h && SDL_AtomicGet(&inRun)) {
        int n = au_read(h, b, 1024); if (n < 0) { snprintf(inErr, sizeof inErr, "%s", au_error(n)); break; }
        int top = 0; for (int i = 0; i < 2 * n; i++) { int a = abs(b[i]); if (a > top) top = a; }
        float t = (float)top / 32768.f; if (t > inTop) inTop = t;
        monPut(&mon, b, n); int op = opposite(b, n); if (top > 300) inOpp = op ? SDL_min(inOpp + 1, 40) : SDL_max(inOpp - 4, 0);
        if (SDL_AtomicGet(&recOn)) { int k = SDL_AtomicGet(&recN), m = SDL_min(n, MAXF - k); memcpy(recTo->d + 2 * (PAD + k), b, (size_t)m * 4); SDL_AtomicSet(&recN, k + m); if (k + m == MAXF) SDL_AtomicSet(&recOn, 0); }
    }
    if (h) au_close(h);
    SDL_AtomicSet(&inEnd, 1); return 0;
}
static void inStop(void) { if (!inTh) return; SDL_AtomicSet(&inRun, 0); SDL_WaitThread(inTh, NULL); inTh = NULL; }
static void inStart(const Dev *d) { inStop(); inDev = *d; inErr[0] = 0; inTop = 0; inOpp = 0; SDL_AtomicSet(&inEnd, 0); SDL_AtomicSet(&inRun, 1); inTh = SDL_CreateThread(inLoop, "input", NULL); }

/* ---------- App ---------- */
enum { SAMPLE, INPUT, REC, MON, START, END, PLAY, PITCH, VOLUME, OUT, CUT, RES, ATT, REL, REV, SPEED, SAVE, ROWS };
static const struct { const char *n; int per, cnt; } SP[] = {{"very fast", 128, 2}, {"fast", 256, 2}, {"safe", 512, 2}, {"very safe", 1024, 3}};
static const char *MODES[] = {"while held", "loop", "to the end"};
static Devs D; static int row, iOut, iIn, vol = 40, speed = 1, hear = 1, opp, quit, rep, reps, rec; static unsigned sig; static Uint32 repAt, inFail;
static char name[128], wantIn[96], lastName[128]; static Set set, saved; static float wav[2][968]; static float meter;
static SDL_Thread *midiTh; static SDL_Joystick *joy; static int axis[2];
static void sndStop(void) { SDL_AtomicSet(&sndRun, 0); if (sndTh) SDL_WaitThread(sndTh, NULL); sndTh = NULL; SDL_AtomicSet(&sndOn, 0); }
static void sndStart(void) { sndStop(); if (!D.nout) return; sndDev = D.out[iOut]; sndPer = SP[speed].per; sndCnt = SP[speed].cnt; sndErr[0] = 0; SDL_AtomicSet(&sndRun, 1); sndTh = SDL_CreateThread(sndLoop, "sound", NULL); }
static Sample *spare(void) { // the sample that is not playing, once its last notes have faded
    int o = !cur;
    for (int i = 0; i < 300 && SDL_AtomicGet(&sndOn) == 1; i++) { if (!(SDL_AtomicGet(&used) >> o & 1)) return &smp[o]; SDL_Delay(5); }
    sndStop(); for (int r = SDL_AtomicGet(&rd); r != SDL_AtomicGet(&wr); r = (r + 1) & 255, SDL_AtomicSet(&rd, r)) handle(&ring[r]); // no sound running: do it here
    memset(S.v, 0, sizeof S.v); publish(); sndStart(); return &smp[o];
}
static void sendSet(void) { midiSend(E_A, set.a, 0); midiSend(E_B, set.b, 0); midiSend(E_MODE, set.mode, 0); midiSend(E_PITCH, set.pitch, 0); for (int i = 0; i < P_N; i++) midiSend(E_PAR, i, set.par[i]); }
static void keep(void) { if (name[0] && memcmp(&set, &saved, sizeof set)) { if (setWrite(name, &set)) fprintf(stderr, "Could not write the settings of %s\n", name); saved = set; } }
static void use(const char *n) { // the spare sample is ready: play it from now on
    cur = !cur; snprintf(name, sizeof name, "%s", n); midiSend(E_SMP, cur, 0); sendSet(); const Sample *s = &smp[cur]; opp = opposite(s->d + 2 * PAD, s->n);
    for (int x = 0; x < 968; x++) { int a = (int)((int64_t)s->n * x / 968), b = (int)((int64_t)s->n * (x + 1) / 968), lo = 0, hi = 0; if (b <= a && a < s->n) b = a + 1; for (int i = a; i < b; i++) { for (int c = 0; c < 2; c++) { int v = s->d[2 * (PAD + i) + c]; if (v < lo) lo = v; if (v > hi) hi = v; } } wav[0][x] = (float)lo * s->gain / 32768; wav[1][x] = (float)hi * s->gain / 32768; }
}
static void loadFile(int i) {
    if (!nfiles) return;
    if (rec) { snprintf(msg, sizeof msg, "Stop the recording first"); return; }
    keep(); i = (i + nfiles) % nfiles; Sample *s = spare(); double t = now(); const char *e = wavRead(files[i], s);
    setRead(files[i], s, &set); saved = set; use(files[i]); fprintf(stderr, "Sample %s: %d frames, %d Hz, %.0f ms to load\n", files[i], s->n, s->rate, now() - t); if (e) snprintf(msg, sizeof msg, "%s", e);
}
static void recStart(void) {
    if (!D.nin) { snprintf(msg, sizeof msg, "No input found"); return; }
    recTo = spare(); SDL_AtomicSet(&recN, 0); SDL_AtomicSet(&recOn, 1); rec = 1; msg[0] = 0; if (!inTh) inStart(&D.in[iIn]);
    fprintf(stderr, "Recording from %s\n", D.in[iIn].label);
}
static void recStop(void) { // keep it at once as a file, so nothing gets lost
    int ended = SDL_AtomicGet(&recN) >= MAXF; char n[64]; rec = 0; inStop(); SDL_AtomicSet(&recOn, 0); Sample *s = recTo; s->n = SDL_AtomicGet(&recN); s->rate = RATE; fprintf(stderr, "Recorded %d frames %s\n", s->n, inErr);
    if (s->n < 2400) { snprintf(msg, sizeof msg, inErr[0] ? "Input: %s" : "Too short", inErr); s->n = 0; return; }
    smpPrepare(s); keep(); freeName(n, sizeof n, "rec"); int bad = wavWrite(n, s, 0, s->n);
    Set d; setRead(n, s, &d); set = d; findSound(s, &set.a, &set.b); saved = d; use(n); keep(); listFiles();
    snprintf(msg, sizeof msg, bad ? "Could not save the recording, is the card full?" : ended ? "One minute is full, saved as %s" : opp ? "%s: sides are opposite, check the cable" : "Saved as %s", n); if (bad) name[0] = 0;
}
static void saveCut(void) {
    if (!name[0] || rec) { snprintf(msg, sizeof msg, rec ? "Stop the recording first" : "Nothing to save"); return; }
    char n[64]; freeName(n, sizeof n, "cut"); const Sample *s = &smp[cur];
    if (wavWrite(n, s, set.a, set.b)) { snprintf(msg, sizeof msg, "Could not save, is the card full?"); return; }
    Set c = set; c.a = 0; c.b = set.b - set.a; setWrite(n, &c); listFiles(); int i = findFile(n); if (i >= 0) loadFile(i);
    snprintf(msg, sizeof msg, "Saved as %s", n);
}
static void rescan(int first) { // a new USB sound card is used at once, otherwise stay with the chosen output
    char old[64] = ""; int usb = 0; if (D.nout) { snprintf(old, 64, "%s", D.out[iOut].label); for (int i = 0; i < D.nout; i++) usb |= D.out[i].usb; }
    if (!rec) inStop();
    sndStop(); au_scan(&D, "report.txt"); iOut = iIn = 0; inFail = 0;
    for (int i = 0; i < D.nout; i++) if (!strcmp(D.out[i].label, old) && (usb || !D.out[0].usb)) iOut = i;
    if (D.nin > 1 && D.in[1].usb) iIn = 1; // the line input of the CB5
    for (int i = 0; i < D.nin; i++) if (!strcmp(D.in[i].pcm, wantIn)) iIn = i;
    if (!first) snprintf(msg, sizeof msg, "Sound now on: %s", D.nout ? D.out[iOut].label : "nothing");
    sndStart();
}
static void act(int dx, int ok) {
    const Sample *s = &smp[cur]; msg[0] = 0;
    if (row == SAMPLE && dx) loadFile(findFile(name) + dx);
    if (row == INPUT && dx && D.nin) { if (rec) snprintf(msg, sizeof msg, "Stop the recording first"); else { inStop(); inFail = 0; iIn = (iIn + dx + D.nin) % D.nin; snprintf(wantIn, sizeof wantIn, "%s", D.in[iIn].pcm); } }
    if (row == REC && ok) { if (rec) recStop(); else recStart(); }
    if ((row == START || row == END) && dx && s->n > 0) { // one press = 2 ms, held = faster and faster
        int st = (int)fminf((float)s->rate * .002f * powf(1.12f, (float)reps), (float)s->n / 120 + 1), min = SDL_min(s->rate / 100, s->n); if (st < 1) st = 1;
        if (row == START) { set.a = SDL_clamp(set.a + dx * st, 0, SDL_max(set.b - min, 0)); midiSend(E_A, set.a, 0); } else { set.b = SDL_clamp(set.b + dx * st, SDL_min(set.a + min, s->n), s->n); midiSend(E_B, set.b, 0); }
    }
    if (row == MON && dx) hear = !hear;
    if (row == PLAY && dx) { set.mode = (set.mode + dx + M_N) % M_N; midiSend(E_MODE, set.mode, 0); }
    if (row == PITCH && dx) { set.pitch = SDL_clamp(set.pitch + dx, -24, 24); midiSend(E_PITCH, set.pitch, 0); }
    if (row >= CUT && row <= REV && dx) { int k = row - CUT; set.par[k] = SDL_clamp(set.par[k] + dx * 5, 0, 100); midiSend(E_PAR, k, set.par[k]); }
    if (row == VOLUME && dx) { vol = SDL_clamp(vol + dx * 5, 0, 100); midiSend(E_VOL, 0, vol); }
    if (row == OUT && dx && D.nout > 1) { iOut = (iOut + dx + D.nout) % D.nout; sndStart(); }
    if (row == SPEED && dx) { int v = SDL_clamp(speed + dx, 0, 3); if (v != speed) { speed = v; sndStart(); } }
    if (row == SAVE && ok) saveCut();
}
static void hold(int dx) { rep = dx; reps = 0; repAt = SDL_GetTicks() + 350; if (dx) act(dx, 0); } // keep pressed = keep turning
static void move(int dy) { row = (row + dy + ROWS) % ROWS; rep = 0; }
static void side(int dx) { if (dx) hold(dx); else rep = 0; }
static void pad(int b, int on) { static const int N[4] = {64, 60, 67, 72}; /* B A Y X, A = original pitch */ if (b < 4) midiSend(on ? 0x90 : 0x80, OWN + N[b], on ? 100 : 0); } // play without a keyboard
static void button(int b) {
    if (b == 1 && (row == REC || row == SAVE)) act(0, 1);
    else if (b < 4) pad(b, 1); else if (b == 4 || b == 5) { msg[0] = 0; loadFile(findFile(name) + (b == 4 ? -1 : 1)); } else if (b == 6) { midiSend(0xB0, 123, 0); midiSend(0xB0, 1, 0); midiSend(0xE0, 0, 64); } else if (b == 7) { if (rec) recStop(); else recStart(); } else if (b == 8) quit = 1;
}
static void tick(void) {
    static Uint32 last, fail; Uint32 t = SDL_GetTicks();
    if (t - last > 1000) { last = t; roleTick(); unsigned s = au_signature(); if (s != sig) { sig = s; rescan(0); } }
    roleEnd();
    if (sndTh && SDL_AtomicGet(&sndOn) < 0) { if (!fail) fail = t | 1; else if (t - fail > 2000) { fail = 0; sndStart(); } } else fail = 0; // try again
    if (rec && (SDL_AtomicGet(&recN) >= MAXF || SDL_AtomicGet(&inEnd))) recStop();
    int want = rec || row == INPUT || row == REC || row == MON; // on these lines the input is open
    SDL_AtomicSet(&monOn, want && inTh && hear && D.nin && (D.in[iIn].usb || (D.nout && D.out[iOut].usb))); // never the built-in microphone on the built-in speaker, that howls
    if (inTh && !rec && SDL_AtomicGet(&inEnd)) { inStop(); inFail = t | 1; }
    if (!want && inTh) inStop();
    if (!want) inFail = 0;
    if (want && !inTh && D.nin && !(inFail && t - inFail < 3000)) inStart(&D.in[iIn]);
    float p = inTop; inTop = 0; meter = p > meter ? p : meter * .93f; if (!inTh) meter = 0;
    if (rep && ((row >= START && row <= END) || (row >= PITCH && row <= VOLUME) || (row >= CUT && row <= REV)) && (int)(t - repAt) > 0) { repAt = t + (row <= END ? 40 : 70); reps++; act(rep, 0); }
}
static void save(void) { keep(); FILE *f = fopen("settings.txt", "w"); if (!f) return; fprintf(f, "%d %d %d\n%s\n%s\n", vol, speed, hear, wantIn[0] ? wantIn : "-", name); fclose(f); }
static void loadSet(void) {
    int b, c, h = 1; char l[64]; FILE *f = fopen("settings.txt", "r"); if (!f) return;
    if (fgets(l, sizeof l, f) && sscanf(l, "%d %d %d", &b, &c, &h) >= 2) { hear = h != 0; vol = SDL_clamp(b, 0, 70); speed = SDL_clamp(c, 0, 3); if (fgets(wantIn, sizeof wantIn, f)) wantIn[strcspn(wantIn, "\n")] = 0; if (fgets(lastName, sizeof lastName, f)) lastName[strcspn(lastName, "\n")] = 0; } // never start very loud
    fclose(f);
}

static void wave(void) {
    const Sample *s = &smp[cur]; int trim = row == START || row == END; float h = trim ? 104 : 200, mid = 84 + h / 2; char b[96]; rect(16, 84, 992, 204, PANEL);
    if (rec) { // recording: time and a bar for the minute
        float sec = (float)SDL_AtomicGet(&recN) / RATE; snprintf(b, sizeof b, "Recording %.1f s", sec); text(2, 40, 110, b, RED, 0); text(0, 40, 176, "Start or A: stop, one minute at most", DIM, 0); rect(40, 230, 944, 24, BG); rect(40, 230, 944 * sec / 60, 24, RED); return;
    }
    if (s->n < 2) { text(0, 40, 166, nfiles ? "No sound in this file" : "No samples yet. Press Start to record.", DIM, 0); return; }
    float xa = 28 + 968.f * (float)set.a / (float)s->n, xb = 28 + 968.f * (float)set.b / (float)s->n; rect(xa, 86, xb - xa, h, SEL);
    for (int x = 0; x < 968; x++) { int in = x + 28 >= xa && x + 28 <= xb; C c = in ? GREEN : DIM; float y0 = mid - wav[1][x] * h * .48f, y1 = mid - wav[0][x] * h * .48f; rect(28 + x, y0, 1, SDL_max(y1 - y0, 1), c); }
    rect(xa - 1, 86, 3, h, ORANGE); rect(xb - 1, 86, 3, h, ORANGE);
    for (int i = 0; i < nheads && i < POLY; i++) rect(28 + 968.f * (float)heads[i] / (float)s->n, 86, 2, h, TXT);
    if (trim) { // close-up, 60 ms to both sides of the edge
        int at = row == START ? set.a : set.b, span = s->rate * 6 / 100; rect(16, 194, 992, 94, BG); SDL_FPoint q[969];
        for (int x = 0; x <= 968; x++) { int i = at - span + (int)((int64_t)2 * span * x / 968); float v = i >= 0 && i < s->n ? (float)(s->d[2 * (PAD + i)] + (opp ? -1 : 1) * s->d[2 * (PAD + i) + 1]) * .5f * s->gain / 32768 : 0; q[x] = (SDL_FPoint){(float)(28 + x), 241 - v * 44}; }
        if (row == START) rect(512, 196, 484, 90, PANEL); else rect(28, 196, 484, 90, PANEL);
        SDL_SetRenderDrawColor(R, GREEN.r, GREEN.g, GREEN.b, 255); SDL_RenderDrawLinesF(R, q, 969); rect(511, 196, 3, 90, ORANGE);
    }
}
static void draw(void) {
    char s[160]; SDL_SetRenderDrawColor(R, BG.r, BG.g, BG.b, 255); SDL_RenderClear(R); const Sample *q = &smp[cur];
    float x = text(2, 24, 10, "Sampler", TXT, 0) + 54; char kb[80]; snprintf(kb, sizeof kb, "%s", midiName); int on = kb[0] != 0, st = SDL_AtomicGet(&sndOn);
    rect(x, 32, 16, 16, on ? GREEN : RED);
    text(0, x + 28, 21, on ? kb : roleTh ? "Connecting the keyboard" : host ? "Waiting for keyboard" : "No keyboard, A B X Y play too", on ? TXT : DIM, 440);
    if (st == 1 && late > 0) { snprintf(s, sizeof s, "%.0f ms", late); text(0, 1000 - width(0, s), 21, s, late > 25 ? YELLOW : GREEN, 0); }
    wave();
    static const char *RN[ROWS] = {"Sample", "Input", "Record", "Monitor", "Start", "End", "Play", "Pitch", "Volume", "Output", "Filter", "Resonance", "Attack", "Release", "Reverb", "Response", "Save cut"};
    for (int i = 0; i <= ROWS; i++) {
        float x0 = i < 9 ? 16 : 516, vx = x0 + (i < 9 || i == OUT ? 152 : 180), y = 296 + (i % 9) * 45; int sl = i == row; rect(x0, y, 492, 41, sl ? SEL : PANEL); if (sl) rect(x0, y, 6, 41, ORANGE);
        if (i == ROWS) { text(0, x0 + 20, y + 3, "Dropouts", DIM, 0); snprintf(s, sizeof s, "%d", drops); text(0, x0 + 180, y + 3, st == 1 ? s : "–", st == 1 && !drops ? GREEN : RED, 0); snprintf(s, sizeof s, "Load %.0f %%", load * 100); if (st == 1) text(0, x0 + 300, y + 3, s, DIM, 0); break; }
        text(0, x0 + 20, y + 3, RN[i], sl ? TXT : DIM, 0); const char *v = NULL; C c = TXT; int bar = -1;
        if (i == SAMPLE) { snprintf(s, sizeof s, "%.*s", name[0] ? (int)strlen(name) - 4 : 4, name[0] ? name : "none"); v = s; c = ORANGE; }
        else if (i == INPUT) v = D.nin ? D.in[iIn].label : "none";
        else if (i == REC) { if (inTh && !inErr[0]) { rect(vx, y + 14, 290, 14, BG); float db = meter > .001f ? 1 + 20 * log10f(meter) / 60 : 0; rect(vx, y + 14, 290 * SDL_clamp(db, 0, 1), 14, meter > .98f ? RED : meter > .7f ? YELLOW : GREEN); } else { v = inErr[0] ? inErr : "press A or Start"; c = inErr[0] ? RED : DIM; } }
        else if (i == START || i == END) { snprintf(s, sizeof s, "%.3f s", q->rate ? (double)(i == START ? set.a : set.b) / q->rate : 0.); v = s; }
        else if (i == MON) v = hear ? "hear the input" : "off";
        else if (i == PLAY) v = MODES[set.mode];
        else if (i == PITCH) { snprintf(s, sizeof s, "%+d", set.pitch); v = set.pitch ? s : "original on C4"; }
        else if (i == OUT) v = D.nout ? D.out[iOut].label : "none"; else if (i == SPEED) v = SP[speed].n;
        else if (i == SAVE) { v = "as a new sample"; c = DIM; }
        else if (i == VOLUME) bar = vol; else if (i >= CUT && i <= REV) bar = set.par[i - CUT];
        if (bar >= 0) { rect(vx, y + 14, 220, 14, BG); rect(vx, y + 14, 2.2f * (float)bar, 14, i == VOLUME ? GREEN : ORANGE); snprintf(s, sizeof s, "%d", bar); text(0, vx + 236, y + 3, s, TXT, 0); }
        if (v) { text(0, vx, y + 3, v, c, x0 + 472 - vx); if (sl && i != REC && i != SAVE) { text(0, vx - 18, y + 3, "‹", ORANGE, 0); text(0, x0 + 474, y + 3, "›", ORANGE, 0); } }
    }
    int bad = inTh && inOpp > 15; const char *m = bad ? "Left and right are opposite. Check plug and cable" : msg[0] ? msg : st < 0 ? sndErr : host && !midiBottom ? "Bottom port: keyboard only, no charger!" : row == REC || row == SAVE ? "A: do it   Start: record" : row == START || row == END ? "Hold left/right: faster   A: listen" : "L/R: sample   Start: record   A: listen";
    text(0, 24, 714, m, bad || msg[0] ? YELLOW : st < 0 ? RED : DIM, 740);
    const char *mm = "Menu: quit"; text(0, W - 24 - width(0, mm), 714, mm, DIM, 0); SDL_RenderPresent(R);
}

int main(int argc, char **argv) {
    const char *shot = NULL, *keys = ""; for (int i = 1; i + 2 < argc; i++) if (!strcmp(argv[i], "--shot")) { keys = argv[i + 1]; shot = argv[i + 2]; }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    Uint32 fl = 0;
#ifdef __linux__
    fl = SDL_WINDOW_FULLSCREEN;
#endif
    SDL_Window *w = SDL_CreateWindow("Sampler", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, HH, fl); if (!w) { fprintf(stderr, "Window: %s\n", SDL_GetError()); return 1; }
    R = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC); if (!R) R = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
    if (!R) { fprintf(stderr, "Renderer: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(R, W, HH); SDL_ShowCursor(shot ? 1 : 0);
    Uint32 *px = SDL_malloc(AW * AH * 4); for (int i = 0; i < AW * AH; i++) px[i] = 0xFFFFFFu | (Uint32)((atlas4[i / 2] >> (i & 1 ? 0 : 4) & 15) * 17) << 24;
    atlas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, AW, AH); if (!atlas) { fprintf(stderr, "Font: %s\n", SDL_GetError()); return 1; }
    SDL_UpdateTexture(atlas, NULL, px, AW * 4); SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND); SDL_free(px);
    mx = SDL_CreateMutex(); if (SDL_NumJoysticks() > 0) joy = SDL_JoystickOpen(0);
    smpInit(&S); smpPrepare(&smp[0]); smpPrepare(&smp[1]); smpUse(&S, &smp[0]); publish(); loadSet(); midiSend(E_VOL, 0, vol); listFiles(); au_fast = 1; sig = au_signature(); rescan(1);
    for (int i = 0; i < 100 && !SDL_AtomicGet(&sndOn); i++) SDL_Delay(5);
    if (nfiles) { int i = findFile(lastName); loadFile(i < 0 ? 0 : i); }
    SDL_AtomicSet(&midiRun, 1); midiTh = SDL_CreateThread(midiLoop, "midi", NULL);
    Uint32 nk = SDL_GetTicks() + 600; int sp = 0;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = 1;
            else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) { // Mac: arrows, a s d f play, return = do it, space = record, [ ] = sample
                int k = e.key.keysym.sym, d = e.type == SDL_KEYDOWN; static const char P[] = "asdf"; const char *c = k > 0 && k < 128 ? strchr(P, k) : NULL;
                if (e.key.repeat) continue;
                if (c) pad((int)(c - P), d);
                if (k == SDLK_LEFT || k == SDLK_RIGHT) side(d ? k == SDLK_LEFT ? -1 : 1 : 0);
                if (d) { if (k == SDLK_UP) move(-1); else if (k == SDLK_DOWN) move(1); else if (k == SDLK_RETURN) act(0, 1); else if (k == SDLK_SPACE) button(7); else if (k == SDLK_LEFTBRACKET) button(4); else if (k == SDLK_RIGHTBRACKET) button(5); else if (k == SDLK_ESCAPE) quit = 1; }
            }
            else if (e.type == SDL_JOYDEVICEADDED && !joy) joy = SDL_JoystickOpen(e.jdevice.which);
            else if (e.type == SDL_JOYHATMOTION) { int v = e.jhat.value; if (v & SDL_HAT_UP) move(-1); else if (v & SDL_HAT_DOWN) move(1); else side(v & SDL_HAT_LEFT ? -1 : v & SDL_HAT_RIGHT ? 1 : 0); }
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 2) { int a = e.jaxis.axis, v = e.jaxis.value > 16000 ? 1 : e.jaxis.value < -16000 ? -1 : 0; if (v != axis[a]) { axis[a] = v; if (!a) side(v); else if (v) move(v); } }
            else if (e.type == SDL_JOYBUTTONDOWN) { fprintf(stderr, "Button %d\n", e.jbutton.button); button(e.jbutton.button); }
            else if (e.type == SDL_JOYBUTTONUP) pad(e.jbutton.button, 0);
        }
        if (shot && SDL_GetTicks() > nk) { // demo: keys from the command line, w = wait, p = chord, m = record, h = hold right
            nk = SDL_GetTicks() + 150; char k = keys[sp];
            if (!k) { SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, W, HH, 32, SDL_PIXELFORMAT_ARGB8888); draw(); SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, shot); break; }
            sp++; if (k == 'o') move(-1); if (k == 'u') move(1); if (k == 'l') act(-1, 0); if (k == 'r') act(1, 0); if (k == 'a') button(1); if (k == 'm') button(7); if (k == 'n') button(5); if (k == 'h') { hold(1); nk += 1500; } if (k == 'H') rep = 0;
            if (k == 'p') for (int i = 0; i < 3; i++) pad(i, 1);
            if (k == 'w') nk += 1000;
        }
        tick(); draw(); SDL_Delay(8);
    }
    if (rec) recStop();
    if (roleTh) SDL_WaitThread(roleTh, NULL);
    inStop(); SDL_AtomicSet(&midiRun, 0); SDL_WaitThread(midiTh, NULL); sndStop(); save(); SDL_Quit(); return 0;
}
