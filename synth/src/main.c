// Synth for the TrimUI Brick: play with a MIDI keyboard, hear it through the USB sound card or the Brick.
#include "../../audio-test/src/audio.h"
#include "../../audio-test/src/font.h"
#include "engine.h"
#include "keys.h"
#include "out.h"
#include "usbport.h"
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
enum { E_SOUND = 1, E_PAR, E_VOL };
typedef struct { int st, a, b; double t; } Ev;
static Ev ring[256]; static SDL_atomic_t rd, wr; static SDL_mutex *mx;
static volatile Uint8 down[128]; static volatile int notes;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6; } // ms
static void midiSend(int st, int a, int b) {
    SDL_LockMutex(mx); int w = SDL_AtomicGet(&wr), n = (w + 1) & 255;
    if (n != SDL_AtomicGet(&rd)) { ring[w] = (Ev){st, a, b, now()}; SDL_AtomicSet(&wr, n); }
    int t = st & 0xF0; if (t == 0x90 && b) { down[a & 127] = 1; notes++; } else if (t == 0x80 || t == 0x90) down[a & 127] = 0; else if (t == 0xB0 && a == 123) memset((void *)down, 0, 128);
    SDL_UnlockMutex(mx);
}

/* ---------- Sound (own thread) ---------- */
static Synth S; static SDL_Thread *sndTh; static SDL_atomic_t sndRun, sndOn;
static Dev sndDev; static int sndPer, sndCnt; static OutInfo info; static char sndErr[96];
static volatile float load, late, lateMax; static float scope[512]; static volatile int scopeAt;
static int SDLCALL sndLoop(void *u) {
    (void)u; static float f[MAXBLOCK * 2]; static int32_t s[MAXBLOCK * 2]; char err[96] = ""; int drops = 0;
#ifdef __aarch64__
    __asm__ volatile("msr fpcr, %0" :: "r"(1ul << 24)); // treat tiny numbers as zero, they would slow down the fading reverb
#endif
#ifdef __linux__
    struct sched_param sp = {.sched_priority = 40}; int pr = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp); fprintf(stderr, "Sound thread: %s\n", pr ? "normal priority" : "real-time priority");
#endif
    void *h = out_open(sndDev.pcm, sndPer, sndCnt, &info, err, sizeof err);
    if (h) {
        SDL_AtomicSet(&sndOn, 1); lateMax = 0; late = 0; float avg = 0;
        while (SDL_AtomicGet(&sndRun)) {
            int n = out_ready(h);
            if (info.drops != drops) { drops = info.drops; fprintf(stderr, "Dropout %d, load %.0f %%\n", drops, avg * 100); }
            if (n < 0) { snprintf(err, sizeof err, "Connection lost"); break; }
            if (!n) continue;
            n = SDL_min(SDL_min(n, info.period), MAXBLOCK);
            double t0 = now(); int r = SDL_AtomicGet(&rd), w = SDL_AtomicGet(&wr);
            for (; r != w; r = (r + 1) & 255) {
                Ev e = ring[r];
                if (e.st == E_SOUND) synSound(&S, e.a); else if (e.st == E_PAR) S.par[e.a] = e.b / 100.f; else if (e.st == E_VOL) S.volT = e.b * e.b / 10000.f;
                else synMidi(&S, e.st, e.a, e.b);
                if ((e.st & 0xF0) == 0x90 && e.b) { float d = (float)(t0 - e.t) + out_delay(h) / 48.f; late = late > 0 ? late * .8f + d * .2f : d; if (d > lateMax) lateMax = d; }
            }
            SDL_AtomicSet(&rd, r);
            synRender(&S, f, n);
            toOut(s, f, n);
            for (int i = 0, k = scopeAt; i < n; i++) { if (i % 2 == 0) { scope[k] = (f[2 * i] + f[2 * i + 1]) * .5f; k = (k + 1) & 511; scopeAt = k; } }
            float l = (float)(now() - t0) * 48 / n; avg += (l - avg) * .05f; load = avg;
            if (out_write(h, s, n) < 0) { snprintf(err, sizeof err, "Connection lost"); break; }
        }
        out_close(h);
    }
    fprintf(stderr, "Output closed: %s, dropouts %d, load %.0f %%, key to sound %.1f ms, at most %.1f ms\n", err[0] ? err : "ok", info.drops, load * 100, late, lateMax);
    snprintf(sndErr, sizeof sndErr, "%s", err); SDL_AtomicSet(&sndOn, err[0] ? -1 : 0); return 0;
}

