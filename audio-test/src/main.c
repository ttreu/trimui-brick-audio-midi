// Audio-Test for the TrimUI Brick: shows incoming audio and MIDI, plays test tones, switches the bottom USB port.
#include "audio.h"
#include "font.h"
#include "midi.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 1024
#define HH 768
#define BLOCK 512
#define RECSEC 5
#define REPORT "report.txt"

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

/* ---------- Input (own thread) ---------- */
static SDL_mutex *mx;
static Dev inDev; static SDL_Thread *inTh; static SDL_atomic_t inRun;
static struct { float pk[2], hold[2]; double e[2], diff; int live, clip, seen[2]; char err[96]; } M; // under mx
static int16_t rec[RATE * RECSEC * 2]; static int recPos = -1; // under mx, -1 = off
static float amp(float db) { return powf(10, db / 20); }

static int SDLCALL inLoop(void *u) {
    (void)u; char err[96] = ""; int16_t b[BLOCK * 2];
    void *h = au_open(&inDev, 1, err, sizeof err);
    if (!h) { SDL_LockMutex(mx); snprintf(M.err, sizeof M.err, "%s", err); SDL_UnlockMutex(mx); return 0; }
    Uint32 start = SDL_GetTicks(), last = start; int cnt[2] = {0, 0};
    while (SDL_AtomicGet(&inRun)) {
        int n = au_read(h, b, BLOCK);
        if (n < 0) { SDL_LockMutex(mx); snprintf(M.err, sizeof M.err, "Connection lost"); M.live = 0; SDL_UnlockMutex(mx); break; }
        if (!n) {
            if (SDL_GetTicks() - last > 1500) { SDL_LockMutex(mx); M.live = 0; snprintf(M.err, sizeof M.err, "No data coming in"); SDL_UnlockMutex(mx); }
            continue;
        }
        last = SDL_GetTicks();
        if (last - start < 300) continue; // skip the power-on click
        float pk[2] = {0, 0}; double e[2] = {0, 0}, df = 0;
        for (int i = 0; i < n; i++) {
            float l = b[2 * i] / 32768.f, r = b[2 * i + 1] / 32768.f;
            pk[0] = fmaxf(pk[0], fabsf(l)); pk[1] = fmaxf(pk[1], fabsf(r)); e[0] += l * l; e[1] += r * r; df += (l - r) * (l - r);
        }
        SDL_LockMutex(mx);
        M.live = 1; M.err[0] = 0;
        float fall = powf(.1f, n / (float)RATE); double k = exp(-n / (double)RATE * 3);
        for (int c = 0; c < 2; c++) {
            M.pk[c] = fmaxf(pk[c], M.pk[c] * fall * fall); M.hold[c] = fmaxf(pk[c], M.hold[c] * powf(.5f, n / (float)RATE));
            M.e[c] = M.e[c] * k + e[c];
            if (pk[c] > amp(-40)) cnt[c]++; else if (cnt[c]) cnt[c]--;
            if (cnt[c] >= 12) M.seen[c] = 1; // signal was there for at least about 0.1 s
            if (pk[c] > .99f) M.clip = 40; else if (!c && M.clip) M.clip--;
        }
        M.diff = M.diff * k + df;
        if (recPos >= 0) { int m = SDL_min(n, RATE * RECSEC - recPos); memcpy(rec + recPos * 2, b, (size_t)m * 4); recPos += m; }
        SDL_UnlockMutex(mx);
    }
    au_close(h); return 0;
}
static void inStop(void) { SDL_AtomicSet(&inRun, 0); if (inTh) SDL_WaitThread(inTh, NULL); inTh = NULL; }
static void inStart(const Dev *d) { inStop(); inDev = *d; memset(&M, 0, sizeof M); recPos = -1; SDL_AtomicSet(&inRun, 1); inTh = SDL_CreateThread(inLoop, "in", NULL); }

