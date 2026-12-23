// Reader for NFTR bitmap fonts (the format used inside the cartridge's NARC font archives). Read-only, bounds checked.
#ifndef DSTV_NFTR_H
#define DSTV_NFTR_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *d; size_t n;
    uint32_t glyph_data, glyph_bytes, cmap, cwdh;
    int cell_w, cell_h, bpp;
} nftr;

// Opens an NFTR image. Only 1 bit-per-pixel fonts are accepted. Returns 0 on success.
int nftr_open(nftr *f, const uint8_t *data, size_t n);
// Opens the first file of a NARC archive that holds an NFTR. Returns 0 on success.
int nftr_open_narc(nftr *f, const uint8_t *narc, size_t n);
// Glyph index for a Shift-JIS code (single byte, or lead<<8|trail), or -1.
int nftr_glyph_index(const nftr *f, uint32_t code);
// Horizontal advance in pixels.
int nftr_advance(const nftr *f, int glyph);
// Packed 1-bpp bitmap, row-major, MSB first, cell_w*cell_h bits; NULL if out of range.
const uint8_t *nftr_glyph(const nftr *f, int glyph);

#endif
