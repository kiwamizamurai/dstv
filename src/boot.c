#include "boot.h"
#include "anim.h"
#include "gfx.h"
#include "screen.h"
#include "tvcard.h"
#include <nds.h>

#define BG_TOP RGB(1, 2, 6)
#define BG_BOT RGB(3, 5, 12)
#define C_ACCENT RGB(7, 21, 31)
#define C_WHITE RGB(30, 30, 31)
#define C_TVBODY RGB(26, 28, 31)
#define C_DARK RGB(2, 3, 7)
#define C_TRACK RGB(7, 9, 16)

enum { TOP_BOX_X = 72, TOP_BOX_Y = 40, TOP_BOX_W = 112, TOP_BOX_H = 112, ORB_X = 128, ORB_Y = 96, ICON_CX = 128, ICON_TOP = 40,
       BAR_X = 64, BAR_W = 128, BAR_Y = 152, BAR_H = 6, FADE_FRAMES = 16 };

static const unsigned char glyph[4][7] = {   // D S T V, five columns per row (bit 4 = leftmost)
    { 0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e },
    { 0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e },
    { 0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04 },
};

static int t, bar, bar_target;
static unsigned total_ticks;   // timer 2 ticks (32.7 kHz) since boot_start: the animation runs on real time, so slow start-up steps do not stall it
static uint16_t last_ticks;
static unsigned rng = 12345;

static unsigned rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 16; }

static gfx_surface top(void) { gfx_surface s = { (uint16_t *)BG_GFX, SCR_W, SCR_H }; return s; }

// Colour `c` as seen through the current fade-in value (0..256) over the background `bg`.
static uint16_t shade(uint16_t bg, uint16_t c, int a) { return anim_mix555(bg, c, a); }

static void draw_top(void)
{
    gfx_surface s = top();
    gfx_rect(&s, TOP_BOX_X, TOP_BOX_Y, TOP_BOX_W, TOP_BOX_H, BG_TOP);
    int pulse = (sinLerp(t * 700) * 4) >> 12;                              // -4..4
    for (int r = 44; r >= 12; r -= 4) gfx_disc(&s, ORB_X, ORB_Y, r + pulse, anim_mix555(BG_TOP, C_ACCENT, (44 - r) * 3 + 8));   // soft glow
    gfx_disc(&s, ORB_X, ORB_Y, 15 + pulse / 2, C_ACCENT);
    gfx_disc(&s, ORB_X - 4, ORB_Y - 5, 5, anim_mix555(C_ACCENT, C_WHITE, 150));
    gfx_ring(&s, ORB_X, ORB_Y, 27 + pulse, 2, anim_mix555(BG_TOP, C_ACCENT, 200));
    for (int i = 0; i < 3; i++) {                                          // three dots circling the orb
        int a = t * 900 + i * (32768 / 3 * 2);
        gfx_disc(&s, ORB_X + ((cosLerp(a) * 40) >> 12), ORB_Y + ((sinLerp(a) * 40) >> 12), 2 + (i == 0), i == 0 ? C_WHITE : anim_mix555(BG_TOP, C_ACCENT, 230));
    }
}

static void draw_icon(const gfx_surface *s, int a, int dy)
{
    int cx = ICON_CX, y = ICON_TOP + dy;
    uint16_t body = shade(BG_BOT, C_TVBODY, a), edge = shade(BG_BOT, RGB(14, 16, 22), a);
    int wig = (sinLerp(t * 500) * 3) >> 12;                                // antennas sway a little
    gfx_line(s, cx - 8, y + 4, cx - 22 + wig, y - 14, body); gfx_line(s, cx - 9, y + 4, cx - 23 + wig, y - 14, body);
    gfx_line(s, cx + 8, y + 4, cx + 22 - wig, y - 14, body); gfx_line(s, cx + 9, y + 4, cx + 23 - wig, y - 14, body);
    gfx_disc(s, cx - 23 + wig, y - 15, 2, shade(BG_BOT, C_ACCENT, a)); gfx_disc(s, cx + 23 - wig, y - 15, 2, shade(BG_BOT, C_ACCENT, a));
    gfx_round_rect(s, cx - 44, y + 3, 88, 62, 12, body);
    gfx_round_rect(s, cx - 38, y + 9, 64, 50, 8, shade(BG_BOT, C_DARK, a));
    uint16_t lut[32];                                                       // static on the screen, which dies down as start-up progresses
    for (int n = 0; n < 32; n++) { int g = (n * n) >> 5; lut[n] = shade(BG_BOT, RGB(g >> 1, g >> 1, g), a); }
    int calm = bar * 128 / ANIM_ONE;                                        // 0..128: chance (out of 128) that a pixel is dark
    for (int j = 0; j < 50; j++) {
        int dyy = j < 8 ? 8 - j : (j >= 42 ? j - 41 : 0);
        uint16_t *row = s->px + (y + 9 + j) * s->w + cx - 38;
        for (int i = 0; i < 64; i++) {
            int dx = i < 8 ? 8 - i : (i >= 56 ? i - 55 : 0);                // keep the corners round
            if ((dx || dyy) && dx * dx + dyy * dyy > 64) continue;
            unsigned r = rnd();
            row[i] = (int)(r & 127) < calm ? lut[0] : lut[(r >> 7) & 31];
        }
    }
    gfx_disc(s, cx + 35, y + 22, 3, shade(BG_BOT, C_ACCENT, a)); gfx_disc(s, cx + 35, y + 34, 3, shade(BG_BOT, RGB(14, 16, 22), a));   // knobs
    gfx_round_rect(s, cx - 34, y + 65, 12, 4, 2, edge); gfx_round_rect(s, cx + 22, y + 65, 12, 4, 2, edge);
}

