#define MIDI_DEV "/tmp/k/midiC*D*"
#define MIDI_CARD "/tmp/k/cards"
#define MIDI_PROC "/tmp/k/proc"
#include "../src/keys.h"
#include <assert.h>
#include <sys/stat.h>
static int ev[64][3], n;
static void midiSend(int s, int a, int b) { assert(n < 64); ev[n][0] = s; ev[n][1] = a; ev[n++][2] = b; }
static int is(int i, int s, int a, int b) { return ev[i][0] == s && ev[i][1] == a && ev[i][2] == b; }
int main(void) {
    assert(!system("mkdir -p /tmp/k/proc/card1 /tmp/k/cards /tmp/k/devices/5101000-ohci/card1; ln -s /tmp/k/devices/5101000-ohci/card1 /tmp/k/cards/card1; echo 'Arturia KeyStep 32' > /tmp/k/proc/card1/midi0"));
    assert(!mkfifo("/tmp/k/midiC1D0", 0600)); int w = open("/tmp/k/midiC1D0", O_RDWR); midiScan(); midiScan();
    assert(midiBottom && !strcmp(midiName, "Bottom: Arturia KeyStep 32"));
    unsigned char m[] = {0x90, 60, 100, 0xF8, 64, 90, 0xFE, 0x80, 60, 0, 0xD0, 5, 6, 0xE0, 0, 64, 0xF0, 1, 2, 3, 0xF7, 0xB0, 1, 0x7F}; assert(write(w, m, sizeof m) == sizeof m); midiStep(100);
    assert(n == 5 && is(0, 0x90, 60, 100) && is(1, 0x90, 64, 90) && is(2, 0x80, 60, 0) && is(3, 0xE0, 0, 64) && is(4, 0xB0, 1, 127));
    close(w); midiStep(100); assert(n == 8 && is(5, 0xB0, 123, 0) && is(6, 0xB0, 1, 0) && is(7, 0xE0, 0, 64) && !midiName[0] && !midiBottom); // unplugged
    (void)midiLoop; puts("KEYS OK"); return 0;
}
