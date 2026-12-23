#include "cc.h"
#include <string.h>

static unsigned be16(const uint8_t *p) { return (unsigned)(p[0] << 8 | p[1]); }
static unsigned be24(const uint8_t *p) { return (unsigned)(p[0] << 16 | p[1] << 8 | p[2]); }

enum { HEADER = 18, TRAILER = 2, ID_MGMT = 0, ID_MGMT_B = 32, ID_STMT = 1, ID_STMT_B = 33, ID_STMT_C = 34, UNIT_SEP = 0x1f, UNIT_TEXT = 0x20 };

int cc_parse(const uint8_t *m, size_t n, cc_msg *out)
{
    out->is_statement = 0; out->text = NULL; out->text_len = 0;
    if (n < HEADER + TRAILER) return CC_ERR_SHORT;
    if (m[0] != 0x34 || m[1] != 0x06) return CC_ERR_HEADER;
    size_t total = be16(m + 2), body = be16(m + 16);
    if (total > n || HEADER + body + TRAILER != total) return CC_ERR_LENGTH;
    unsigned id = m[13] >> 2;
    if (id == ID_MGMT || id == ID_MGMT_B) return CC_OK;
    if (id != ID_STMT && id != ID_STMT_B && id != ID_STMT_C) return CC_ERR_TYPE;
    out->is_statement = 1;
    const uint8_t *b = m + HEADER;
    size_t off = 1;                                   // time control mode byte
    if (body < off) return CC_ERR_UNIT;
    unsigned tmd = b[0] >> 6;
    if (tmd == 1 || tmd == 2) off += 5;               // presentation time follows
    if (body < off + 3) return CC_ERR_UNIT;
    size_t loop = be24(b + off); off += 3;
    if (off + loop > body) return CC_ERR_UNIT;
    const uint8_t *u = b + off, *end = b + off + loop;
    while (end - u >= 5) {
        if (u[0] != UNIT_SEP) return CC_ERR_UNIT;
        size_t sz = be24(u + 2);
        if ((size_t)(end - u) < 5 + sz) return CC_ERR_UNIT;
        if (u[1] == UNIT_TEXT) { out->text = u + 5; out->text_len = sz; return CC_OK; }
        u += 5 + sz;
    }
    return CC_OK;
}

void cc_clear(cc_screen *s) { memset(s, 0, sizeof *s); }

static void new_line(cc_screen *s)
{
    if (s->n == CC_LINES) {
        memmove(s->line[0], s->line[1], sizeof s->line[0] * (CC_LINES - 1));
        memmove(&s->len[0], &s->len[1], sizeof s->len[0] * (CC_LINES - 1));
        s->n--;
    }
    s->len[s->n] = 0; s->line[s->n][0] = 0; s->n++;
}

static void put(cc_screen *s, const uint8_t *bytes, unsigned count)
{
    if (!s->n) new_line(s);
    if (s->len[s->n - 1] + count > CC_LINE_BYTES - 1) new_line(s);
    uint8_t *l = s->line[s->n - 1]; unsigned *len = &s->len[s->n - 1];
    memcpy(l + *len, bytes, count); *len += count; l[*len] = 0;
}

// JIS X 0208 (row j1, cell j2, 0x21..0x7e) to Shift-JIS.
static void jis_to_sjis(unsigned j1, unsigned j2, uint8_t out[2])
{
    out[0] = (uint8_t)(((j1 + 1) >> 1) + (j1 < 0x5f ? 0x70 : 0xb0));
    out[1] = (uint8_t)(j2 + ((j1 & 1) ? (j2 < 0x60 ? 0x1f : 0x20) : 0x7e));
}

// Number of parameter bytes that follow a control code (0 for none). CSI and TIME are handled separately.
static unsigned param_bytes(uint8_t c)
{
    switch (c) {
    case 0x16: case 0x8b: case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x97: case 0x98: return 1;
    case 0x1c: return 2;
    default: return 0;
    }
}

void cc_apply(cc_screen *s, const uint8_t *t, size_t len)
{
    size_t i = 0;
    while (i < len) {
        uint8_t c = t[i];
        if (c >= 0xa1 && c <= 0xfe) {
            if (i + 1 >= len) break;
            uint8_t d = t[i + 1];
            if (d >= 0xa1 && d <= 0xfe) {
                uint8_t o[2];
                if (c <= 0xf4) jis_to_sjis(c & 0x7f, d & 0x7f, o); else { o[0] = 0x81; o[1] = 0xa0; }   // additional symbols: a box
                put(s, o, 2);
                i += 2;
            } else i++;                                                    // stray byte
        } else if (c == 0x0c) { cc_clear(s); i++; }
        else if (c == 0x0d || c == 0x0a) { new_line(s); i++; }
        else if (c >= 0x21 && c <= 0x7e) { put(s, &c, 1); i++; }
        else if (c == 0x20) { uint8_t sp = 0x20; put(s, &sp, 1); i++; }
        else if (c == 0x1b) {                                              // ESC: skip intermediates up to the final byte
            i++;
            while (i < len && t[i] >= 0x20 && t[i] <= 0x2f) i++;
            if (i < len) i++;
        } else if (c == 0x9b) {                                            // CSI: parameters up to a final byte >= 0x40
            i++;
            while (i < len && t[i] < 0x40) i++;
            if (i < len) i++;
        } else if (c == 0x9d) {                                            // TIME: a mode byte and one value
            i += 3;
        } else {
            unsigned p = param_bytes(c);
            if (c == 0x90 && i + 1 < len && t[i + 1] == 0x20) p = 2;       // COL with a palette number
            i += 1 + p;
        }
    }
}
