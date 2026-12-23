#include "check.h"
#include "../src/cc.h"
#include <string.h>

// Builds a reply: 34 06 LL LL 08 <time> 01 80 ff f0 <id byte> 00 00 <body len> <body> <2 trailing bytes>
static size_t build(uint8_t *m, uint8_t idbyte, const uint8_t *body, size_t blen)
{
    size_t n = 18 + blen + 2;
    memset(m, 0, n);
    m[0] = 0x34; m[1] = 0x06; m[2] = (uint8_t)(n >> 8); m[3] = (uint8_t)n; m[4] = 0x08;
    m[5] = 1; m[6] = 2; m[7] = 3; m[8] = 4; m[9] = 0x01; m[10] = 0x80; m[11] = 0xff; m[12] = 0xf0; m[13] = idbyte;
    m[16] = (uint8_t)(blen >> 8); m[17] = (uint8_t)blen;
    memcpy(m + 18, body, blen);
    return n;
}

// A statement body: time control mode 0, one text data unit.
static size_t statement(uint8_t *b, const uint8_t *text, size_t tl)
{
    size_t unit = 5 + tl;
    b[0] = 0x3f; b[1] = 0; b[2] = (uint8_t)(unit >> 8); b[3] = (uint8_t)unit;
    b[4] = 0x1f; b[5] = 0x20; b[6] = 0; b[7] = (uint8_t)(tl >> 8); b[8] = (uint8_t)tl;
    memcpy(b + 9, text, tl);
    return 4 + unit;
}

static void parse_tests(void)
{
    uint8_t m[300], body[200]; cc_msg c;
    const uint8_t text[] = { 0x0c, 0x87, 0xa4, 0xa2, 0xa4, 0xa4 };            // clear, white, "ai" in hiragana
    size_t bl = statement(body, text, sizeof text), n = build(m, 0x04, body, bl);
    CHECK_INT(cc_parse(m, n, &c), CC_OK);
    CHECK_INT(c.is_statement, 1); CHECK_INT(c.text_len, sizeof text);
    CHECK(c.text && !memcmp(c.text, text, sizeof text));
    CHECK_INT(cc_parse(m, n + 5, &c), CC_OK);                                  // extra bytes after the message are fine
    CHECK_INT(cc_parse(m, n - 1, &c), CC_ERR_LENGTH);                          // cut short
    CHECK_INT(cc_parse(m, 10, &c), CC_ERR_SHORT);
    m[0] = 0x44; CHECK_INT(cc_parse(m, n, &c), CC_ERR_HEADER); m[0] = 0x34;
    m[17]++; CHECK_INT(cc_parse(m, n, &c), CC_ERR_LENGTH); m[17]--;            // body length that does not add up
    m[13] = 0x3e; CHECK_INT(cc_parse(m, n, &c), CC_ERR_TYPE); m[13] = 0x04;    // the 30-byte status block carries such a type
    m[13] = 0x00; CHECK_INT(cc_parse(m, n, &c), CC_OK); CHECK_INT(c.is_statement, 0); CHECK(c.text == NULL); m[13] = 0x04;
    CHECK_INT(cc_parse(m, n, &c), CC_OK);
    // statement with a presentation time (mode 1): five bytes follow the mode byte
    uint8_t b2[200]; size_t bl2 = 0;
    b2[0] = 0x7f; memset(b2 + 1, 0xaa, 5); bl2 = 6;
    b2[bl2++] = 0; b2[bl2++] = 0; b2[bl2++] = 7; b2[bl2++] = 0x1f; b2[bl2++] = 0x20; b2[bl2++] = 0; b2[bl2++] = 0; b2[bl2++] = 2; b2[bl2++] = 'h'; b2[bl2++] = 'i';
    n = build(m, 0x04, b2, bl2); CHECK_INT(cc_parse(m, n, &c), CC_OK); CHECK_INT(c.text_len, 2);
    // a first unit that is not text is skipped
    uint8_t b3[200]; size_t k = 0; b3[k++] = 0x3f; b3[k++] = 0; b3[k++] = 0; b3[k++] = 15;
    b3[k++] = 0x1f; b3[k++] = 0x30; b3[k++] = 0; b3[k++] = 0; b3[k++] = 4; memset(b3 + k, 0, 4); k += 4;
    b3[k++] = 0x1f; b3[k++] = 0x20; b3[k++] = 0; b3[k++] = 0; b3[k++] = 1; b3[k++] = 'x';
    n = build(m, 0x04, b3, k); CHECK_INT(cc_parse(m, n, &c), CC_OK); CHECK_INT(c.text_len, 1);
    b3[4] = 0x00; n = build(m, 0x04, b3, k); CHECK_INT(cc_parse(m, n, &c), CC_ERR_UNIT);   // a unit must start with 0x1f
}