/* ---------- Output (own thread) ---------- */
static Dev outDev; static SDL_Thread *outTh; static SDL_atomic_t outRun, outBusy;
static int16_t play[RATE * RECSEC * 2]; static int playLen; static char outErr[96]; // outErr under mx
static int SDLCALL outLoop(void *u) {
    (void)u; char err[96] = ""; void *h = au_open(&outDev, 0, err, sizeof err); int idle = 0;
    if (h) {
        for (int p = 0; p < playLen && SDL_AtomicGet(&outRun);) {
            int n = au_write(h, play + p * 2, SDL_min(BLOCK, playLen - p));
            if (n < 0) { snprintf(err, sizeof err, "%s", au_error(n)); break; }
            if (n == 0 && ++idle > 15) { snprintf(err, sizeof err, "Device accepts no sound"); break; }
            if (n) idle = 0;
            p += n;
        }
        if (SDL_AtomicGet(&outRun) && !err[0]) au_drain(h);
        au_close(h);
    }
    fprintf(stderr, "Output %s: %s\n", outDev.pcm, err[0] ? err : "ok"); fflush(stderr);
    SDL_LockMutex(mx); snprintf(outErr, sizeof outErr, "%s", err); SDL_UnlockMutex(mx);
    SDL_AtomicSet(&outBusy, 0); return 0;
}
static void outStop(void) { SDL_AtomicSet(&outRun, 0); if (outTh) SDL_WaitThread(outTh, NULL); outTh = NULL; SDL_AtomicSet(&outBusy, 0); }
static void outGo(const Dev *d) { outDev = *d; outErr[0] = 0; SDL_AtomicSet(&outRun, 1); SDL_AtomicSet(&outBusy, 1); outTh = SDL_CreateThread(outLoop, "out", NULL); if (!outTh) SDL_AtomicSet(&outBusy, 0); }

static const float VOL[4] = {.03f, .08f, .2f, .45f};
static void tone(int side, float v) { // 1.5 s, 440 Hz left, 660 Hz right
    playLen = RATE * 3 / 2;
    for (int i = 0; i < playLen; i++) {
        float env = fminf(1, fminf(i, playLen - 1 - i) / 960.f), s = sinf((side ? 660 : 440) * 6.2831853f * i / RATE) * v * env;
        play[2 * i] = side ? 0 : (int16_t)(s * 32767); play[2 * i + 1] = side ? (int16_t)(s * 32767) : 0;
    }
}
static float prepPlayback(int frames, float v) { // boost quiet recordings, 20 times at most
    float pk = 0; for (int i = 0; i < frames * 2; i++) pk = fmaxf(pk, fabsf(rec[i] / 32768.f));
    float g = pk > 0 ? fminf(20, 1 / pk) * v : 0;
    for (int i = 0; i < frames * 2; i++) play[i] = (int16_t)(rec[i] * g);
    playLen = frames; return pk;
}
static void saveWav(const char *fn, int frames) {
    FILE *f = fopen(fn, "wb"); if (!f) return;
    Uint32 d = (Uint32)frames * 4, h[11] = {0x46464952, d + 36, 0x45564157, 0x20746d66, 16, 0x00020001, RATE, RATE * 4, 0x00100004, 0x61746164, d};
    fwrite(h, 1, 44, f); fwrite(rec, 4, (size_t)frames, f); fclose(f);
}

/* ---------- App ---------- */
enum { IN, OUT, VOLUME, TL, TR, REC, BOTTOM, QUIT, ROWS };
static Devs D; static int row = 0, iIn, iOut, vol = 1, recording, quit; static char msg[128];
static struct { char label[64]; int seen[2], chans; } seen[24]; static int nseen;
static SDL_Joystick *joy; static unsigned sig; static int axis[2];

