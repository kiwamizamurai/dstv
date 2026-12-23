#include "nftr.h"
#include <string.h>

enum { FINF_PAYLOAD = 0x18, CGLP_HDR = 8, MAX_BLOCKS = 64 };

static int rd16(const nftr *f, size_t o, uint32_t *v) { if (o + 2 > f->n) return -1; *v = f->d[o] | (f->d[o + 1] << 8); return 0; }
static int rd32(const nftr *f, size_t o, uint32_t *v)
{
    if (o + 4 > f->n) return -1;
    *v = f->d[o] | (f->d[o + 1] << 8) | (f->d[o + 2] << 16) | ((uint32_t)f->d[o + 3] << 24);
    return 0;
}

int nftr_open(nftr *f, const uint8_t *data, size_t n)
{
    memset(f, 0, sizeof *f);
    f->d = data; f->n = n;
    if (n < FINF_PAYLOAD + 16 || memcmp(data, "RTFN", 4) != 0) return -1;
    uint32_t cglp, cwdh, cmap, tlen;
    if (rd32(f, FINF_PAYLOAD + 8, &cglp) || rd32(f, FINF_PAYLOAD + 12, &cwdh) || rd32(f, FINF_PAYLOAD + 16, &cmap)) return -1;
    if (cglp + CGLP_HDR > n) return -1;
    f->cell_w = data[cglp]; f->cell_h = data[cglp + 1]; f->bpp = data[cglp + 6];
    if (rd16(f, cglp + 2, &tlen)) return -1;
    f->glyph_bytes = tlen; f->glyph_data = cglp + CGLP_HDR; f->cwdh = cwdh; f->cmap = cmap;
    if (f->bpp != 1 || f->cell_w <= 0 || f->cell_h <= 0 || f->glyph_bytes == 0) return -1;
    return 0;
}

int nftr_open_narc(nftr *f, const uint8_t *narc, size_t n)
{
    // NARC header (16) + BTAF (size, count, then start/end pairs) + BTNF + GMIF
    if (n < 16 + 12 + 8 || memcmp(narc, "NARC", 4) != 0) return -1;
    uint32_t btaf, btnf, start, end;
    memcpy(&btaf, narc + 16 + 4, 4);
    size_t p = 16 + btaf;
    if (p + 8 > n) return -1;
    memcpy(&btnf, narc + p + 4, 4);
    p += btnf;
    size_t gmif = p + 8;
    memcpy(&start, narc + 16 + 12, 4); memcpy(&end, narc + 16 + 16, 4);
    if (end < start || gmif + end > n) return -1;
    return nftr_open(f, narc + gmif + start, end - start);
}

int nftr_glyph_index(const nftr *f, uint32_t code)
{
    uint32_t q = f->cmap;
    for (int hops = 0; q && hops < MAX_BLOCKS; hops++) {
        uint32_t first, last, type, next;
        if (rd16(f, q, &first) || rd16(f, q + 2, &last) || rd32(f, q + 4, &type) || rd32(f, q + 8, &next)) return -1;
        type &= 0xffff;
        if (code >= first && code <= last) {
            uint32_t v;
            if (type == 0) { if (rd16(f, q + 12, &v)) return -1; return (int)(v + (code - first)); }
            if (type == 1) { if (rd16(f, q + 12 + 2 * (code - first), &v)) return -1; if (v != 0xffff) return (int)v; }
            if (type == 2) {
                uint32_t cnt; if (rd16(f, q + 12, &cnt)) return -1;
                for (uint32_t i = 0; i < cnt; i++) {
                    uint32_t c, g;
                    if (rd16(f, q + 14 + 4 * i, &c) || rd16(f, q + 16 + 4 * i, &g)) return -1;
                    if (c == code) return (int)g;
                }
            }
        }
        q = next;
    }
    return -1;
}

int nftr_advance(const nftr *f, int glyph)
{
    uint32_t q = f->cwdh;
    for (int hops = 0; q && hops < MAX_BLOCKS; hops++) {
        uint32_t first, last, next;
        if (rd16(f, q, &first) || rd16(f, q + 2, &last) || rd32(f, q + 4, &next)) break;
        if ((uint32_t)glyph >= first && (uint32_t)glyph <= last) {
            size_t o = q + 8 + 3 * ((uint32_t)glyph - first) + 2;
            if (o < f->n) return f->d[o];
            break;
        }
        q = next;
    }
    return f->cell_w;
}

const uint8_t *nftr_glyph(const nftr *f, int glyph)
{
    if (glyph < 0) return NULL;
    size_t o = f->glyph_data + (size_t)glyph * f->glyph_bytes;
    return o + f->glyph_bytes <= f->n ? f->d + o : NULL;
}
