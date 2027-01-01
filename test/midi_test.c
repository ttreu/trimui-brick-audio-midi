// Test the MIDI part with a fake keyboard (a pipe instead of a device)
#define MIDI_DEV "/tmp/mt/midiC*D*"
#define MIDI_SYS "/tmp/mt/usb"
#define MIDI_CARD "/tmp/mt/sound"
#include "../src/midi.h"
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>
static void put(const char *fn, const char *s) { FILE *f = fopen(fn, "w"); assert(f); fputs(s, f); fclose(f); }
int main(void) {
    assert(!system("rm -rf /tmp/mt; mkdir -p /tmp/mt/usb/1-1:1.1"));
    midiScan(); assert(!MI.ports && !MI.noDriver);
    put("/tmp/mt/usb/1-1:1.1/bInterfaceClass", "01\n"); put("/tmp/mt/usb/1-1:1.1/bInterfaceSubClass", "03\n");
    midiScan(); assert(MI.noDriver);
    assert(!mkfifo("/tmp/mt/midiC3D0", 0600)); int w = open("/tmp/mt/midiC3D0", O_RDWR | O_NONBLOCK); assert(w >= 0);
    assert(!system("mkdir -p /tmp/mt/soc/5101400.ohci0-controller/card3 /tmp/mt/sound; ln -s /tmp/mt/soc/5101400.ohci0-controller/card3 /tmp/mt/sound/card3"));
    midiScan(); assert(MI.ports == 1 && !MI.noDriver && !strcmp(MI.name, "Bottom: MIDI device 3")); midiScan(); assert(MI.ports == 1);
    midiPoll(); assert(!MI.total);
    // note on, clock in between, running status, release as note on with 0
    unsigned char a[] = {0x90, 60, 0xF8, 100, 64, 90, 60, 0}; assert(write(w, a, 8) == 8); midiPoll();
    assert(MI.total == 3 && MI.notes == 2 && !strcmp(MI.last, "Note C4 released"));
    unsigned char b[] = {0xF0, 1, 2, 3, 0xF7, 0xB0, 1, 77}; assert(write(w, b, 8) == 8); midiPoll();
    assert(MI.total == 4 && !strcmp(MI.last, "Control 1: 77"));
    unsigned char c[] = {0xC0, 4, 0xE0, 0, 64, 0x91, 69, 127}; assert(write(w, c, 8) == 8); midiPoll();
    assert(MI.total == 7 && MI.notes == 3 && !strcmp(MI.last, "Note A4, velocity 127"));
    close(midiP[0].fd); midiP[0].fd = open("/tmp/mt", O_RDONLY); remove("/tmp/mt/midiC3D0"); // read error = unplugged
    midiPoll(); assert(!MI.ports); midiReport(stdout); midiClose(); puts("MIDI OK"); return 0;
}
