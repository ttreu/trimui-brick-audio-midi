// Pretend input and output with different speed and uneven timing: the sound must go through without jumps
#include "../src/monitor.h"
#include <stdio.h>
#include <stdlib.h>
static Mon M; static int bad;
static double f0 = 300. / 48000;
static void run(double speed, int block, int gap, const char *name) {
    memset(&M, 0, sizeof M); double due = 0, t = 0, jump = 0, lo = 1e9, hi = 0, y1 = 0, y2 = 0; long in = 0; int16_t b[2 * MONPER]; float o[2 * 1024]; int quiet = 0, blocks = 48000 * 40 / block; srand(3);
    double bend = pow(2 * M_PI * f0, 2) * .5;
    for (int i = 0; i < blocks; i++) {
        t += block; // the output clock
        while (due + (rand() % 3) * 30 <= t * speed) { if (!(gap && i > blocks / 2 && i < blocks / 2 + 20)) { for (int k = 0; k < MONPER; k++) b[2 * k] = b[2 * k + 1] = (int16_t)lrint(16384 * sin(2 * M_PI * f0 * (double)(in + k))); monPut(&M, b, MONPER); } in += MONPER; due += MONPER; }
        monGet(&M, o, block, 1); double have = (double)M.w - M.r;
        if (M.run && i > blocks / 4) { if (have < lo) lo = have; if (have > hi) hi = have; } if (!M.run && i > 100) quiet++;
        for (int k = 0; k < block; k++) { double y = o[2 * k], d = fabs(y - 2 * y1 + y2); if (d > jump && i * block > 24000) jump = d; /* after the fade-in at the start */ y2 = y1; y1 = y; }
    }
    int good = jump < bend * (gap ? 30 : 1.6) && (gap ? quiet > 0 && quiet < 60 && M.run : !quiet); bad |= !good;
    printf("%-28s store %5.0f to %5.0f frames, roughest step %.2f, silent blocks %d  %s\n", name, lo, hi, jump / bend, quiet, good ? "ok" : "WRONG");
}
int main(void) {
    run(1, 128, 0, "same speed, 128"); run(1, 256, 0, "same speed, 256"); run(1, 1024, 0, "same speed, 1024"); run(1.0005, 256, 0, "input 0.05 % faster"); run(.9995, 128, 0, "input 0.05 % slower"); run(1, 256, 1, "input stops for a moment");
    { // switch on and off: nothing old may be heard, and after switching on the sound must come
        memset(&M, 0, sizeof M); static int16_t b[2 * MONPER]; float q[256]; int heard[4] = {0}, in = 0;
        for (int i = 0; i < 4000; i++) { int part = i / 1000, feed = part == 1 || part == 3; if (feed) for (in += 128; in >= MONPER; in -= MONPER) { for (int k = 0; k < 2 * MONPER; k++) b[k] = 8000; monPut(&M, b, MONPER); } monGet(&M, q, 128, 1); if (fabsf(q[0]) > .01f) heard[part]++; }
        int good = !heard[0] && heard[1] > 950 && heard[2] < 20 && heard[3] > 950; bad |= !good; printf("Switched on and off: blocks with sound %d %d %d %d  %s\n", heard[0], heard[1], heard[2], heard[3], good ? "ok" : "WRONG");
    }
    float o[256]; memset(&M, 0, sizeof M); for (int i = 0; i < 50; i++) { monGet(&M, o, 128, i & 1); for (int k = 0; k < 256; k++) bad |= o[k] != 0; } // nothing plugged in
    puts(bad ? "MONITOR FAILED" : "MONITOR OK"); return bad;
}
