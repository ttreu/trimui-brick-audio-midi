// MIDI keyboards: own thread that wakes up as soon as a byte arrives. Every message goes to midiSend().
#pragma once
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef MIDI_DEV
#define MIDI_DEV "/dev/snd/midiC*D*"
#define MIDI_CARD "/sys/class/sound"
#define MIDI_PROC "/proc/asound"
#endif
#define MAXMIDI 4
typedef struct { int fd, st, have, d0; char path[64], name[80]; } Port;
static Port port[MAXMIDI]; static volatile int midiBottom; static char midiName[80]; // name of the first keyboard, "" = none
static SDL_atomic_t midiRun;
static void midiSend(int st, int a, int b);
static void midiByte(Port *p, unsigned char b) { // SysEx and clock are skipped
    if (b >= 0xF8) return;
    if (b & 0x80) { p->st = b < 0xF0 ? b : 0; p->have = 0; return; }
    if (!p->st) return;
    if ((p->st & 0xE0) == 0xC0) return; // program change, pressure
    if (!p->have) { p->d0 = b; p->have = 1; return; }
    p->have = 0; midiSend(p->st, p->d0, b);
}
static void midiNames(void) {
    int bot = 0; const char *n = "";
    for (int k = 0; k < MAXMIDI; k++) if (port[k].path[0]) { if (!*n) n = port[k].name; bot |= !strncmp(port[k].name, "Bottom", 6); }
    snprintf(midiName, sizeof midiName, "%s", n); midiBottom = bot;
}
static void midiScan(void) {
    glob_t g; if (glob(MIDI_DEV, 0, NULL, &g)) return;
    for (size_t i = 0; i < g.gl_pathc; i++) {
        int k, fr = -1;
        for (k = 0; k < MAXMIDI; k++) { if (port[k].path[0] && !strcmp(port[k].path, g.gl_pathv[i])) break; if (!port[k].path[0] && fr < 0) fr = k; }
        if (k < MAXMIDI || fr < 0) continue;
        int fd = open(g.gl_pathv[i], O_RDONLY | O_NONBLOCK); if (fd < 0) continue;
        Port *p = &port[fr]; memset(p, 0, sizeof *p); p->fd = fd; snprintf(p->path, sizeof p->path, "%s", g.gl_pathv[i]);
        int c = 0, d = 0; char fn[128], nm[64] = "MIDI keyboard", full[PATH_MAX]; const char *q = strrchr(p->path, '/'); sscanf(q ? q + 1 : p->path, "midiC%dD%d", &c, &d);
        snprintf(fn, sizeof fn, MIDI_PROC "/card%d/midi%d", c, d); FILE *f = fopen(fn, "r");
        if (f) { if (fgets(nm, sizeof nm, f)) nm[strcspn(nm, "\n")] = 0; fclose(f); }
        snprintf(fn, sizeof fn, MIDI_CARD "/card%d", c); const char *w = ""; // top port 5200000, bottom port 5101000
        if (realpath(fn, full)) w = strstr(full, "/5101") ? "Bottom: " : strstr(full, "/5200") ? "Top: " : "";
        snprintf(p->name, sizeof p->name, "%s%s", w, nm); fprintf(stderr, "MIDI found: %s (%s)\n", p->name, p->path);
    }
    globfree(&g); midiNames();
}
static void midiStep(int ms) { // wait up to ms, then read everything
    struct pollfd f[MAXMIDI]; int at[MAXMIDI], n = 0;
    for (int k = 0; k < MAXMIDI; k++) if (port[k].path[0]) { f[n].fd = port[k].fd; f[n].events = POLLIN; f[n].revents = 0; at[n++] = k; }
    if (poll(f, (nfds_t)n, ms) <= 0) return;
    for (int i = 0; i < n; i++) {
        if (!f[i].revents) continue;
        Port *p = &port[at[i]]; unsigned char b[256]; ssize_t r = read(p->fd, b, sizeof b);
        for (ssize_t j = 0; j < r; j++) midiByte(p, b[j]);
        if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR)) { // unplugged: let no note hang
            fprintf(stderr, "MIDI gone: %s\n", p->name); close(p->fd); p->path[0] = 0; midiNames(); midiSend(0xB0, 123, 0); midiSend(0xB0, 1, 0); midiSend(0xE0, 0, 64); // also wheel and bend back to normal
        }
    }
}
static int SDLCALL midiLoop(void *u) {
    (void)u; Uint32 last = 0; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    while (SDL_AtomicGet(&midiRun)) { Uint32 t = SDL_GetTicks(); if (!last || t - last > 1000) { midiScan(); last = t | 1; } midiStep(100); }
    for (int k = 0; k < MAXMIDI; k++) if (port[k].path[0]) { close(port[k].fd); port[k].path[0] = 0; }
    return 0;
}
