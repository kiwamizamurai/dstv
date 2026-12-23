#include "check.h"
#include <stdlib.h>
#include "../src/swav.h"

static void put16(unsigned char *p, unsigned v) { p[0] = v & 255; p[1] = v >> 8; }
static void put32(unsigned char *p, unsigned v) { put16(p, v & 0xffff); put16(p + 2, v >> 16); }

// A tiny archive: wave 0 = ADPCM 22050 Hz with 3 words, wave 1 = PCM16 44100 Hz with loop start 1 and 2 more words.
static size_t build(unsigned char *b)
{
    memset(b, 0, 512);
    memcpy(b, "SWAR", 4); memcpy(b + 0x10, "DATA", 4);
    put32(b + 0x38, 2); put32(b + 0x3c, 0x100); put32(b + 0x40, 0x140);
    unsigned char *w0 = b + 0x100; w0[0] = 2; w0[1] = 0; put16(w0 + 2, 22050); put16(w0 + 6, 0); put32(w0 + 8, 3); w0[12] = 0xaa;
    unsigned char *w1 = b + 0x140; w1[0] = 1; w1[1] = 1; put16(w1 + 2, 44100); put16(w1 + 6, 1); put32(w1 + 8, 2); w1[12] = 0xbb;
    return 0x180;
}

int main(void)
{
    unsigned char b[512];
    size_t n = build(b);
    swav w;
    CHECK_INT(swav_count(b, n), 2);
    CHECK(swav_open(b, n, 0, &w) == 0);
    CHECK_INT(w.rate, 22050); CHECK_INT(w.bytes, 12); CHECK(w.adpcm == 1); CHECK(w.data == b + 0x10c && w.data[0] == 0xaa);
    CHECK(swav_open(b, n, 1, &w) == 0);
    CHECK_INT(w.rate, 44100); CHECK_INT(w.bytes, 12); CHECK(w.adpcm == 0); CHECK(w.data[0] == 0xbb);   // loop start counts towards the length
    CHECK(swav_open(b, n, 2, &w) != 0);                    // out of range
    CHECK(swav_open(b, 0x120, 1, &w) != 0);                // truncated before wave 1 ends
    CHECK(swav_open(b, 0x40, 0, &w) != 0);
    b[0] = 'X'; CHECK_INT(swav_count(b, n), -1); CHECK(swav_open(b, n, 0, &w) != 0); b[0] = 'S';
    b[0x100] = 3; CHECK(swav_open(b, n, 0, &w) != 0);      // unknown sample type (PSG/noise are not waves)

    CHECK_INT(swav_rate_for_note(22050, 60, 60), 22050);
    CHECK_INT(swav_rate_for_note(22050, 72, 60), 44100);
    CHECK_INT(swav_rate_for_note(22050, 48, 60), 11025);
    unsigned up = swav_rate_for_note(10000, 67, 60);        // a fifth up: about 1.4983x
    CHECK(up > 14900 && up < 15050);
    unsigned down = swav_rate_for_note(10000, 53, 60);
    CHECK(down > 6600 && down < 6700);
    CHECK_INT(swav_rate_for_note(44100, 90, 60), 65535);   // clamped to the hardware limit
    CHECK(swav_rate_for_note(100, 0, 100) >= 1);
    DONE("swav");
}