// Bottom USB port: switching takes a few seconds, hence its own thread
static int host, roleWant, roleRc, roleAuto = 1, roleCalm, plug = -1, unfed; static SDL_Thread *roleTh; static SDL_atomic_t roleBusy;
static int SDLCALL roleLoop(void *u) {
    (void)u; int r = system(roleWant ? "sh ./usb-role.sh host >> usb-role.txt 2>&1" : "sh ./usb-role.sh device >> usb-role.txt 2>&1");
    roleRc = r < 0 ? 4 : r >> 8; SDL_AtomicSet(&roleBusy, 0); return 0;
}
static int unpowered(void) { // 1 = the bottom port is there and no charger or computer feeds it
    const char *r = getenv("SYSROOT"); char fn[256], b[128]; int seen = 0;
    snprintf(fn, sizeof fn, "%s/class/power_supply/axp2202-usb/uevent", r ? r : "/sys");
    FILE *f = fopen(fn, "r"); if (!f) return 0;
    while (fgets(b, sizeof b, f)) {
        if (!strncmp(b, "POWER_SUPPLY_PRESENT=", 21)) { seen = 1; if (b[21] != '0') { seen = 0; break; } }
        if (!strncmp(b, "POWER_SUPPLY_ONLINE=", 20) && b[20] != '0') { seen = 0; break; }
    }
    fclose(f); return seen;
}
// What is plugged into the bottom port? The power chip AXP2202 sees it on the CC pins, even before the port puts out power.
// Measured on the Brick, register e7: low digit 6 = a device that wants power (keyboard), 3 = charger, 1 and 4 in turn = nothing.
static int plugged(void) { // 1 keyboard, 0 something else or nothing, -1 cannot tell
    const char *r = getenv("SYSROOT"); char fn[256], b[4096]; glob_t g; int v = -1;
    snprintf(fn, sizeof fn, "%s/kernel/debug/regmap/*-0034/registers", r ? r : "/sys");
    if (glob(fn, 0, NULL, &g)) return -1;
    int fd = open(g.gl_pathv[0], O_RDONLY); globfree(&g); if (fd < 0) return -1;
    ssize_t n = pread(fd, b, 7, 0xe7 * 7); b[n > 0 ? n : 0] = 0; // one line per register, 7 characters each
    if (strncmp(b, "e7: ", 4)) { // other layout: read everything
        size_t at = 0; while (at < sizeof b - 1 && (n = pread(fd, b + at, sizeof b - 1 - at, at)) > 0) at += n;
        b[at] = 0;
    }
    close(fd);
    char *q = strstr(b, "e7: "); unsigned x; if (q && sscanf(q + 4, "%2x", &x) == 1) v = (x & 15) == 6;
    return v;
}
static void roleGo(void) {
    if (roleTh) return;
    roleWant = !host; SDL_AtomicSet(&roleBusy, 1); roleTh = SDL_CreateThread(roleLoop, "usb", NULL);
    snprintf(msg, sizeof msg, roleTh ? "Switching the bottom port" : "Could not switch");
}
static void roleEnd(void) {
    if (!roleTh || SDL_AtomicGet(&roleBusy)) return;
    SDL_WaitThread(roleTh, NULL); roleTh = NULL;
    if (!roleRc) host = roleWant; else if (roleRc != 2) roleAuto = 0;
    roleCalm = 0;
    snprintf(msg, sizeof msg, "%s", roleRc == 2 ? "Unplug the charging cable first" : roleRc ? "The bottom port cannot be switched" : host || roleAuto ? "" : "The bottom port is for charging again");
}

// Once a second: switch to host only while a keyboard is plugged in, otherwise the port stays ready for a charger
static void roleTick(void) {
    plug = plugged(); unfed = unpowered();
    if (!host && !plug) roleAuto = 1; // unplugged: what was set by hand no longer counts
    if (!roleAuto || roleTh || plug < 0) return;
    if ((plug && (host || unfed)) == host) roleCalm = 0; else if (++roleCalm >= 2) roleGo();
}