/* ---------- App ---------- */
enum { SOUND, CUT, RES, ATT, REL, REV, VOLUME, OUT, SPEED, QUIT, ROWS };
static const struct { const char *n; int per, cnt; } SP[] = {{"very fast", 128, 2}, {"fast", 256, 2}, {"safe", 512, 2}, {"very safe", 1024, 3}};
static Devs D; static int row, iOut, iSnd, vol = 40, speed = 1, quit, par[P_N], rep; static unsigned sig; static Uint32 repAt;
static SDL_Thread *midiTh; static SDL_Joystick *joy; static int axis[2];
static void sndStop(void) { SDL_AtomicSet(&sndRun, 0); if (sndTh) SDL_WaitThread(sndTh, NULL); sndTh = NULL; SDL_AtomicSet(&sndOn, 0); }
static void sndStart(void) { sndStop(); if (!D.nout) return; sndDev = D.out[iOut]; sndPer = SP[speed].per; sndCnt = SP[speed].cnt; sndErr[0] = 0; SDL_AtomicSet(&sndRun, 1); sndTh = SDL_CreateThread(sndLoop, "sound", NULL); }
static void setSound(int i) { iSnd = (i + NSOUND) % NSOUND; midiSend(E_SOUND, iSnd, 0); for (int k = 0; k < P_N; k++) par[k] = (int)lrintf(SOUNDS[iSnd].p[k] * 100); }
static void rescan(int first) { // a new USB sound card is used at once, otherwise stay with the chosen output
    char old[64] = ""; int usb = 0; if (D.nout) { snprintf(old, 64, "%s", D.out[iOut].label); for (int i = 0; i < D.nout; i++) usb |= D.out[i].usb; }
    sndStop(); au_scan(&D, "report.txt"); iOut = 0;
    for (int i = 0; i < D.nout; i++) if (!strcmp(D.out[i].label, old) && (usb || !D.out[0].usb)) iOut = i;
    if (!first) snprintf(msg, sizeof msg, "Sound now on: %s", D.nout ? D.out[iOut].label : "nothing");
    sndStart();
}
static void act(int dx, int ok) {
    msg[0] = 0;
    if (row == SOUND && dx) setSound(iSnd + dx);
    if (row >= CUT && row <= REV && dx) { int k = row - CUT; par[k] = SDL_clamp(par[k] + dx * 5, 0, 100); midiSend(E_PAR, k, par[k]); }
    if (row == VOLUME && dx) { vol = SDL_clamp(vol + dx * 5, 0, 100); midiSend(E_VOL, 0, vol); }
    if (row == OUT && dx && D.nout > 1) { iOut = (iOut + dx + D.nout) % D.nout; sndStart(); }
    if (row == SPEED && dx) { int v = SDL_clamp(speed + dx, 0, 3); if (v != speed) { speed = v; sndStart(); } }
    if (row == QUIT && ok) quit = 1;
}
static void hold(int dx) { rep = dx; repAt = SDL_GetTicks() + 350; if (dx) act(dx, 0); } // keep pressed = keep turning
static void move(int dy) { row = (row + dy + ROWS) % ROWS; rep = 0; }
static void pad(int b, int on) { static const int N[4] = {60, 64, 67, 72}; if (b < 4) midiSend(on ? 0x90 : 0x80, N[b], on ? 90 : 0); } // play without a keyboard
static void tick(void) {
    static Uint32 last, fail; Uint32 t = SDL_GetTicks();
    if (t - last > 1000) { last = t; roleTick(); unsigned s = au_signature(); if (s != sig) { sig = s; rescan(0); } }
    roleEnd();
    if (sndTh && SDL_AtomicGet(&sndOn) < 0) { if (!fail) fail = t | 1; else if (t - fail > 2000) { fail = 0; sndStart(); } } else fail = 0; // try again
    if (rep && row >= CUT && row <= VOLUME && (int)(t - repAt) > 0) { repAt = t + 70; act(rep, 0); }
}
static void save(void) { FILE *f = fopen("settings.txt", "w"); if (!f) return; fprintf(f, "%d %d %d\n", iSnd, vol, speed); fclose(f); }
static void loadSet(void) {
    int a, b, c; FILE *f = fopen("settings.txt", "r");
    if (f) { if (fscanf(f, "%d %d %d", &a, &b, &c) == 3) { iSnd = SDL_clamp(a, 0, NSOUND - 1); vol = SDL_clamp(b, 0, 70); speed = SDL_clamp(c, 0, 3); } fclose(f); } // never start very loud
}
static void sysInfo(void) {
    static const char *F[] = {"scaling_governor", "scaling_cur_freq", "scaling_max_freq"}; char fn[96], b[64];
    for (int i = 0; i < 3; i++) { snprintf(fn, sizeof fn, "/sys/devices/system/cpu/cpu0/cpufreq/%s", F[i]); FILE *f = fopen(fn, "r"); if (f) { if (fgets(b, sizeof b, f)) fprintf(stderr, "%s: %s", F[i], b); fclose(f); } }
}

