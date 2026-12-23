#include "gfx.h"
#include "anim.h"

static int isqrt(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }

static void put(const gfx_surface *s, int x, int y, uint16_t c)
{
    if (x >= 0 && x < s->w && y >= 0 && y < s->h) s->px[y * s->w + x] = c;
}

static void span(const gfx_surface *s, int x0, int x1, int y, uint16_t c)   // x1 exclusive
{
    if (y < 0 || y >= s->h) return;
    if (x0 < 0) x0 = 0;
    if (x1 > s->w) x1 = s->w;
    for (int x = x0; x < x1; x++) s->px[y * s->w + x] = c;
}

void gfx_rect(const gfx_surface *s, int x, int y, int w, int h, uint16_t c)
{
    for (int j = 0; j < h; j++) span(s, x, x + w, y + j, c);
}

void gfx_round_rect(const gfx_surface *s, int x, int y, int w, int h, int r, uint16_t c)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int j = 0; j < h; j++) {
        int d = j < r ? r - j : (j >= h - r ? j - (h - r) + 1 : 0);   // distance below/above the corner circle's centre row
        int inset = 0;
        if (d) { int q = r * r - (2 * d - 1) * (2 * d - 1) / 4; inset = r - isqrt(q < 0 ? 0 : q); }   // corner circle at half-pixel rows
        span(s, x + inset, x + w - inset, y + j, c);
    }
}

void gfx_disc(const gfx_surface *s, int cx, int cy, int r, uint16_t c)
{
    for (int dy = -r; dy <= r; dy++) { int dx = isqrt(r * r - dy * dy); span(s, cx - dx, cx + dx + 1, cy + dy, c); }
}

void gfx_ring(const gfx_surface *s, int cx, int cy, int r, int t, uint16_t c)
{
    int ri = r - t;
    for (int dy = -r; dy <= r; dy++) {
        int dx = isqrt(r * r - dy * dy);
        if (ri > 0 && dy > -ri && dy < ri) {
            int di = isqrt(ri * ri - dy * dy);
            span(s, cx - dx, cx - di, cy + dy, c);
            span(s, cx + di + 1, cx + dx + 1, cy + dy, c);
        } else span(s, cx - dx, cx + dx + 1, cy + dy, c);
    }
}

void gfx_line(const gfx_surface *s, int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;   // dy is negative
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        put(s, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_gradient_v(const gfx_surface *s, int y, int h, uint16_t top, uint16_t bottom)
{
    for (int j = 0; j < h; j++) span(s, 0, s->w, y + j, anim_mix555(top, bottom, h > 1 ? j * ANIM_ONE / (h - 1) : 0));
}

void gfx_fade(const gfx_surface *s, uint16_t to, int t)
{
    if (t <= 0) return;
    for (int i = 0; i < s->w * s->h; i++) s->px[i] = anim_mix555(s->px[i], to, t);
}