static int solo; // output runs without input because both together failed
static void outEnd(void) { outStop(); if (solo) { solo = 0; if (D.nin) inStart(&D.in[iIn]); } }
static void remember(void) { // remember the result for each input
    if (!D.nin) return;
    int i; for (i = 0; i < nseen && strcmp(seen[i].label, D.in[iIn].label); i++);
    if (i == nseen) { if (nseen == 24) return; nseen++; snprintf(seen[i].label, 64, "%s", D.in[iIn].label); seen[i].chans = D.in[iIn].chans; }
    SDL_LockMutex(mx); seen[i].seen[0] |= M.seen[0]; seen[i].seen[1] |= M.seen[1]; SDL_UnlockMutex(mx);
}
static int same(const Dev *l, int n, const Dev *d) { // find a device again after a rescan, otherwise the first one
    for (int i = 0; i < n; i++) if (!strcmp(l[i].label, d->label) && !strcmp(l[i].pcm, d->pcm)) return i;
    return 0;
}
static void rescan(void) {
    Dev in = {0}, out = {0}; if (D.nin) in = D.in[iIn];
    if (D.nout) out = D.out[iOut];
    inStop(); outStop(); solo = recording = 0; au_scan(&D, REPORT);
    iIn = same(D.in, D.nin, &in); iOut = same(D.out, D.nout, &out);
    if (D.nin) inStart(&D.in[iIn]); else memset(&M, 0, sizeof M);
}
static void act(int dx, int ok) {
    if (dx || ok) msg[0] = 0;
    if (row == IN && dx && D.nin > 1 && !recording) { outEnd(); iIn = (iIn + dx + D.nin) % D.nin; inStart(&D.in[iIn]); }
    if (row == OUT && dx && D.nout > 1 && !recording) { outEnd(); iOut = (iOut + dx + D.nout) % D.nout; }
    if (row == VOLUME && dx) vol = SDL_clamp(vol + dx, 0, 3);
    if ((row == TL || row == TR) && ok && !recording) { outEnd(); tone(row == TR, VOL[vol]); outGo(&D.out[iOut]); snprintf(msg, sizeof msg, "%s tone on: %s", row == TR ? "Right" : "Left", D.out[iOut].label); }
    if (row == REC && ok) {
        outEnd();
        SDL_LockMutex(mx);
        if (recording) { recPos = -1; recording = 0; } else if (M.live) { recPos = 0; recording = 1; } else snprintf(msg, sizeof msg, "This input has nothing to record");
        SDL_UnlockMutex(mx);
    }
    if (row == BOTTOM && ok && !roleTh) { roleAuto = !host && plug == 1; roleGo(); } // switched by hand: stay there
    if (row == QUIT && ok) quit = 1;
}
static void move(int dy) { row = (row + dy + ROWS) % ROWS; }
static void tick(void) {
    static Uint32 last; Uint32 now = SDL_GetTicks();
    if (now - last > 1000) { last = now; unsigned s = au_signature(); midiScan(); roleTick();
        if (s != sig) { char old[64]; memcpy(old, D.usbname, 64); sig = s; rescan(); if (strcmp(old, D.usbname)) snprintf(msg, sizeof msg, D.usbname[0] ? "Adapter found" : "Adapter unplugged"); } }
    midiPoll(); roleEnd();
    remember();
    if (outTh && !SDL_AtomicGet(&outBusy)) {
        if (outErr[0] && inTh && !solo) { outStop(); inStop(); solo = 1; outGo(&outDev); } // once more, without input
        else {
            if (outErr[0]) snprintf(msg, sizeof msg, "Output failed: %s", outErr);
            else if (solo) snprintf(msg, sizeof msg, "Sound only worked with the input off");
            outEnd();
        }
    }
    if (recording) {
        SDL_LockMutex(mx); int p = recPos, bad = M.err[0]; SDL_UnlockMutex(mx);
        if (bad) { recording = 0; recPos = -1; snprintf(msg, sizeof msg, "Recording stopped"); }
        else if (p >= RATE * RECSEC) {
            SDL_LockMutex(mx); recPos = -1; SDL_UnlockMutex(mx); recording = 0;
            char fn[32]; snprintf(fn, sizeof fn, "recording-%d.wav", iIn + 1); saveWav(fn, RATE * RECSEC);
            float pk = prepPlayback(RATE * RECSEC, VOL[vol]);
            if (pk < amp(-60)) snprintf(msg, sizeof msg, "Recording is empty (silence)");
            else { snprintf(msg, sizeof msg, "Playing the recording"); outGo(&D.out[iOut]); }
        }
    }
}
static void finish(void) {
    FILE *f = fopen(REPORT, "a"); if (!f) return;
    fprintf(f, "\nResult (signal louder than -40 dB)\n");
    for (int i = 0; i < nseen; i++) fprintf(f, "  %s: left %s, right %s\n", seen[i].label, seen[i].seen[0] ? "yes" : "no", seen[i].seen[1] ? "yes" : "no");
    midiReport(f); fclose(f);
}

