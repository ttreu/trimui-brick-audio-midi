// WAV files in the folder "samples", and next to each one a small text file with its settings
#pragma once
#include "sampler.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#define MAXFILES 999
#ifndef DIRNAME
#define DIRNAME "samples"
#endif
static char files[MAXFILES][128]; static int nfiles;
static int byName(const void *a, const void *b) { return strcasecmp(a, b); }
static void listFiles(void) { // names without ".wav"
    nfiles = 0; mkdir(DIRNAME, 0755); DIR *d = opendir(DIRNAME); if (!d) return;
    for (struct dirent *e; (e = readdir(d)) && nfiles < MAXFILES;) { size_t n = strlen(e->d_name); if (e->d_name[0] == '.' || n < 5 || n > 120 || strcasecmp(e->d_name + n - 4, ".wav")) continue; snprintf(files[nfiles++], 128, "%s", e->d_name); }
    closedir(d); qsort(files, (size_t)nfiles, sizeof *files, byName);
}
static int findFile(const char *n) { for (int i = 0; i < nfiles; i++) if (!strcmp(files[i], n)) return i; return -1; }

static unsigned le(const unsigned char *b, int n) { unsigned v = 0; while (n--) v = v << 8 | b[n]; return v; }
// 8, 16, 24, 32 bit and 32 bit float, any number of channels (the first two are used). NULL = good, otherwise what is wrong.
static const char *wavRead(const char *name, Sample *s) {
    char fn[192]; unsigned char h[40]; snprintf(fn, sizeof fn, DIRNAME "/%s", name); s->n = 0; s->rate = 48000;
    FILE *f = fopen(fn, "rb"); if (!f) return "Cannot open the file";
    const char *e = "Not a WAV file"; unsigned fmt = 0, ch = 0, rate = 0, bits = 0;
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) while (fread(h, 1, 8, f) == 8) {
        unsigned z = le(h + 4, 4);
        if (!memcmp(h, "fmt ", 4) && z >= 16) {
            unsigned m = z > 40 ? 40 : z; if (fread(h, 1, m, f) != m) break;
            fmt = le(h, 2); ch = le(h + 2, 2); rate = le(h + 4, 4); bits = le(h + 14, 2); if (fmt == 0xFFFE && m >= 26) fmt = le(h + 24, 2);
            if (fseek(f, (long)(z - m + (z & 1)), SEEK_CUR)) break;
        } else if (!memcmp(h, "data", 4)) {
            int by = (int)bits / 8; if (!((fmt == 1 && (by == 1 || by == 2 || by == 3 || by == 4)) || (fmt == 3 && by == 4)) || bits % 8 || !ch || ch > 16 || rate < 4000 || rate > 192000) { e = "This kind of WAV does not work"; break; }
            static unsigned char b[16 * 4 * 1024]; size_t fr = (size_t)by * ch, left = z / fr, r; int16_t *w = s->d + 2 * PAD;
            while (left && s->n < MAXF && (r = fread(b, fr, left < 1024 ? left : 1024, f)) > 0) {
                left -= r; for (size_t i = 0; i < r && s->n < MAXF; i++, s->n++) for (unsigned c = 0; c < 2; c++) {
                    const unsigned char *p = b + i * fr + (ch > 1 ? c : 0) * (unsigned)by; int v;
                    if (fmt == 3) { float x; memcpy(&x, p, 4); v = x != x ? 0 : x >= 1 ? 32767 : x <= -1 ? -32768 : (int)lrintf(x * 32767); }
                    else v = by == 1 ? (p[0] - 128) * 256 : (int16_t)le(p + by - 2, 2);
                    w[2 * s->n + (int)c] = (int16_t)v;
                }
            }
            s->rate = (int)rate; e = s->n < 2 ? "The file is empty" : NULL; break;
        } else if (fseek(f, (long)z + (z & 1), SEEK_CUR)) break;
    }
    fclose(f); if (e) s->n = 0;
    smpPrepare(s); return e;
}
// Writes frames a to b. First under another name, so a power cut never leaves half a file.
static int wavWrite(const char *name, const Sample *s, int a, int b) {
    char fn[192], tmp[200]; snprintf(fn, sizeof fn, DIRNAME "/%s", name); snprintf(tmp, sizeof tmp, "%s.part", fn);
    FILE *f = fopen(tmp, "wb"); if (!f) return -1;
    unsigned len = (unsigned)(b - a) * 4, v[11] = {0x46464952, len + 36, 0x45564157, 0x20746d66, 16, 0x00020001, (unsigned)s->rate, (unsigned)s->rate * 4, 0x00100004, 0x61746164, len};
    int good = fwrite(v, 4, 11, f) == 11 && fwrite(s->d + 2 * (PAD + a), 4, (size_t)(b - a), f) == (size_t)(b - a) && !fflush(f) && !fsync(fileno(f));
    if (fclose(f)) good = 0;
    if (!good || rename(tmp, fn)) { remove(tmp); return -1; }
    return 0;
}
static void freeName(char *o, size_t n, const char *kind) { // rec-001.wav, rec-002.wav ... never overwrites
    char fn[192]; for (int i = 1; i < 10000; i++) { snprintf(o, n, "%s-%03d.wav", kind, i); snprintf(fn, sizeof fn, DIRNAME "/%s", o); if (access(fn, F_OK)) return; }
}
typedef struct { int a, b, mode, pitch, par[P_N]; } Set;
static void setPath(char *o, size_t n, const char *name) { snprintf(o, n, DIRNAME "/%.*s.txt", (int)strlen(name) - 4, name); }
static void setRead(const char *name, const Sample *s, Set *q) { // without a file: the whole sample, open filter
    static const int D[P_N] = {100, 0, 0, 15, 10}; *q = (Set){0, s->n, M_HELD, 0, {0}}; memcpy(q->par, D, sizeof D);
    char fn[192]; setPath(fn, sizeof fn, name); FILE *f = fopen(fn, "r"); if (!f) return;
    Set r; if (fscanf(f, "sampler1 %d %d %d %d %d %d %d %d %d", &r.a, &r.b, &r.mode, &r.pitch, r.par, r.par + 1, r.par + 2, r.par + 3, r.par + 4) == 9 && r.a >= 0 && r.a < r.b && r.b <= s->n && r.mode >= 0 && r.mode < M_N && r.pitch >= -24 && r.pitch <= 24) {
        int good = 1; for (int i = 0; i < P_N; i++) good &= r.par[i] >= 0 && r.par[i] <= 100; if (good) *q = r; }
    fclose(f);
}
static int setWrite(const char *name, const Set *q) {
    char fn[192]; setPath(fn, sizeof fn, name); FILE *f = fopen(fn, "w"); if (!f) return -1;
    fprintf(f, "sampler1 %d %d %d %d %d %d %d %d %d\n", q->a, q->b, q->mode, q->pitch, q->par[0], q->par[1], q->par[2], q->par[3], q->par[4]); return fclose(f) ? -1 : 0;
}
static int opposite(const int16_t *d, int n) { // left and right cancel each other out: usually a plug or cable without ground contact
    double s = 0, e = 0; for (int i = 0; i < n; i++) { double a = d[2 * i], b = d[2 * i + 1]; s += (a + b) * (a + b); e += (a - b) * (a - b); }
    return n > 0 && e / n > 40000 && s < e * .01;
}
// After recording: put start and end around the sound. Nothing is cut off, both can be moved back.
static void findSound(const Sample *s, int *a, int *b) {
    const int16_t *d = s->d + 2 * PAD; int top = 0, i, k; *a = 0; *b = s->n;
    for (i = 0; i < 2 * s->n; i++) if (abs(d[i]) > top) top = abs(d[i]);
    if (top < 100) return;
    for (i = 0; i < 2 * s->n && abs(d[i]) < top / 25; i++) {}
    for (k = 2 * s->n - 1; k > i && abs(d[k]) < top / 80; k--) {}
    *a = i / 2 - s->rate / 250; if (*a < 0) *a = 0;
    *b = k / 2 + s->rate / 20; if (*b > s->n) *b = s->n;
}
