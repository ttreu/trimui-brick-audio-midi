// Tests the ALSA layer with the real libasound. Cards are faked, sound comes from files.
#include "../src/audio.h"
#include <alsa/asoundlib.h>
#include <assert.h>
#include <math.h>
#include <stdlib.h>
// Card 0 = built in, card 1 = USB with two inputs; sel: one input with a selector
struct fake { int card; }; static int sel; static int written = -1, sw = 0, swap = 1;
int __wrap_snd_card_next(int *c) { *c = *c < 1 ? *c + 1 : -1; return 0; }
int __wrap_snd_ctl_open(snd_ctl_t **c, const char *n, int m) { (void)m; struct fake *f = malloc(sizeof *f); f->card = n[3] - '0'; *c = (void *)f; return 0; }
int __wrap_snd_ctl_close(snd_ctl_t *c) { free(c); return 0; }
static int curcard;
int __wrap_snd_ctl_card_info(snd_ctl_t *c, snd_ctl_card_info_t *i) { (void)i; curcard = ((struct fake *)c)->card; return 0; }
const char *__wrap_snd_ctl_card_info_get_id(const snd_ctl_card_info_t *i) { (void)i; return curcard ? "Adapter" : "audiocodec"; }
const char *__wrap_snd_ctl_card_info_get_name(const snd_ctl_card_info_t *i) { (void)i; return curcard ? "Test USB Audio" : "audiocodec"; }
const char *__wrap_snd_ctl_card_info_get_driver(const snd_ctl_card_info_t *i) { (void)i; return curcard ? "USB-Audio" : "audiocodec"; }
int __wrap_snd_ctl_pcm_next_device(snd_ctl_t *c, int *d) { int max = ((struct fake *)c)->card && !sel ? 1 : 0; *d = *d < max ? *d + 1 : -1; return 0; }
int __wrap_snd_ctl_pcm_info(snd_ctl_t *c, snd_pcm_info_t *i) { return ((struct fake *)c)->card && snd_pcm_info_get_device(i) == 1 && snd_pcm_info_get_stream(i) == SND_PCM_STREAM_PLAYBACK ? -ENOENT : 0; }
int __wrap_snd_ctl_elem_list(snd_ctl_t *c, snd_ctl_elem_list_t *l) { (void)c; (void)l; return 0; }
unsigned __wrap_snd_ctl_elem_list_get_count(const snd_ctl_elem_list_t *l) { (void)l; return !sel ? 0 : curcard ? 2 : 1; }
unsigned __wrap_snd_ctl_elem_list_get_used(const snd_ctl_elem_list_t *l) { (void)l; return !sel ? 0 : curcard ? 2 : 1; }
unsigned __wrap_snd_ctl_elem_list_get_numid(const snd_ctl_elem_list_t *l, unsigned i) { (void)l; return curcard ? 7 + i : 9; }
static unsigned it;
int __wrap_snd_ctl_elem_info(snd_ctl_t *c, snd_ctl_elem_info_t *i) { (void)c; (void)i; return 0; }
void __wrap_snd_ctl_elem_info_set_item(snd_ctl_elem_info_t *i, unsigned v) { (void)i; it = v; }
const char *__wrap_snd_ctl_elem_info_get_name(const snd_ctl_elem_info_t *i) { return snd_ctl_elem_info_get_numid(i) == 9 ? "DAC Swap" : snd_ctl_elem_info_get_numid(i) == 7 ? "PCM Capture Source" : "Mic Capture Switch"; }
snd_ctl_elem_type_t __wrap_snd_ctl_elem_info_get_type(const snd_ctl_elem_info_t *i) { return snd_ctl_elem_info_get_numid(i) != 8 ? SND_CTL_ELEM_TYPE_ENUMERATED : SND_CTL_ELEM_TYPE_BOOLEAN; }
unsigned __wrap_snd_ctl_elem_info_get_count(const snd_ctl_elem_info_t *i) { (void)i; return 1; }
unsigned __wrap_snd_ctl_elem_info_get_items(const snd_ctl_elem_info_t *i) { (void)i; return 2; }
const char *__wrap_snd_ctl_elem_info_get_item_name(const snd_ctl_elem_info_t *i) { (void)i; return it ? "Line" : "Mic"; }
int __wrap_snd_ctl_elem_info_is_readable(const snd_ctl_elem_info_t *i) { (void)i; return 1; }
int __wrap_snd_ctl_elem_info_is_writable(const snd_ctl_elem_info_t *i) { (void)i; return 1; }
int __wrap_snd_ctl_elem_read(snd_ctl_t *c, snd_ctl_elem_value_t *v) { (void)c; if (snd_ctl_elem_value_get_numid(v) == 9) snd_ctl_elem_value_set_enumerated(v, 0, (unsigned)swap); return 0; }
int __wrap_snd_ctl_elem_write(snd_ctl_t *c, snd_ctl_elem_value_t *v) { (void)c; if (snd_ctl_elem_value_get_numid(v) == 9) swap = (int)snd_ctl_elem_value_get_enumerated(v, 0); else if (snd_ctl_elem_value_get_numid(v) == 7) written = (int)snd_ctl_elem_value_get_enumerated(v, 0); else sw = snd_ctl_elem_value_get_boolean(v, 0); return 0; }