static void text_tests(void)
{
    cc_screen s; cc_clear(&s);
    // two hiragana (JIS 0x2422 = a, 0x2424 = i) -> Shift-JIS 82a0 82a2
    const uint8_t t1[] = { 0xa4, 0xa2, 0xa4, 0xa4 };
    cc_apply(&s, t1, sizeof t1);
    CHECK_INT(s.n, 1); CHECK_INT(s.len[0], 4);
    CHECK_INT(s.line[0][0], 0x82); CHECK_INT(s.line[0][1], 0xa0); CHECK_INT(s.line[0][2], 0x82); CHECK_INT(s.line[0][3], 0xa2);
    // ideographic space 0x2121 -> 8140; JIS 0x5f21 -> e040 (first row of the second plane)
    const uint8_t t2[] = { 0xa1, 0xa1, 0xdf, 0xa1 };
    cc_clear(&s); cc_apply(&s, t2, sizeof t2);
    CHECK_INT(s.line[0][0], 0x81); CHECK_INT(s.line[0][1], 0x40); CHECK_INT(s.line[0][2], 0xe0); CHECK_INT(s.line[0][3], 0x40);
    // control codes: colour/size are skipped, 0x0d starts a line, 0x0c clears
    const uint8_t t3[] = { 0x0c, 0x87, 0x8a, 'A', 0x89, 'B', 0x0d, 0x86, 'C' };
    cc_clear(&s); cc_apply(&s, t3, sizeof t3);
    CHECK_INT(s.n, 2); CHECK_STR(s.line[0], "AB"); CHECK_STR(s.line[1], "C");
    const uint8_t t4[] = { 0x0c, 'Z' };
    cc_apply(&s, t4, sizeof t4);
    CHECK_INT(s.n, 1); CHECK_STR(s.line[0], "Z");
    // parameters of control codes must not leak into the text: COL 0x20 0x41, FLC 0x40, SZX 0x60, APS 2 bytes, CSI ... final
    const uint8_t t5[] = { 0x90, 0x20, 0x41, 'a', 0x91, 0x40, 'b', 0x8b, 0x60, 'c', 0x1c, 0x41, 0x42, 'd', 0x9b, 0x31, 0x32, 0x3b, 0x37, 0x20, 0x53, 'e', 0x1b, 0x28, 0x4a, 'f' };
    cc_clear(&s); cc_apply(&s, t5, sizeof t5);
    CHECK_STR(s.line[0], "abcdef");
    // a truncated two-byte character and an unfinished escape do not read past the end
    const uint8_t t6[] = { 'x', 0xa4 };
    cc_clear(&s); cc_apply(&s, t6, sizeof t6); CHECK_STR(s.line[0], "x");
    const uint8_t t7[] = { 'y', 0x1b, 0x28 };
    cc_clear(&s); cc_apply(&s, t7, sizeof t7); CHECK_STR(s.line[0], "y");
    // wrapping: 30 two-byte characters do not fit one line (43 bytes) and flow into the next
    uint8_t t8[60]; for (int i = 0; i < 30; i++) { t8[2 * i] = 0xa4; t8[2 * i + 1] = 0xa2; }
    cc_clear(&s); cc_apply(&s, t8, sizeof t8);
    CHECK_INT(s.n, 2); CHECK_INT(s.len[0], 42); CHECK_INT(s.len[1], 18);
    // only the last CC_LINES lines are kept
    const uint8_t t9[] = { 'a', 0x0d, 'b', 0x0d, 'c', 0x0d, 'd' };
    cc_clear(&s); cc_apply(&s, t9, sizeof t9);
    CHECK_INT(s.n, 3); CHECK_STR(s.line[0], "b"); CHECK_STR(s.line[2], "d");
    // an additional symbol (lead 0xf5+) becomes a box instead of garbage
    const uint8_t t10[] = { 0xf5, 0xa1 };
    cc_clear(&s); cc_apply(&s, t10, sizeof t10); CHECK_INT(s.line[0][0], 0x81); CHECK_INT(s.line[0][1], 0xa0);
}

int main(void)
{
    parse_tests();
    text_tests();
    DONE("cc");
}
