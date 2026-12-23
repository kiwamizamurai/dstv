#include "check.h"
#include "../src/arib.h"

static void conv(const uint8_t *in, size_t n, char *out, size_t cap) { arib_to_sjis(in, n, (uint8_t *)out, cap); }

int main(void)
{
    char o[64];
    // default sets: G0 = kanji (GL), G2 = hiragana (GR). JIS 0x467c ("日") -> Shift-JIS 0x93fa
    { const uint8_t in[] = { 0x46, 0x7c }; conv(in, 2, o, sizeof o); CHECK_STR(o, "\x93\xfa"); }
    // hiragana in GR: 0xa2 -> JIS 0x2422 "あ" -> 0x82a0
    { const uint8_t in[] = { 0xa2 }; conv(in, 1, o, sizeof o); CHECK_STR(o, "\x82\xa0"); }
    // alphanumerics in G1 via LS1 (0x0e) and back with LS0 (0x0f)
    { const uint8_t in[] = { 0x0e, 'A', 'b', '1', 0x0f, 0xa2 }; conv(in, 6, o, sizeof o); CHECK_STR(o, "Ab1\x82\xa0"); }
    // ESC ( J designates alphanumerics into G0
    { const uint8_t in[] = { 0x1b, 0x28, 0x4a, 'X', 'Y' }; conv(in, 5, o, sizeof o); CHECK_STR(o, "XY"); }
    // katakana into G2 (ESC * 1) read from GR: 0xa2 -> JIS 0x2522 "ア" -> 0x8341
    { const uint8_t in[] = { 0x1b, 0x2a, 0x31, 0xa2 }; conv(in, 4, o, sizeof o); CHECK_STR(o, "\x83\x41"); }
    // space is passed through, control codes are skipped
    { const uint8_t in[] = { 0x20, 0x0d, 0x0a, 'Q' }; conv(in, 4, o, sizeof o); CHECK_STR(o, " "); }
    // unsupported 2-byte row becomes '?'
    { const uint8_t in[] = { 0x7a, 0x21 }; conv(in, 2, o, sizeof o); CHECK_STR(o, "?"); }
    // truncated input never reads past the end
    { const uint8_t in[] = { 0x46 }; size_t r = arib_to_sjis(in, 1, (uint8_t *)o, sizeof o); CHECK_INT(r, 0); }
    { const uint8_t in[] = { 0x1b }; size_t r = arib_to_sjis(in, 1, (uint8_t *)o, sizeof o); CHECK_INT(r, 0); }
    // output capacity is respected and the result is always terminated
    { uint8_t in[40]; for (int i = 0; i < 40; i += 2) { in[i] = 0x46; in[i + 1] = 0x7c; }
      char small[8]; size_t r = arib_to_sjis(in, 40, (uint8_t *)small, sizeof small); CHECK(r < sizeof small); CHECK_INT(small[r], 0); }
    CHECK_INT(arib_to_sjis((const uint8_t *)"", 0, (uint8_t *)o, 0), 0);
    DONE("arib");
}
