#include "check.h"
#include "../src/nftr.h"
#include "../src/stations.h"
#include <stdlib.h>

static void w16(uint8_t *p, unsigned v) { p[0] = v & 255; p[1] = v >> 8; }
static void w32(uint8_t *p, uint32_t v) { w16(p, v & 0xffff); w16(p + 2, v >> 16); }

// A tiny synthetic NFTR: 8x8 cell, 8 bytes per glyph, 3 glyphs. CMAP0 maps 'A'..'B' -> 0..1, CMAP1 (table) maps 0x82a0 -> 2.
static size_t make_nftr(uint8_t *b)
{
    memset(b, 0, 512);
    memcpy(b, "RTFN", 4);
    memcpy(b + 0x10, "FNIF", 4);
    const uint32_t cglp = 0x40, cwdh = 0x70, cmap0 = 0x90, cmap1 = 0xa8;
    w32(b + 0x18 + 8, cglp); w32(b + 0x18 + 12, cwdh); w32(b + 0x18 + 16, cmap0);
    b[cglp] = 8; b[cglp + 1] = 8; w16(b + cglp + 2, 8); b[cglp + 6] = 1;
    for (int g = 0; g < 3; g++) for (int r = 0; r < 8; r++) b[cglp + 8 + g * 8 + r] = (uint8_t)(g == 0 ? 0xff : g == 1 ? 0x80 : 0x01);
    w16(b + cwdh, 0); w16(b + cwdh + 2, 2); w32(b + cwdh + 4, 0);
    for (int g = 0; g < 3; g++) { b[cwdh + 8 + 3 * g] = 0; b[cwdh + 8 + 3 * g + 1] = 8; b[cwdh + 8 + 3 * g + 2] = (uint8_t)(6 + g); }
    w16(b + cmap0, 'A'); w16(b + cmap0 + 2, 'B'); w16(b + cmap0 + 4, 0); w32(b + cmap0 + 8, cmap1); w16(b + cmap0 + 12, 0);
    w16(b + cmap1, 0x82a0); w16(b + cmap1 + 2, 0x82a1); w16(b + cmap1 + 4, 1); w32(b + cmap1 + 8, 0);
    w16(b + cmap1 + 12, 2); w16(b + cmap1 + 14, 0xffff);
    return 512;
}

int main(void)
{
    uint8_t buf[512]; size_t n = make_nftr(buf);
    nftr f; CHECK_INT(nftr_open(&f, buf, n), 0);
    CHECK_INT(f.cell_w, 8); CHECK_INT(f.cell_h, 8);
    CHECK_INT(nftr_glyph_index(&f, 'A'), 0); CHECK_INT(nftr_glyph_index(&f, 'B'), 1);
    CHECK_INT(nftr_glyph_index(&f, 0x82a0), 2); CHECK_INT(nftr_glyph_index(&f, 0x82a1), -1);   // 0xffff in the table = unmapped
    CHECK_INT(nftr_glyph_index(&f, 'Z'), -1);
    CHECK_INT(nftr_advance(&f, 0), 6); CHECK_INT(nftr_advance(&f, 2), 8);   // glyph 2 has width 8
    CHECK(nftr_glyph(&f, 0) != NULL && nftr_glyph(&f, 0)[0] == 0xff);
    CHECK(nftr_glyph(&f, 3) != NULL); CHECK(nftr_glyph(&f, 100000) == NULL); CHECK(nftr_glyph(&f, -1) == NULL);
    // rejects non-fonts and 2-bit fonts, and survives truncation at every length
    uint8_t bad[512]; memcpy(bad, buf, n); bad[0] = 'X'; CHECK_INT(nftr_open(&f, bad, n), -1);
    memcpy(bad, buf, n); bad[0x40 + 6] = 2; CHECK_INT(nftr_open(&f, bad, n), -1);
    for (size_t cut = 0; cut <= n; cut++) { nftr g; if (nftr_open(&g, buf, cut) == 0) { (void)nftr_glyph_index(&g, 'A'); (void)nftr_glyph_index(&g, 0x82a0); (void)nftr_advance(&g, 2); (void)nftr_glyph(&g, 2); } }
    // a CMAP chain that loops back to itself must terminate
    nftr_open(&f, buf, n); w32(buf + 0xa8 + 8, 0x90); CHECK_INT(nftr_glyph_index(&f, 'Z'), -1);

    // NARC wrapper: header(16) BTAF(12 + 8) BTNF(16) GMIF(8 + font)
    uint8_t nb[1024]; memset(nb, 0, sizeof nb); make_nftr(buf);
    memcpy(nb, "NARC", 4); memcpy(nb + 16, "BTAF", 4); w32(nb + 20, 20); w16(nb + 24, 1); w32(nb + 28, 0); w32(nb + 32, 512);
    memcpy(nb + 36, "BTNF", 4); w32(nb + 40, 16);
    memcpy(nb + 52, "GMIF", 4); w32(nb + 56, 520); memcpy(nb + 60, buf, 512);
    CHECK_INT(nftr_open_narc(&f, nb, 60 + 512), 0); CHECK_INT(nftr_glyph_index(&f, 'B'), 1);
    CHECK_INT(nftr_open_narc(&f, nb, 100), -1);                 // truncated
    CHECK_INT(nftr_open_narc(&f, nb, 10), -1); nb[0] = 'X'; CHECK_INT(nftr_open_narc(&f, nb, 572), -1);

    // station table: 28-byte rows
    uint8_t rows[28 * 3]; memset(rows, 0, sizeof rows);
    w16(rows, 0x4010); rows[2] = 32; memcpy(rows + 4, "first", 5);
    w16(rows + 28, 0x4010); rows[28 + 2] = 44; memcpy(rows + 28 + 4, "second", 6);
    w16(rows + 56, 0x4011); rows[56 + 2] = 32; memcpy(rows + 56 + 4, "other", 5);
    CHECK_STR(station_lookup(rows, 3, 0x4010, 32), "first");
    CHECK_STR(station_lookup(rows, 3, 0x4010, 44), "second");
    CHECK_STR(station_lookup(rows, 3, 0x4010, 55), "first");     // right network, unlisted channel: first row of that network
    CHECK_STR(station_lookup(rows, 3, 0x4011, 32), "other");
    CHECK(station_lookup(rows, 3, 0x4012, 32) == NULL); CHECK(station_lookup(rows, 3, 0, 32) == NULL);
    CHECK(station_lookup(NULL, 3, 0x4010, 32) == NULL); CHECK(station_lookup(rows, 0, 0x4010, 32) == NULL);
    DONE("text");
}