static void meter(float y, const char *nm, float pk, float hold) {
    float x = 84, w = 770; text(1, 40, y - 5, nm, TXT, 0); rect(x, y, w, 34, BG);
    float d = pk > 0 ? 20 * log10f(pk) : -99, a = SDL_clamp((d + 60) / 60, 0, 1), hd = hold > 0 ? SDL_clamp((20 * log10f(hold) + 60) / 60, 0, 1) : 0;
    rect(x, y, w * fminf(a, .8f), 34, GREEN);
    if (a > .8f) rect(x + w * .8f, y, w * (fminf(a, .95f) - .8f), 34, YELLOW);
    if (a > .95f) rect(x + w * .95f, y, w * (a - .95f), 34, RED);
    if (hd > 0) rect(x + w * hd - 4, y, 4, 34, TXT);
    char s[24]; if (d < -60) snprintf(s, sizeof s, "silent"); else snprintf(s, sizeof s, "%.0f dB", d);
    text(0, x + w + 16, y + 1, s, DIM, 0);
}
static void draw(void) {
    float mpk[2], mh[2]; double e[2], df; int live, clip; char err[96];
    SDL_LockMutex(mx); memcpy(mpk, M.pk, 8); memcpy(mh, M.hold, 8); memcpy(e, M.e, 16); df = M.diff; live = M.live; clip = M.clip; memcpy(err, M.err, 96); int rp = recPos; SDL_UnlockMutex(mx);
    SDL_SetRenderDrawColor(R, BG.r, BG.g, BG.b, 255); SDL_RenderClear(R);
    float x = text(2, 24, 10, "Audio-Test", TXT, 0) + 24 + 30;
    int on = D.usbname[0]; char s[160];
    rect(x, 32, 16, 16, on ? GREEN : RED);
    if (on) snprintf(s, sizeof s, "USB: %s", D.usbname); else snprintf(s, sizeof s, "No USB adapter found");
    text(0, x + 28, 21, s, on ? TXT : DIM, W - x - 50);

    rect(16, 78, W - 32, 196, PANEL);
    snprintf(s, sizeof s, "Input: %s", D.nin ? D.in[iIn].label : "none"); text(0, 40, 86, s, ORANGE, 900);
    meter(130, "L", live ? mpk[0] : 0, live ? mh[0] : 0); meter(176, "R", live ? mpk[1] : 0, live ? mh[1] : 0);
    float th = amp(-40); int l = mh[0] > th, r = mh[1] > th; C c = GREEN;
    if (!D.nin) { snprintf(s, sizeof s, "Nothing connected that can record"); c = DIM; }
    else if (err[0]) { snprintf(s, sizeof s, "Input failed: %s", err); c = RED; }
    else if (!live) { snprintf(s, sizeof s, "Opening input"); c = DIM; }
    else if (clip) { snprintf(s, sizeof s, "Too loud, signal is clipping"); c = RED; }
    else if (!l && !r) { snprintf(s, sizeof s, "No signal"); c = DIM; }
    else if (l != r) { snprintf(s, sizeof s, "Signal on the %s only", l ? "left" : "right"); c = YELLOW; }
    else if (df < .001 * (e[0] + e[1])) snprintf(s, sizeof s, "Signal, left and right are the same (mono)");
    else snprintf(s, sizeof s, "Signal, left and right differ (stereo)");
    text(0, 40, 226, s, c, 940);

    static const char *VN[4] = {"very low", "low", "medium", "loud"};
    for (int i = 0; i < ROWS; i++) {
        float y = 290 + i * 49; int sl = i == row; const char *n = "", *v = NULL;
        rect(16, y, 616, 43, sl ? SEL : PANEL); if (sl) rect(16, y, 8, 43, ORANGE);
        switch (i) {
        case IN: n = "Input"; v = D.nin ? D.in[iIn].label : "none"; break;
        case OUT: n = "Output"; v = D.nout ? D.out[iOut].label : "none"; break;
        case VOLUME: n = "Volume"; v = VN[vol]; break;
        case TL: n = "Left tone"; break;
        case TR: n = "Right tone"; break;
        case REC: n = "Record 5 seconds, play back"; if (recording) { snprintf(s, sizeof s, "Recording, %d s left", RECSEC - SDL_clamp(rp, 0, RATE * RECSEC - 1) / RATE); n = s; } break;
        case BOTTOM: n = "Bottom port"; v = roleTh ? "switching" : host ? midiBottom() ? "Keyboard connected" : plug == 1 ? "Waiting for keyboard" : "Keyboard" : !plug && unfed ? "Ready" : "Charging"; break;
        case QUIT: n = "Quit"; break;
        }
        if (i == REC && recording) rect(24, y + 37, 608.f * SDL_max(rp, 0) / (RATE * RECSEC), 6, RED);
        text(0, 40, y + 4, n, TXT, 580);
        if (v) { snprintf(s, sizeof s, "%s", v); if (sl && i != BOTTOM) { text(0, 206, y + 4, "‹", ORANGE, 0); text(0, 606, y + 4, "›", ORANGE, 0); } text(0, i == BOTTOM ? 268 : 228, y + 4, s, i == BOTTOM && host ? GREEN : sl ? TXT : DIM, 330); }
    }
    rect(648, 290, 360, 260, PANEL); text(0, 668, 297, "Received so far", ORANGE, 0);
    text(0, 908, 338, "L", DIM, 0); text(0, 960, 338, "R", DIM, 0);
    int from = nseen > 4 ? nseen - 4 : 0;
    for (int i = from; i < nseen; i++) {
        float y = 376 + (i - from) * 42; char q[64]; snprintf(q, sizeof q, "%s", seen[i].label); char *k0 = strstr(q, " ("); if (k0) *k0 = 0; text(0, 668, y, q, TXT, 232);
        for (int k = 0; k < 2; k++) text(0, 906 + k * 52, y, seen[i].seen[k] ? "✓" : "–", seen[i].seen[k] ? GREEN : DIM, 0);
    }
    rect(648, 560, 360, 122, PANEL); text(0, 668, 567, "MIDI", ORANGE, 0);
    rect(752, 580, 16, 16, MI.ports ? GREEN : RED);
    text(0, 780, 567, MI.ports ? MI.name : "no device", MI.ports ? TXT : DIM, 212);
    text(0, 668, 606, MI.noDriver ? "Device, but no driver" : !MI.ports && MI.openErr ? "Cannot open device" : MI.ports ? MI.total ? MI.last : "Press a key" : host ? "Plug in at the bottom" : "Plug in a keyboard", MI.noDriver || (!MI.ports && MI.openErr) ? RED : MI.total && MI.ports ? GREEN : DIM, 325);
    if (MI.total && MI.ports) { snprintf(s, sizeof s, "Notes counted: %d", MI.notes); text(0, 668, 643, s, DIM, 325); }
    text(0, 24, 706, msg[0] ? msg : host && !midiBottom() ? "Bottom port: keyboard only, no charger!" : row <= VOLUME ? "Left/right: change   Up/down: row" : row == BOTTOM ? "A: switch   Up/down: row" : "A: start   Up/down: row", msg[0] ? YELLOW : DIM, 740);
    const char *mm = "Menu: quit"; text(0, W - 24 - width(0, mm), 706, mm, DIM, 0);
    SDL_RenderPresent(R);
}

