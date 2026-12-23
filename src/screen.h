// The bottom screen as a 256x192 RGB555 bitmap with text drawn from the cartridge's own font.
#ifndef DSTV_SCREEN_H
#define DSTV_SCREEN_H
#include <stdint.h>
#include "gfx.h"
#include "nftr.h"

#define SCR_W 256
#define SCR_H 192
#define RGB(r, g, b) ((uint16_t)(0x8000 | (r) | ((g) << 5) | ((b) << 10)))   // 5 bits per channel

void scr_init(const nftr *font);                  // font may be NULL (text then advances without drawing)
void scr_fill(int x, int y, int w, int h, uint16_t c);
// Shift-JIS text (ASCII passes through). Draws while x < max_x. Returns the x after the last glyph.
int  scr_text(int x, int y, const uint8_t *sjis, uint16_t c, int max_x);
// Same, onto any RGB555 bitmap of w*h pixels (used for the top screen). Clipped to the bitmap.
int  scr_text_on(uint16_t *px, int w, int h, int x, int y, const uint8_t *sjis, uint16_t c);
int  scr_text_width(const uint8_t *sjis);
// Draws starting at x (which may lie left of clip_l) but only inside the columns clip_l..clip_r-1: for scrolling text.
int  scr_text_clipped(int x, int y, const uint8_t *sjis, uint16_t c, int clip_l, int clip_r);
int  scr_str(int x, int y, const char *ascii, uint16_t c, int max_x);
void scr_flush(void);                             // copy to the display
const uint16_t *scr_pixels(void);
gfx_surface scr_surface(void);                    // the bottom-screen bitmap, for the drawing primitives in gfx.h
int  scr_text_center(int cx, int y, const uint8_t *sjis, uint16_t c);   // draws centred on cx; returns the x it started at

#endif