static void draw_wordmark(const gfx_surface *s)
{
    enum { SCALE = 3, ADV = 19, Y0 = 118 };
    int x0 = (SCR_W - (4 * ADV - 4)) / 2;
    for (int k = 0; k < 4; k++) {
        int a = anim_ease_out((t - 14 - k * 4) * ANIM_ONE / 16);
        if (a <= 0) continue;
        uint16_t c = shade(BG_BOT, k < 2 ? C_WHITE : C_ACCENT, a);
        int ox = x0 + k * ADV, oy = Y0 + (ANIM_ONE - a) * 14 / ANIM_ONE;
        for (int r = 0; r < 7; r++)
            for (int col = 0; col < 5; col++)
                if (glyph[k][r] & (0x10 >> col)) gfx_rect(s, ox + col * SCALE, oy + r * SCALE, SCALE, SCALE, c);
    }
}

static void draw_bar(const gfx_surface *s)
{
    int a = anim_ease_out((t - 30) * ANIM_ONE / 20);
    if (a <= 0) return;
    gfx_round_rect(s, BAR_X, BAR_Y, BAR_W, BAR_H, 3, shade(BG_BOT, C_TRACK, a));
    int w = bar * BAR_W / ANIM_ONE;
    if (w < 6) return;
    gfx_round_rect(s, BAR_X, BAR_Y, w, BAR_H, 3, shade(BG_BOT, C_ACCENT, a));
    int sh = (t * 3) % (BAR_W + 40) - 20;                                  // a highlight sweeping along the filled part
    if (sh > 0 && sh < w - 3) gfx_round_rect(s, BAR_X + sh, BAR_Y + 1, 10 < w - sh ? 10 : w - sh, 2, 1, anim_mix555(C_ACCENT, C_WHITE, 170));
}

static void draw_bottom(void)
{
    gfx_surface s = scr_surface();
    gfx_gradient_v(&s, 0, SCR_H, BG_TOP, BG_BOT);
    int a = anim_ease_out(t * ANIM_ONE / 22);
    draw_icon(&s, a, (ANIM_ONE - a) * 18 / ANIM_ONE);
    draw_wordmark(&s);
    draw_bar(&s);
}

void boot_start(void)
{
    t = 0; bar = bar_target = 0; total_ticks = 0; last_ticks = TIMER_DATA(2);
    scr_init(NULL);
    tv_video_init();
    gfx_surface s = top();
    gfx_rect(&s, 0, 0, SCR_W, SCR_H, BG_TOP);
    boot_frame();
}

void boot_progress(int percent) { bar_target = percent * ANIM_ONE / 100; }

void boot_frame(void)
{
    uint16_t now = TIMER_DATA(2);
    total_ticks += (uint16_t)(now - last_ticks); last_ticks = now;
    int target_t = (int)(total_ticks / 546u);                              // 60 animation frames per second
    int steps = target_t - t; if (steps < 1) steps = 1; if (steps > 30) steps = 30;
    for (int i = 0; i < steps; i++) bar = anim_approach(bar, bar_target, (bar_target - bar) / 10 > 1 ? (bar_target - bar) / 10 : 1);
    t += steps;
    draw_top();
    draw_bottom();
    scr_flush();
}

void boot_finish(void)
{
    boot_progress(100);
    for (int i = 0; i < 12; i++) { swiWaitForVBlank(); boot_frame(); }
    gfx_surface s = scr_surface();
    for (int i = 1; i <= FADE_FRAMES; i++) {
        swiWaitForVBlank();
        t++;
        draw_bottom();
        gfx_fade(&s, BG_BOT, i * ANIM_ONE / FADE_FRAMES);
        scr_flush();
    }
}
