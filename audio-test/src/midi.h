// MIDI input: reads connected keyboards straight from /dev/snd/midiC*D*, without the ALSA library
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef MIDI_DEV
#define MIDI_DEV "/dev/snd/midiC*D*"
#define MIDI_SYS "/sys/bus/usb/devices"
#define MIDI_CARD "/sys/class/sound"
#endif
#define MAXMIDI 4
typedef struct { int fd, st, have, need, d0; char path[64], name[64]; } MidiPort;
static MidiPort midiP[MAXMIDI];
static struct { int ports, total, notes, noDriver, openErr, usb; char name[64], last[64]; } MI;

static int midiLine(const char *fn, char *b, int n) { // first line of a file
    FILE *f = fopen(fn, "r"); b[0] = 0; if (!f) return 0;
    if (!fgets(b, n, f)) b[0] = 0;
    fclose(f); b[strcspn(b, "\n")] = 0; return b[0] != 0;
}
// Handle one byte. SysEx, clock and active sensing are skipped.
static void midiByte(MidiPort *p, unsigned char b) {
    static const char *N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (b >= 0xF8) return;
    if (b & 0x80) { p->st = b < 0xF0 ? b : 0; p->have = 0; p->need = (b & 0xE0) == 0xC0 ? 1 : 2; return; }
    if (!p->st) return;
    if (p->need == 2 && !p->have) { p->d0 = b; p->have = 1; return; }
    p->have = 0; MI.total++;
    int t = p->st >> 4, k = p->d0, ch = (p->st & 15) + 1;
    if (t == 9 && b) { MI.notes++; snprintf(MI.last, sizeof MI.last, "Note %s%d, velocity %d", N[k % 12], k / 12 - 1, b); }
    else if (t == 8 || t == 9) snprintf(MI.last, sizeof MI.last, "Note %s%d released", N[k % 12], k / 12 - 1);
    else if (t == 11) snprintf(MI.last, sizeof MI.last, "Control %d: %d", k, b);
    else if (t == 14) snprintf(MI.last, sizeof MI.last, "Pitch bend: %d", (b << 7 | k) - 8192);
    else if (t == 12) snprintf(MI.last, sizeof MI.last, "Program %d", b + 1);
    else snprintf(MI.last, sizeof MI.last, "Pressure: %d", b);
    fprintf(stderr, "MIDI %s, channel %d: %s\n", p->name, ch, MI.last);
}
static void midiScan(void) { // open new devices, about once a second
    glob_t g; int found = 0, err = 0;
    if (!glob(MIDI_DEV, 0, NULL, &g)) {
        for (size_t i = 0; i < g.gl_pathc; i++) {
            int k, fr = -1; found++;
            for (k = 0; k < MAXMIDI; k++) { if (midiP[k].path[0] && !strcmp(midiP[k].path, g.gl_pathv[i])) break; if (!midiP[k].path[0] && fr < 0) fr = k; }
            if (k < MAXMIDI || fr < 0) continue;
            int fd = open(g.gl_pathv[i], O_RDONLY | O_NONBLOCK);
            if (fd < 0) { err = errno; continue; }
            MidiPort *p = &midiP[fr]; memset(p, 0, sizeof *p); p->fd = fd; snprintf(p->path, sizeof p->path, "%s", g.gl_pathv[i]);
            int c = 0, d = 0; char fn[64]; const char *q = strrchr(p->path, '/'); sscanf(q ? q + 1 : p->path, "midiC%dD%d", &c, &d);
            snprintf(fn, sizeof fn, "/proc/asound/card%d/midi%d", c, d);
            if (!midiLine(fn, p->name, sizeof p->name)) snprintf(p->name, sizeof p->name, "MIDI device %d", c);
            // On the Brick the top port is controller 5200000, the bottom port 5101000
            char full[4096], nm[64]; snprintf(fn, sizeof fn, MIDI_CARD "/card%d", c); memcpy(nm, p->name, sizeof nm);
            if (realpath(fn, full)) { const char *where = strstr(full, "/5101") ? "Bottom" : strstr(full, "/5200") ? "Top" : NULL; if (where) snprintf(p->name, sizeof p->name, "%s: %.54s", where, nm); }
            fprintf(stderr, "MIDI found: %s (%s)\n", p->name, p->path);
        }
        globfree(&g);
    }
    MI.openErr = err; MI.ports = 0; MI.name[0] = 0;
    for (int k = 0; k < MAXMIDI; k++) if (midiP[k].path[0]) { if (!MI.ports++) snprintf(MI.name, sizeof MI.name, "%s", midiP[k].name); }
    // Does a USB device offer MIDI (class 1, subclass 3) although there is no driver?
    MI.usb = 0;
    if (!glob(MIDI_SYS "/*/bInterfaceSubClass", 0, NULL, &g)) {
        for (size_t i = 0; i < g.gl_pathc; i++) {
            char a[16], c[16], fn[256]; if (!midiLine(g.gl_pathv[i], a, sizeof a) || strcmp(a, "03")) continue;
            snprintf(fn, sizeof fn, "%.*sbInterfaceClass", (int)(strlen(g.gl_pathv[i]) - strlen("bInterfaceSubClass")), g.gl_pathv[i]);
            if (midiLine(fn, c, sizeof c) && !strcmp(c, "01")) MI.usb++;
        }
        globfree(&g);
    }
    MI.noDriver = MI.usb && !found;
}
static void midiPoll(void) {
    unsigned char b[256];
    for (int k = 0; k < MAXMIDI; k++) {
        MidiPort *p = &midiP[k]; if (!p->path[0]) continue;
        ssize_t n = read(p->fd, b, sizeof b);
        for (ssize_t i = 0; i < n; i++) midiByte(p, b[i]);
        if (n < 0 && errno != EAGAIN && errno != EINTR) { fprintf(stderr, "MIDI gone: %s\n", p->name); close(p->fd); p->path[0] = 0; midiScan(); }
    }
}
static void midiReport(FILE *f) {
    fprintf(f, "\nMIDI\n  open devices: %d%s%s, USB MIDI interfaces: %d%s\n", MI.ports, MI.ports ? ", " : "", MI.name, MI.usb, MI.noDriver ? " (no driver!)" : "");
    if (MI.openErr) fprintf(f, "  could not open: %s\n", strerror(MI.openErr));
    fprintf(f, "  messages: %d, of these notes: %d, last: %s\n\nUSB devices\n", MI.total, MI.notes, MI.last[0] ? MI.last : "nothing");
    glob_t g; if (glob(MIDI_SYS "/*/product", 0, NULL, &g)) return;
    for (size_t i = 0; i < g.gl_pathc; i++) {
        char nm[96], mw[32], fn[256]; if (!midiLine(g.gl_pathv[i], nm, sizeof nm)) continue;
        snprintf(fn, sizeof fn, "%.*sbMaxPower", (int)(strlen(g.gl_pathv[i]) - strlen("product")), g.gl_pathv[i]); midiLine(fn, mw, sizeof mw);
        fprintf(f, "  %s, %s\n", nm, mw);
    }
    globfree(&g);
}
static int midiBottom(void) { for (int k = 0; k < MAXMIDI; k++) if (midiP[k].path[0] && !strncmp(midiP[k].name, "Bottom", 6)) return 1; return 0; }
static void midiClose(void) { for (int k = 0; k < MAXMIDI; k++) if (midiP[k].path[0]) { close(midiP[k].fd); midiP[k].path[0] = 0; } }
