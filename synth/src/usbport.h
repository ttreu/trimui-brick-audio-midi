// Bottom USB port of the Brick: notices a keyboard and switches the port. Same as in Audio-Test.
#pragma once
#include <SDL.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char msg[128];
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