int main(void) {
    Devs d; char err[96]; static int16_t b[RATE * 2], in[RATE * 2];
    for (int i = 0; i < RATE; i++) { in[2 * i] = (int16_t)(8000 * sin(i * .06)); in[2 * i + 1] = (int16_t)(3000 * sin(i * .09)); }
    FILE *f = fopen("/tmp/in.raw", "wb"); for (int k = 0; k < 6; k++) fwrite(in, 4, RATE, f); fclose(f);
    au_scan(&d, "/tmp/r1.txt");
    for (int i = 0; i < d.nin; i++) printf("in %s | %s\n", d.in[i].label, d.in[i].pcm);
    for (int i = 0; i < d.nout; i++) printf("out %s | %s\n", d.out[i].label, d.out[i].pcm);
    assert(d.nin == 3 && d.nout == 2 && !strcmp(d.usbname, "Test USB Audio") && !strcmp(d.in[2].label, "Brick microphone"));
    void *h = au_open(&d.in[1], 1, err, sizeof err); if (!h) { puts(err); return 1; }
    int got = 0, z = 0; while (got < RATE && z < 50) { int n = au_read(h, b + got * 2, 512 < RATE - got ? 512 : RATE - got); assert(n >= 0); if (!n) z++; got += n; }
    au_close(h); printf("read %d, waits %d\n", got, z); assert(got == RATE && !memcmp(b, in, sizeof in));
    h = au_open(&d.out[0], 0, err, sizeof err); if (!h) { puts(err); return 1; }
    int put = 0; z = 0; while (put < RATE && z < 50) { int n = au_write(h, in + put * 2, 512 < RATE - put ? 512 : RATE - put); assert(n >= 0); if (!n) z++; put += n; }
    au_drain(h); au_close(h); f = fopen("/tmp/out.raw", "rb"); assert(f); memset(b, 0, sizeof b); size_t r = fread(b, 4, RATE, f); fclose(f);
    printf("written %d, in the file %zu\n", put, r); assert(put == RATE && r == RATE && !memcmp(b, in, sizeof in));
    Dev bad = d.in[0]; snprintf(bad.pcm, sizeof bad.pcm, "doesnotexist"); assert(!au_open(&bad, 1, err, sizeof err)); printf("Error text: %s\n", err);
    sel = 1; au_scan(&d, "/tmp/r2.txt"); for (int i = 0; i < d.nin; i++) printf("in %s | %s, position %d\n", d.in[i].label, d.in[i].pcm, d.in[i].item);
    assert(d.nin == 3 && !strcmp(d.in[1].label, "USB: Line") && sw == 1 && swap == 0);
    h = au_open(&d.in[1], 1, err, sizeof err); assert(h && written == 1); au_close(h);
    // A MIDI keyboard (card without pcm) must not change the signature, an audio adapter must
    assert(!system("rm -rf /tmp/pa; mkdir -p /tmp/pa/card0/pcm0p; echo audiocodec > /tmp/pa/card0/id")); unsigned s0 = au_signature();
    assert(!system("mkdir -p /tmp/pa/card1/midi0; echo A32 > /tmp/pa/card1/id") && au_signature() == s0);
    assert(!system("mkdir -p /tmp/pa/card2/pcm0c; echo CB5 > /tmp/pa/card2/id") && au_signature() != s0);
    puts("ALSA OK"); return 0;
}
