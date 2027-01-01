// Writes and reads WAV files of all kinds, broken ones too
#define DIRNAME "/tmp/smp-test"
#include "../src/files.h"
#include <assert.h>
static Sample A, B;
static void raw(const char *n, int fmt, int ch, int rate, int bits, const void *d, unsigned len, int junk) {
    char fn[99]; snprintf(fn, 99, DIRNAME "/%s", n); FILE *f = fopen(fn, "wb"); assert(f); unsigned v; unsigned short s;
    fwrite("RIFF\0\0\0\0WAVE", 1, 12, f); if (junk) { fwrite("LIST\3\0\0\0abc\0", 1, 12, f); }
    fwrite("fmt ", 1, 4, f); v = fmt == 0xFFFE ? 40 : 16; fwrite(&v, 4, 1, f); s = (unsigned short)fmt; fwrite(&s, 2, 1, f); s = (unsigned short)ch; fwrite(&s, 2, 1, f); v = (unsigned)rate; fwrite(&v, 4, 1, f); v = (unsigned)(rate * ch * bits / 8); fwrite(&v, 4, 1, f); s = (unsigned short)(ch * bits / 8); fwrite(&s, 2, 1, f); s = (unsigned short)bits; fwrite(&s, 2, 1, f);
    if (fmt == 0xFFFE) { unsigned char x[24] = {22, 0, 24, 0, 0, 0, 0, 0, 1, 0}; fwrite(x, 1, 24, f); }
    fwrite("data", 1, 4, f); v = len; fwrite(&v, 4, 1, f); fwrite(d, 1, len, f); fclose(f);
}
static int at(int i, int c) { return B.d[2 * (PAD + i) + c]; }
int main(void) {
    assert(!system("rm -rf " DIRNAME)); listFiles(); assert(nfiles == 0);
    A.n = 1000; A.rate = 44100; for (int i = 0; i < 2000; i++) A.d[2 * PAD + i] = (int16_t)(i * 7 - 5000);
    char n[64]; freeName(n, 64, "rec"); assert(!strcmp(n, "rec-001.wav") && !wavWrite(n, &A, 100, 600)); freeName(n, 64, "rec"); assert(!strcmp(n, "rec-002.wav"));
    assert(!wavRead("rec-001.wav", &B) && B.n == 500 && B.rate == 44100 && at(0, 0) == 200 * 7 - 5000 && at(499, 1) == 1199 * 7 - 5000 && at(500, 0) == 0);
    unsigned char b8[4] = {128, 255, 0, 192}; raw("8.wav", 1, 1, 8000, 8, b8, 4, 1); assert(!wavRead("8.wav", &B) && B.n == 4 && at(0, 0) == 0 && at(1, 0) == 32512 && at(1, 1) == 32512 && at(2, 0) == -32768);
    unsigned char b24[12] = {9, 0x34, 0x12, 9, 0xFF, 0xFF, 0, 0, 0x80, 0, 0xFF, 0x7F}; raw("24.wav", 0xFFFE, 2, 96000, 24, b24, 12, 0); assert(!wavRead("24.wav", &B) && B.n == 2 && B.rate == 96000 && at(0, 0) == 0x1234 && at(0, 1) == -1 && at(1, 0) == -32768 && at(1, 1) == 32767);
    float fl[6] = {.5f, -2, 0, NAN, 1, 0}; raw("f.wav", 3, 3, 48000, 32, fl, 24, 1); assert(!wavRead("f.wav", &B) && B.n == 2 && at(0, 0) == 16384 && at(0, 1) == -32768 && at(1, 0) == 0 && at(1, 1) == 32767);
    raw("adpcm.wav", 2, 1, 48000, 4, b24, 12, 0); assert(wavRead("adpcm.wav", &B) && B.n == 0);
    raw("big.wav", 1, 2, 48000, 16, b24, 12, 0); FILE *f = fopen(DIRNAME "/big.wav", "r+b"); fseek(f, 40, SEEK_SET); unsigned huge = 0xFFFFFFF0u; fwrite(&huge, 4, 1, f); fclose(f); assert(!wavRead("big.wav", &B) && B.n == 3); // wrong length in the file
    f = fopen(DIRNAME "/text.wav", "w"); fputs("hello", f); fclose(f); assert(wavRead("text.wav", &B)); assert(wavRead("missing.wav", &B));
    f = fopen(DIRNAME "/._rec-001.wav", "w"); fclose(f); f = fopen(DIRNAME "/note.txt", "w"); fclose(f); listFiles(); assert(nfiles == 7 && findFile("rec-001.wav") >= 0 && findFile("._rec-001.wav") < 0);
    int16_t o[2000]; for (int i = 0; i < 1000; i++) { o[2 * i] = (int16_t)(3000 * sin(i * .1)); o[2 * i + 1] = (int16_t)-o[2 * i]; } assert(opposite(o, 1000)); // like a plug without ground
    for (int i = 0; i < 1000; i++) o[2 * i + 1] = o[2 * i]; assert(!opposite(o, 1000)); for (int i = 0; i < 1000; i++) o[2 * i + 1] = (int16_t)(3000 * sin(i * .17)); assert(!opposite(o, 1000)); memset(o, 0, sizeof o); assert(!opposite(o, 1000));
    Set s, t; setRead("rec-001.wav", &A, &s); assert(s.a == 0 && s.b == 1000 && s.par[0] == 100); s = (Set){10, 900, M_LOOP, -12, {50, 20, 30, 40, 60}}; assert(!setWrite("rec-001.wav", &s)); setRead("rec-001.wav", &A, &t); assert(!memcmp(&s, &t, sizeof s));
    A.n = 500; setRead("rec-001.wav", &A, &t); assert(t.b == 500 && t.mode == M_HELD); // settings that do not fit the sample are ignored
    A.n = 48000; A.rate = 48000; memset(A.d, 0, sizeof(int16_t) * 200000); for (int i = 20000; i < 30000; i++) A.d[2 * (PAD + i)] = 9000; int a, b; findSound(&A, &a, &b); assert(a == 20000 - 192 && b == 29999 + 2400);
    memset(A.d, 0, sizeof(int16_t) * 200000); findSound(&A, &a, &b); assert(a == 0 && b == 48000);
    static int16_t lng[2 * 10]; (void)lng; assert(wavWrite("no/such/folder.wav", &A, 0, 10) < 0);
    assert(!system("rm -rf " DIRNAME)); puts("FILES OK"); return 0;
}