int main(int argc, char **argv) {
    const char *shot = NULL, *keys = "";
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--shot") && i + 2 < argc) { keys = argv[i + 1]; shot = argv[i + 2]; } }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    Uint32 fl = 0;
#ifdef __linux__
    fl = SDL_WINDOW_FULLSCREEN;
#endif
    SDL_Window *w = SDL_CreateWindow("Audio-Test", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, HH, fl);
    if (!w) { fprintf(stderr, "Window: %s\n", SDL_GetError()); return 1; }
    R = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC); if (!R) R = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
    if (!R) { fprintf(stderr, "Renderer: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(R, W, HH); SDL_ShowCursor(shot ? 1 : 0);
    Uint32 *px = SDL_malloc(AW * AH * 4); for (int i = 0; i < AW * AH; i++) px[i] = 0xFFFFFFu | (Uint32)((atlas4[i / 2] >> (i & 1 ? 0 : 4) & 15) * 17) << 24;
    atlas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, AW, AH);
    if (!atlas) { fprintf(stderr, "Font: %s\n", SDL_GetError()); return 1; }
    SDL_UpdateTexture(atlas, NULL, px, AW * 4); SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND); SDL_free(px);
    mx = SDL_CreateMutex(); if (SDL_NumJoysticks() > 0) joy = SDL_JoystickOpen(0);
    fprintf(stderr, "Video %s, buttons: %s\n", SDL_GetCurrentVideoDriver(), joy ? SDL_JoystickName(joy) : "none found");
    sig = au_signature(); rescan(); midiScan();
    Uint32 t0 = SDL_GetTicks(), nk = t0 + 600; int sp = 0;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = 1;
            else if (e.type == SDL_KEYDOWN) switch (e.key.keysym.sym) {
                case SDLK_UP: move(-1); break; case SDLK_DOWN: move(1); break; case SDLK_LEFT: act(-1, 0); break; case SDLK_RIGHT: act(1, 0); break;
                case SDLK_RETURN: case SDLK_SPACE: act(0, 1); break; case SDLK_ESCAPE: quit = 1; break; default: break; }
            else if (e.type == SDL_JOYDEVICEADDED && !joy) joy = SDL_JoystickOpen(e.jdevice.which);
            else if (e.type == SDL_JOYHATMOTION) { int v = e.jhat.value; if (v & SDL_HAT_UP) move(-1); else if (v & SDL_HAT_DOWN) move(1); else if (v & SDL_HAT_LEFT) act(-1, 0); else if (v & SDL_HAT_RIGHT) act(1, 0); }
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 2) { int a = e.jaxis.axis, v = e.jaxis.value > 16000 ? 1 : e.jaxis.value < -16000 ? -1 : 0; if (v != axis[a]) { axis[a] = v; if (v) { if (a) move(v); else act(v, 0); } } }
            else if (e.type == SDL_JOYBUTTONDOWN) { fprintf(stderr, "Button %d\n", e.jbutton.button); if (e.jbutton.button < 4) act(0, 1); else if (e.jbutton.button == 8) quit = 1; }
        }
        if (shot && SDL_GetTicks() > nk) { // Demo: keys from the command line, w = wait
            nk = SDL_GetTicks() + 200; char k = keys[sp];
            if (!k) { SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, W, HH, 32, SDL_PIXELFORMAT_ARGB8888); draw(); SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, shot); break; }
            sp++; if (k == 'o') move(-1); if (k == 'u') move(1); if (k == 'l') act(-1, 0); if (k == 'r') act(1, 0); if (k == 'a') act(0, 1); if (k == 'w') nk += 1000;
#ifndef __linux__
            extern int demo_plugged, demo_rescan; if (k == 'n') demo_rescan++;
            if (k == 'x') demo_plugged = !demo_plugged;
#endif
        }
        tick(); draw(); SDL_Delay(12);
    }
    if (roleTh) SDL_WaitThread(roleTh, NULL);
    inStop(); outStop(); remember(); finish(); midiClose(); SDL_Quit(); return 0;
}
