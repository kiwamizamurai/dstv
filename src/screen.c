#include "screen.h"
#include <nds.h>

static uint16_t fb[SCR_W * SCR_H];
static const nftr *font;
enum { FALLBACK_ADVANCE = 6 };

void scr_init(const nftr *f)
{
    font = f;
    videoSetModeSub(MODE_5_2D | DISPLAY_BG3_ACTIVE);
    vramSetBankC(VRAM_C_SUB_BG);
    REG_BG3CNT_SUB = BG_BMP16_256x256 | BG_BMP_BASE(0);
    REG_BG3PA_SUB = 1 << 8; REG_BG3PB_SUB = 0; REG_BG3PC_SUB = 0; REG_BG3PD_SUB = 1 << 8; REG_BG3X_SUB = 0; REG_BG3Y_SUB = 0;
}

void scr_fill(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < SCR_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < SCR_W; i++) fb[j * SCR_W + i] = c;
}

typedef struct { uint16_t *px; int w, h; int x0, x1; } surface;   // x0..x1: columns that may be drawn (the clip window)

static int draw_glyph(const surface *sf, int x, int y, uint32_t code, uint16_t c)
{
    int gi = font ? nftr_glyph_index(font, code) : -1;
    const uint8_t *g = gi >= 0 ? nftr_glyph(font, gi) : NULL;
    if (!g) return x + FALLBACK_ADVANCE;
    for (int j = 0; j < font->cell_h; j++)
        for (int i = 0; i < font->cell_w; i++) {
            int bit = j * font->cell_w + i;
            if (!((g[bit >> 3] >> (7 - (bit & 7))) & 1)) continue;
            int X = x + i, Y = y + j;
            if (X >= sf->x0 && X < sf->x1 && Y >= 0 && Y < sf->h) sf->px[Y * sf->w + X] = c;
        }
    return x + nftr_advance(font, gi);
}

static int is_sjis_lead(uint32_t c) { return (c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc); }

static int text_on(const surface *sf, int x, int y, const uint8_t *s, uint16_t c, int max_x)
{
    while (*s && x < max_x) {
        uint32_t code = *s;
        if (is_sjis_lead(code)) { if (!s[1]) break; code = (code << 8) | s[1]; s += 2; } else s++;
        x = draw_glyph(sf, x, y, code, c);
    }
    return x;
}

int scr_text(int x, int y, const uint8_t *s, uint16_t c, int max_x)
{
    surface sf = { fb, SCR_W, SCR_H, 0, SCR_W };
    return text_on(&sf, x, y, s, c, max_x);
}

int scr_text_on(uint16_t *px, int w, int h, int x, int y, const uint8_t *s, uint16_t c)
{
    surface sf = { px, w, h, 0, w };
    return text_on(&sf, x, y, s, c, w);
}

int scr_text_clipped(int x, int y, const uint8_t *s, uint16_t c, int clip_l, int clip_r)
{
    surface sf = { fb, SCR_W, SCR_H, clip_l < 0 ? 0 : clip_l, clip_r > SCR_W ? SCR_W : clip_r };
    return text_on(&sf, x, y, s, c, sf.x1);
}

int scr_text_width(const uint8_t *s)
{
    int x = 0;
    while (*s) {
        uint32_t code = *s;
        if ((code >= 0x81 && code <= 0x9f) || (code >= 0xe0 && code <= 0xfc)) { if (!s[1]) break; code = (code << 8) | s[1]; s += 2; } else s++;
        int gi = font ? nftr_glyph_index(font, code) : -1;
        x += gi >= 0 ? nftr_advance(font, gi) : FALLBACK_ADVANCE;
    }
    return x;
}

int scr_str(int x, int y, const char *s, uint16_t c, int max_x) { return scr_text(x, y, (const uint8_t *)s, c, max_x); }
void scr_flush(void) { dmaCopy(fb, BG_GFX_SUB, sizeof fb); }
const uint16_t *scr_pixels(void) { return fb; }
gfx_surface scr_surface(void) { gfx_surface s = { fb, SCR_W, SCR_H }; return s; }
int scr_text_center(int cx, int y, const uint8_t *s, uint16_t c)
{
    int x = cx - scr_text_width(s) / 2;
    scr_text(x, y, s, c, SCR_W);
    return x;
}
