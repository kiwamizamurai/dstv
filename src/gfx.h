// 2D drawing primitives on an RGB555 bitmap (no hardware access, everything is clipped to the bitmap).
#ifndef DSTV_GFX_H
#define DSTV_GFX_H
#include <stdint.h>

typedef struct { uint16_t *px; int w, h; } gfx_surface;

void gfx_rect(const gfx_surface *s, int x, int y, int w, int h, uint16_t c);
void gfx_round_rect(const gfx_surface *s, int x, int y, int w, int h, int r, uint16_t c);
void gfx_disc(const gfx_surface *s, int cx, int cy, int r, uint16_t c);
void gfx_ring(const gfx_surface *s, int cx, int cy, int r, int thickness, uint16_t c);   // r is the outer radius
void gfx_line(const gfx_surface *s, int x0, int y0, int x1, int y1, uint16_t c);
void gfx_gradient_v(const gfx_surface *s, int y, int h, uint16_t top, uint16_t bottom);   // full width
void gfx_fade(const gfx_surface *s, uint16_t to, int t);                                  // blends every pixel towards `to` (t 0..256)

#endif