static void draw(void) {
    char s[160]; SDL_SetRenderDrawColor(R, BG.r, BG.g, BG.b, 255); SDL_RenderClear(R);
    float x = text(2, 24, 10, "Synth", TXT, 0) + 54; char kb[80]; snprintf(kb, sizeof kb, "%s", midiName); int on = kb[0] != 0;
    rect(x, 32, 16, 16, on ? GREEN : RED);
    text(0, x + 28, 21, on ? kb : roleTh ? "Connecting the keyboard" : host ? "Waiting for keyboard" : "No keyboard, the buttons A B X Y play too", on ? TXT : DIM, W - x - 50);
    static const char *RN[ROWS] = {"Sound", "Filter", "Resonance", "Attack", "Release", "Reverb", "Volume", "Output", "Response", "Quit"};
    for (int i = 0; i < ROWS; i++) {
        float y = 84 + i * 60; int sl = i == row; rect(16, y, 616, 54, sl ? SEL : PANEL); if (sl) rect(16, y, 8, 54, ORANGE);
        text(0, 40, y + 9, RN[i], sl ? TXT : DIM, 0);
        const char *v = i == SOUND ? SOUNDS[iSnd].name : i == OUT ? D.nout ? D.out[iOut].label : "none" : i == SPEED ? SP[speed].n : NULL;
        if (v) { if (sl) { text(0, 212, y + 9, "‹", ORANGE, 0); text(0, 606, y + 9, "›", ORANGE, 0); } text(0, 236, y + 9, v, i == SOUND ? ORANGE : TXT, 350); }
        else if (i != QUIT) { int p = i == VOLUME ? vol : par[i - CUT]; rect(236, y + 20, 300, 14, BG); rect(236, y + 20, 3.f * p, 14, i == VOLUME ? GREEN : ORANGE); snprintf(s, sizeof s, "%d", p); text(0, 556, y + 9, s, TXT, 0); }
    }
    rect(648, 84, 360, 234, PANEL); // wave, starts where it crosses zero
    int at = scopeAt, z = 0; for (int i = 1; i < 200; i++) if (scope[(at + i - 1) & 511] < 0 && scope[(at + i) & 511] >= 0) { z = i; break; }
    SDL_SetRenderDrawColor(R, GREEN.r, GREEN.g, GREEN.b, 255); SDL_FPoint q[312]; float zoom = 180 / fmaxf(vol * vol / 10000.f, .01f);
    for (int i = 0; i < 312; i++) q[i] = (SDL_FPoint){660 + i * 1.08f, 201 - SDL_clamp(scope[(at + z + i) & 511] * zoom, -108, 108)};
    SDL_RenderDrawLinesF(R, q, 312); for (int i = 0; i < 312; i++) q[i].y += 1; SDL_RenderDrawLinesF(R, q, 312);
    rect(648, 330, 360, 108, PANEL); // five octaves, C2 to B6
    static const int WK[7] = {0, 2, 4, 5, 7, 9, 11}, BK[5] = {1, 3, 6, 8, 10}; static const float BX[5] = {.68f, 1.68f, 3.68f, 4.68f, 5.68f}; float kw = 340 / 35.f;
    for (int i = 0; i < 35; i++) rect(658 + i * kw, 342, kw - 1, 84, down[36 + i / 7 * 12 + WK[i % 7]] ? ORANGE : TXT);
    for (int i = 0; i < 25; i++) rect(658 + (i / 5 * 7 + BX[i % 5]) * kw, 342, kw * .64f, 52, down[36 + i / 5 * 12 + BK[i % 5]] ? ORANGE : BG);
    rect(648, 450, 360, 228, PANEL); int st = SDL_AtomicGet(&sndOn);
    static const char *MN[4] = {"Key to sound", "Buffer", "Dropouts", "Load"};
    for (int i = 0; i < 4; i++) {
        float y = 466 + i * 50; text(0, 668, y, MN[i], DIM, 0); C c = TXT;
        if (st != 1) snprintf(s, sizeof s, "–");
        else if (i == 0) { if (late > 0) snprintf(s, sizeof s, "%.0f ms", late); else snprintf(s, sizeof s, "–"); c = late > 25 ? YELLOW : GREEN; }
        else if (i == 1) snprintf(s, sizeof s, "%.0f ms", info.buffer / 48.f);
        else if (i == 2) { snprintf(s, sizeof s, "%d", info.drops); c = info.drops ? RED : GREEN; }
        else snprintf(s, sizeof s, "%.0f %%", load * 100);
        text(0, 992 - width(0, s), y, s, c, 0);
    }
    const char *m = msg[0] ? msg : st < 0 ? sndErr : host && !midiBottom ? "Bottom port: keyboard only, no charger!" : row == SPEED ? "Crackling? Choose a safer response" : "Left/right: change   L/R: sound";
    text(0, 24, 706, m, msg[0] ? YELLOW : st < 0 ? RED : DIM, 740);
    const char *mm = "Menu: quit"; text(0, W - 24 - width(0, mm), 706, mm, DIM, 0); SDL_RenderPresent(R);
}

