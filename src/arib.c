#include "arib.h"

enum charset { GS_KANJI, GS_ALNUM, GS_HIRA, GS_KATA, GS_JISKATA, GS_OTHER };

enum {
    ARIB_ESC = 0x1b, ARIB_LS1 = 0x0e, ARIB_LS0 = 0x0f, ARIB_SS2 = 0x19, ARIB_SS3 = 0x1d,
    ARIB_ESC_LS2 = 0x6e, ARIB_ESC_LS3 = 0x6f, ARIB_ESC_LS1R = 0x7e, ARIB_ESC_LS2R = 0x7d, ARIB_ESC_LS3R = 0x7c,
    ARIB_KANJI_MAX_ROW = 0x74, ARIB_HIRA_MAX = 0x73, ARIB_KATA_MAX = 0x76
};

static enum charset charset_from_final(int final_byte, int two_byte)
{
    if (two_byte) return (final_byte == 0x42 || final_byte == 0x39 || final_byte == 0x3a) ? GS_KANJI : GS_OTHER;
    switch (final_byte) {
    case 0x4a: case 0x36: return GS_ALNUM;
    case 0x30: case 0x37: return GS_HIRA;
    case 0x31: case 0x38: return GS_KATA;
    case 0x49: return GS_JISKATA;
    default: return GS_OTHER;
    }
}

// JIS X 0208 (row j1, cell j2) -> Shift-JIS
static size_t put_jis(uint8_t *out, size_t o, uint8_t j1, uint8_t j2)
{
    uint8_t s1 = (uint8_t)((j1 + 1) / 2 + (j1 <= 0x5e ? 0x70 : 0xb0)), s2;
    if (j1 & 1) { s2 = (uint8_t)(j2 + 0x1f); if (s2 >= 0x7f) s2++; } else s2 = (uint8_t)(j2 + 0x7e);
    out[o++] = s1; out[o++] = s2;
    return o;
}

typedef struct {
    enum charset g[4];
    int two_byte[4];   // set k is a 2-byte set
    int gl, gr, single_shift;
} decoder;

static void decoder_init(decoder *d)
{
    d->g[0] = GS_KANJI; d->g[1] = GS_ALNUM; d->g[2] = GS_HIRA; d->g[3] = GS_OTHER;
    d->two_byte[0] = 1; d->two_byte[1] = d->two_byte[2] = d->two_byte[3] = 0;
    d->gl = 0; d->gr = 2; d->single_shift = -1;
}

// Handles an ESC sequence starting after the ESC byte. Returns the new input position.
static size_t handle_escape(decoder *d, const uint8_t *b, size_t i, size_t n)
{
    if (i >= n) return i;
    uint8_t e = b[i++];
    switch (e) {
    case ARIB_ESC_LS2: d->gl = 2; return i;
    case ARIB_ESC_LS3: d->gl = 3; return i;
    case ARIB_ESC_LS1R: d->gr = 1; return i;
    case ARIB_ESC_LS2R: d->gr = 2; return i;
    case ARIB_ESC_LS3R: d->gr = 3; return i;
    default: break;
    }
    if (e == 0x24) {   // 2-byte designation
        if (i >= n) return i;
        uint8_t f = b[i++]; int k = 0;
        if (f >= 0x28 && f <= 0x2b) { k = f - 0x28; if (i >= n) return i; f = b[i++]; }
        if (f == 0x20) return i < n ? i + 1 : i;   // DRCS: skip
        d->g[k] = charset_from_final(f, 1); d->two_byte[k] = 1;
    } else if (e >= 0x28 && e <= 0x2b) {   // 1-byte designation
        int k = e - 0x28;
        if (i >= n) return i;
        uint8_t f = b[i++];
        if (f == 0x20) return i < n ? i + 1 : i;
        d->g[k] = charset_from_final(f, 0); d->two_byte[k] = 0;
    }
    return i;
}

// Skips a control code and its parameters. Returns the new input position.
static size_t skip_control(const uint8_t *b, size_t i, size_t n, uint8_t c)
{
    if (c == 0x16 || (c >= 0x90 && c <= 0x95) || c == 0x97 || c == 0x98) return i + 1;
    if (c == 0x1c) return i + 2;
    if (c == 0x9b) { while (i < n && !(b[i] >= 0x40 && b[i] <= 0x7e)) i++; return i + 1; }
    if (c == 0x9d) return i + 1;
    return i;
}

size_t arib_to_sjis(const uint8_t *b, size_t n, uint8_t *out, size_t cap)
{
    if (cap == 0) return 0;
    decoder d; decoder_init(&d);
    size_t o = 0, i = 0;
    while (i < n && o + 3 < cap) {
        uint8_t c = b[i++];
        if (c == ARIB_ESC) { i = handle_escape(&d, b, i, n); continue; }
        if (c == ARIB_LS1) { d.gl = 1; continue; }
        if (c == ARIB_LS0) { d.gl = 0; continue; }
        if (c == ARIB_SS2) { d.single_shift = 2; continue; }
        if (c == ARIB_SS3) { d.single_shift = 3; continue; }
        if (c == 0x20 || c == 0xa0) { out[o++] = 0x20; continue; }
        if (c < 0x20 || (c >= 0x7f && c <= 0xa0)) { i = skip_control(b, i, n, c); continue; }
        int k;
        if (c <= 0x7e) { k = d.single_shift >= 0 ? d.single_shift : d.gl; d.single_shift = -1; }
        else { k = d.gr; c &= 0x7f; }
        if (d.two_byte[k]) {
            if (i >= n) break;
            uint8_t c2 = b[i++] & 0x7f;
            if (d.g[k] == GS_KANJI && c <= ARIB_KANJI_MAX_ROW) o = put_jis(out, o, c, c2); else out[o++] = '?';
            continue;
        }
        switch (d.g[k]) {
        case GS_ALNUM: out[o++] = c; break;
        case GS_HIRA: if (c <= ARIB_HIRA_MAX) o = put_jis(out, o, 0x24, c); else out[o++] = '?'; break;
        case GS_KATA: if (c <= ARIB_KATA_MAX) o = put_jis(out, o, 0x25, c); else out[o++] = '?'; break;
        case GS_JISKATA: out[o++] = (uint8_t)(c | 0x80); break;
        default: break;   // macro / unsupported set: drop
        }
    }
    out[o] = 0;
    return o;
}