int main(int argc, char **argv) {
    const char *shot = NULL, *keys = ""; for (int i = 1; i + 2 < argc; i++) if (!strcmp(argv[i], "--shot")) { keys = argv[i + 1]; shot = argv[i + 2]; }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    Uint32 fl = 0;
#ifdef __linux__
    fl = SDL_WINDOW_FULLSCREEN;
#endif
    SDL_Window *w = SDL_CreateWindow("Synth", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, HH, fl); if (!w) { fprintf(stderr, "Window: %s\n", SDL_GetError()); return 1; }
    R = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC); if (!R) R = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
    if (!R) { fprintf(stderr, "Renderer: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(R, W, HH); SDL_ShowCursor(shot ? 1 : 0);
    Uint32 *px = SDL_malloc(AW * AH * 4); for (int i = 0; i < AW * AH; i++) px[i] = 0xFFFFFFu | (Uint32)((atlas4[i / 2] >> (i & 1 ? 0 : 4) & 15) * 17) << 24;
    atlas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, AW, AH); if (!atlas) { fprintf(stderr, "Font: %s\n", SDL_GetError()); return 1; }
    SDL_UpdateTexture(atlas, NULL, px, AW * 4); SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND); SDL_free(px);
    mx = SDL_CreateMutex(); if (SDL_NumJoysticks() > 0) joy = SDL_JoystickOpen(0);
    synInit(&S); sysInfo(); loadSet(); setSound(iSnd); midiSend(E_VOL, 0, vol); sig = au_signature(); rescan(1);
    SDL_AtomicSet(&midiRun, 1); midiTh = SDL_CreateThread(midiLoop, "midi", NULL);
    Uint32 nk = SDL_GetTicks() + 600; int sp = 0;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = 1;
            else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) { // Mac: arrows, and a s d f play
                int k = e.key.keysym.sym, d = e.type == SDL_KEYDOWN; static const char P[] = "asdf"; const char *c = k > 0 && k < 128 ? strchr(P, k) : NULL;
                if (c && !e.key.repeat) pad((int)(c - P), d);
                if (d) { if (k == SDLK_UP) move(-1); else if (k == SDLK_DOWN) move(1); else if (k == SDLK_LEFT) act(-1, 0); else if (k == SDLK_RIGHT) act(1, 0); else if (k == SDLK_RETURN) act(0, 1); else if (k == SDLK_ESCAPE) quit = 1; }
            }
            else if (e.type == SDL_JOYDEVICEADDED && !joy) joy = SDL_JoystickOpen(e.jdevice.which);
            else if (e.type == SDL_JOYHATMOTION) { int v = e.jhat.value; if (v & SDL_HAT_UP) move(-1); else if (v & SDL_HAT_DOWN) move(1); else hold(v & SDL_HAT_LEFT ? -1 : v & SDL_HAT_RIGHT ? 1 : 0); }
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 2) { int a = e.jaxis.axis, v = e.jaxis.value > 16000 ? 1 : e.jaxis.value < -16000 ? -1 : 0; if (v != axis[a]) { axis[a] = v; if (!a) hold(v); else if (v) move(v); } }
            else if (e.type == SDL_JOYBUTTONDOWN) {
                int b = e.jbutton.button; fprintf(stderr, "Button %d\n", b);
                if (b < 4) { if (row == QUIT) act(0, 1); else pad(b, 1); } else if (b == 4 || b == 5) { msg[0] = 0; setSound(iSnd + (b == 4 ? -1 : 1)); } else if (b == 6) midiSend(0xB0, 123, 0); else if (b == 8) quit = 1;
            } else if (e.type == SDL_JOYBUTTONUP) pad(e.jbutton.button, 0);
        }
        if (shot && SDL_GetTicks() > nk) { // demo: keys from the command line, w = wait, p = chord
            nk = SDL_GetTicks() + 150; char k = keys[sp];
            if (!k) { SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, W, HH, 32, SDL_PIXELFORMAT_ARGB8888); draw(); SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, shot); break; }
            sp++; if (k == 'o') move(-1); if (k == 'u') move(1); if (k == 'l') act(-1, 0); if (k == 'r') act(1, 0); if (k == 'p') for (int i = 0; i < 3; i++) pad(i, 1); if (k == 'w') nk += 1000;
        }
        tick(); draw(); SDL_Delay(8);
    }
    if (roleTh) SDL_WaitThread(roleTh, NULL);
    SDL_AtomicSet(&midiRun, 0); SDL_WaitThread(midiTh, NULL); sndStop(); if (!shot) save(); SDL_Quit(); return 0;
}
