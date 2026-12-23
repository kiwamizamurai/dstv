#include "view.h"
#include "anim.h"
#include "gfx.h"
#include "romdata.h"
#include "screen.h"
#include <stdio.h>
#include <nds.h>

// Texts are Shift-JIS byte strings because the on-card font is indexed by Shift-JIS codes.
#define SCANNING_TXT "\x83\x60\x83\x83\x83\x93\x83\x6c\x83\x8b\x82\xf0\x92\x54\x82\xb5\x82\xc4\x82\xa2\x82\xdc\x82\xb7"
#define TXT_SCAN "\x91\x96\x8d\xb8"
#define TXT_SORT "\x95\xc0\x91\xd6"
#define TXT_STR "\x93\x64\x94\x67\x8f\x87"
#define TXT_NUM "\x94\xd4\x8d\x86\x8f\x87"
#define TXT_NOINFO "\x94\xd4\x91\x67\x8f\xee\x95\xf1\x82\xf0\x8e\xe6\x93\xbe\x92\x86\x81\x63"
#define TXT_NOLIST "\x58\x82\xc5\x91\x96\x8d\xb8\x82\xb5\x82\xdc\x82\xb7"
#define TXT_HELP "\x83\x77\x83\x8b\x83\x76"
#define TXT_CAPTION "\x8e\x9a\x96\x8b"
#define TXT_GUIDE "\x94\xd4\x91\x67\x95\x5c"

#define C_BG0 RGB(2, 3, 8)
#define C_BG1 RGB(5, 7, 15)
#define C_PANEL RGB(6, 9, 18)
#define C_PANEL2 RGB(9, 13, 25)
#define C_SEL RGB(5, 12, 22)
#define C_ACCENT RGB(7, 21, 31)
#define C_GOOD RGB(8, 28, 15)
#define C_FG RGB(30, 30, 31)
#define C_DIM RGB(15, 18, 24)
#define C_WARM RGB(31, 27, 9)
#define C_DARK RGB(1, 2, 6)

enum { BTN_Y = 166, BTN_H = 22, BTN_W = 58, ROW_X = 4, ROW_W = 244 };
static const int btn_x[VIEW_BTN_COUNT] = { 6, 68, 130, 192 };

// ---- animation state ----
static struct {
    anim_press press[VIEW_BTN_COUNT];
    int held;           // button being touched, or -1
    int caption;        // 0..256, follows the caption setting
    int cursor_y;       // pixel offset of the highlight below the first row, -1 until first drawn
    int fade;           // 0..256 veil over the list (after a channel change)
    int busy;           // frame counter of the spinner
    stats last;         // last statistics, so view_busy never has to read the card
    int tick, marquee;  // frame counter of the scrolling text; marquee = the last drawing had text that does not fit
    unsigned last_cursor, last_watch; int last_idx;   // what the scrolling text belonged to: a change restarts it
} ui = { .held = -1, .cursor_y = -1 };

static char debug_text[64];
void view_debug_text(const char *s) { snprintf(debug_text, sizeof debug_text, "%s", s); }

int view_button_at(int px, int py)
{
    if (py < VIEW_BUTTONS_TOP) return -1;
    return px < VIEW_SCAN_BTN_W ? VIEW_BTN_SCAN : (px < VIEW_SORT_BTN_W ? VIEW_BTN_SORT : (px < VIEW_CAPTION_BTN_W ? VIEW_BTN_CAPTION : VIEW_BTN_HELP));
}
void view_press(int button) { ui.held = button; }
void view_fade_in(void) { ui.fade = 170; }

// Text that does not fit scrolls: it waits, runs left until its end shows, waits again, and starts over.
static void marquee_text(int x, int y, const uint8_t *s, uint16_t c, int avail)
{
    enum { PAUSE = 40 };
    int w = scr_text_width(s);
    if (w <= avail) { scr_text(x, y, s, c, x + avail); return; }
    int over = w - avail, cycle = PAUSE + over + PAUSE, ph = ui.tick % cycle;
    int off = ph < PAUSE ? 0 : (ph < PAUSE + over ? ph - PAUSE : over);
    ui.marquee = 1;
    scr_text_clipped(x - off, y, s, c, x, x + avail);
}

int view_tick(const app *a)
{
    if (a->cursor != ui.last_cursor || a->watching != ui.last_watch || a->now_idx != ui.last_idx) {
        ui.last_cursor = a->cursor; ui.last_watch = a->watching; ui.last_idx = a->now_idx; ui.tick = 0;
    }
    int before = ui.tick + ui.caption + ui.cursor_y + ui.fade + ui.press[0].level + ui.press[1].level + ui.press[2].level;
    for (int i = 0; i < VIEW_BTN_COUNT; i++) anim_press_step(&ui.press[i], ui.held == i);
    ui.caption = anim_approach(ui.caption, a->caption_on ? ANIM_ONE : 0, 40);
    int want = (int)(a->cursor - a->list_off) * VIEW_ROW_H;
    if (ui.cursor_y < 0) ui.cursor_y = want;
    int d = want - ui.cursor_y; if (d < 0) d = -d;
    ui.cursor_y = anim_approach(ui.cursor_y, want, d / 3 > 2 ? d / 3 : 2);
    ui.fade = anim_approach(ui.fade, 0, 14);
    if (ui.marquee) ui.tick++;
    int after = ui.tick + ui.caption + ui.cursor_y + ui.fade + ui.press[0].level + ui.press[1].level + ui.press[2].level;
    return before != after;
}

// ---- shared pieces ----
static int bar_width(unsigned level, int full)
{
    if (level >= 0xa0) return full;
    if (level <= 0x40) return 0;
    return (int)(level - 0x40) * full / 0x60;
}

static const uint8_t *station_for(const app *a, unsigned ch)
{
    unsigned id = (a->have_eit && ch == a->watching) ? a->eit.network_id : 0;
    if (!id && ch < CH_SLOTS) id = a->list.network_id[ch];
    return romdata_station(id, ch);
}

// Name of the broadcaster on `ch`: the cartridge's own table first, otherwise the name the broadcast itself announces.
static const uint8_t *name_for(const app *a, unsigned ch)
{
    const uint8_t *n = station_for(a, ch);
    if (n) return n;
    return (ch < CH_SLOTS && a->list.name[ch][0]) ? a->list.name[ch] : NULL;
}

static void background(const gfx_surface *s) { gfx_gradient_v(s, 0, SCR_H, C_BG0, C_BG1); }

static void signal_icon(const gfx_surface *s, int x, int base_y, unsigned level)
{
    int lit = bar_width(level, 4) + (level > 0x40 && bar_width(level, 4) == 0);
    for (int i = 0; i < 4; i++) gfx_round_rect(s, x + i * 5, base_y - 4 - i * 3, 3, 4 + i * 3, 1, i < lit ? C_GOOD : C_PANEL2);
}

static void header(const gfx_surface *s, const app *a, unsigned level)
{
    char t[16];
    snprintf(t, sizeof t, "ch%02u", a->watching);
    gfx_round_rect(s, 6, 4, 38, 17, 8, C_ACCENT);
    scr_str(11, 7, t, C_DARK, SCR_W);
    const uint8_t *nm = name_for(a, a->watching);
    if (nm) marquee_text(52, 7, nm, C_FG, 124);
    if (a->have_time) { snprintf(t, sizeof t, "%02d:%02d", a->now.hour, a->now.minute); scr_str(180, 7, t, C_DIM, SCR_W); }
    signal_icon(s, 228, 20, level);
}

static int minutes_since_midnight(int h, int m) { return h * 60 + m; }

static void now_card(const gfx_surface *s, const app *a)
{
    char t[24];
    gfx_round_rect(s, 6, VIEW_PROGRAM_TOP, 244, 34, 9, C_PANEL);
    if (!a->have_eit) { scr_text(16, 38, (const uint8_t *)TXT_NOINFO, C_DIM, 244); return; }
    const si_event *c = &a->eit.ev[a->now_idx >= 0 ? a->now_idx : 0];
    marquee_text(16, 31, c->title, C_FG, 226);
    snprintf(t, sizeof t, "%02d:%02d-%02d:%02d", c->start_h, c->start_m, c->end_h, c->end_m);
    scr_str(16, 45, t, C_DIM, 112);
    gfx_round_rect(s, 112, 50, 128, 4, 2, C_PANEL2);
    if (a->have_time && a->now_idx >= 0) {
        int st = minutes_since_midnight(c->start_h, c->start_m), en = minutes_since_midnight(c->end_h, c->end_m);
        int now = minutes_since_midnight(a->now.hour, a->now.minute);
        if (en <= st) en += 1440;
        if (now < st) now += 1440;
        int w = en > st ? (now - st) * 128 / (en - st) : 0;
        if (w > 128) w = 128;
        if (w >= 4) gfx_round_rect(s, 112, 50, w, 4, 2, C_ACCENT);
    }
}

static void list_rows(const gfx_surface *s, const app *a)
{
    char t[24];
    scr_text(8, 65, (const uint8_t *)(a->list.sort == SORT_BY_LEVEL ? TXT_STR : TXT_NUM), C_DIM, 120);
    snprintf(t, sizeof t, "%u/%u", a->list.n ? a->cursor + 1 : 0, a->list.n);
    scr_str(244 - scr_text_width((const uint8_t *)t), 65, t, C_DIM, SCR_W);
    if (!a->list.n) { scr_text(16, 110, (const uint8_t *)TXT_NOLIST, C_FG, SCR_W); return; }
    int hy = VIEW_ROWS_TOP + ui.cursor_y - 1;                              // the highlight glides to the cursor row
    gfx_round_rect(s, ROW_X, hy, ROW_W, VIEW_ROW_H - 1, 5, C_SEL);
    gfx_round_rect(s, ROW_X + 1, hy + 2, 3, VIEW_ROW_H - 5, 1, C_ACCENT);
    for (unsigned i = 0; i < LIST_ROWS; i++) {
        unsigned k = a->list_off + i; if (k >= a->list.n) break;
        const chlist_entry *e = &a->list.e[k];
        int y = VIEW_ROWS_TOP + VIEW_ROW_H * (int)i, playing = e->ch == a->watching;
        uint16_t col = playing ? C_GOOD : C_FG;
        if (playing) gfx_disc(s, 14, y + 5, 3, C_GOOD);
        snprintf(t, sizeof t, "%02u", e->ch); scr_str(22, y, t, col, 46);
        const uint8_t *sn = name_for(a, e->ch);
        if (sn) { if (k == a->cursor) marquee_text(44, y, sn, col, 170); else scr_text(44, y, sn, col, 214); }
        int lit = bar_width(e->level, 3) + (e->level > 0x40 && bar_width(e->level, 3) == 0);
        for (int b = 0; b < 3; b++) gfx_rect(s, 226 + b * 5, y + 9 - b * 2 - 2, 3, 3 + b * 2, b < lit ? col : C_PANEL2);
    }
    if (a->list.n > LIST_ROWS) {                                           // scroll bar
        int track = LIST_ROWS * VIEW_ROW_H, th = track * LIST_ROWS / (int)a->list.n; if (th < 6) th = 6;
        int ty = (track - th) * (int)a->list_off / (int)(a->list.n - LIST_ROWS);
        gfx_round_rect(s, 252, VIEW_ROWS_TOP, 3, track, 1, C_PANEL);
        gfx_round_rect(s, 252, VIEW_ROWS_TOP + ty, 3, th, 1, C_DIM);
    }
}

static void button(const gfx_surface *s, int i, const uint8_t *label, int on)
{
    int lv = ui.press[i].level, x = btn_x[i], y = BTN_Y + (lv > 128);
    uint16_t base = anim_mix555(C_PANEL2, C_GOOD, i == VIEW_BTN_CAPTION ? ui.caption : 0);
    uint16_t fill = anim_mix555(base, C_ACCENT, lv * 3 / 4);
    if (lv < 128) gfx_round_rect(s, x, BTN_Y + 2, BTN_W, BTN_H, 8, C_DARK);   // a soft drop shadow that disappears when pressed
    gfx_round_rect(s, x, y, BTN_W, BTN_H, 8, fill);
    uint16_t tc = anim_mix555(C_FG, C_DARK, i == VIEW_BTN_CAPTION ? ui.caption : 0);
    if (lv > 128) tc = C_DARK;
    scr_text_center(x + BTN_W / 2, y + 6, label, tc);
    (void)on;
}

static void draw_list(const gfx_surface *s, const app *a, const stats *st)
{
    ui.marquee = 0;
    background(s);
    header(s, a, st->signal);
    now_card(s, a);
    list_rows(s, a);
    button(s, VIEW_BTN_SCAN, (const uint8_t *)TXT_SCAN, 0);
    button(s, VIEW_BTN_SORT, (const uint8_t *)TXT_SORT, 0);
    button(s, VIEW_BTN_CAPTION, (const uint8_t *)TXT_CAPTION, a->caption_on);
    button(s, VIEW_BTN_HELP, (const uint8_t *)TXT_HELP, 0);
#ifdef DSTV_DEBUG
    { char t[16]; snprintf(t, sizeof t, "f%u", st->frames); scr_str(110, 65, t, C_DIM, SCR_W); }
#endif
    if (debug_text[0]) scr_str(2, 154, debug_text, C_WARM, SCR_W);
}

void view_list(const app *a, const stats *st)
{
    gfx_surface s = scr_surface();
    ui.last = *st;
    draw_list(&s, a, st);
    if (ui.fade) gfx_fade(&s, C_BG0, ui.fade);
    scr_flush();
}

void view_busy(const app *a)
{
    gfx_surface s = scr_surface();
    draw_list(&s, a, &ui.last);
    gfx_fade(&s, C_BG0, 150);
    ui.busy++;
    int head = (ui.busy / 2) % 8;
    for (int i = 0; i < 8; i++) {                                           // 8 dots, 45 degrees apart; the bright one runs round
        int ang = i * 4096, age = (head - i + 8) % 8;                      // libnds angles: 32768 = a full turn
        gfx_disc(&s, 128 + ((cosLerp(ang) * 16) >> 12), 108 + ((sinLerp(ang) * 16) >> 12), 3, anim_mix555(C_PANEL2, C_ACCENT, (8 - age) * 32));
    }
    scr_flush();
}

void view_guide(const app *a)
{
    ui.marquee = 0;
    char t[16];
    gfx_surface s = scr_surface();
    background(&s);
    header(&s, a, ui.last.signal);
    gfx_round_rect(&s, 6, 26, 244, 14, 6, C_PANEL);
    scr_text_center(128, 27, (const uint8_t *)TXT_GUIDE, C_WARM);
    if (!a->have_eit) scr_text(16, 70, (const uint8_t *)TXT_NOINFO, C_DIM, SCR_W);
    int first = a->now_idx > 1 ? a->now_idx - 1 : 0;
    for (int i = 0; i < 10 && first + i < a->eit.n && a->have_eit; i++) {
        const si_event *v = &a->eit.ev[first + i];
        int y = 44 + 14 * i, onair = first + i == a->now_idx;
        if (onair) { gfx_round_rect(&s, ROW_X, y - 1, ROW_W, 13, 5, C_SEL); gfx_round_rect(&s, ROW_X + 1, y + 1, 3, 9, 1, C_ACCENT); }
        snprintf(t, sizeof t, "%02d:%02d", v->start_h, v->start_m); scr_str(12, y, t, onair ? C_GOOD : C_DIM, 48);
        marquee_text(52, y, v->title, onair ? C_GOOD : C_FG, 196);
    }
    scr_flush();
}

static const char *const help_lines[] = {
    "\x8f\x5c\x8e\x9a\x83\x4c\x81\x5b\x8f\xe3\x89\xba\x81\x40\x81\x40\x8b\xc7\x82\xf0\x91\x49\x82\xd4",
    "\x82\x60\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x91\x49\x82\xf1\x82\xbe\x8b\xc7\x82\xf0\x8c\xa9\x82\xe9",
    "\x8d\xb6\x89\x45\x81\x45\x82\x6b\x81\x40\x82\x71\x81\x40\x81\x40\x91\x4f\x8c\xe3\x82\xcc\x8b\xc7\x82\xd6",
    "\x82\x77\x81\x40\x91\x96\x8d\xb8\x81\x40\x81\x40\x82\x78\x81\x40\x95\xc0\x82\xd7\x91\xd6\x82\xa6",
    "\x82\x61\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x8e\x9a\x96\x8b\x82\xcc\x93\xfc\x90\xd8",
    "\x82\x72\x82\x73\x82\x60\x82\x71\x82\x73\x81\x40\x81\x40\x81\x40\x94\xd4\x91\x67\x95\x5c",
    "\x82\x72\x82\x64\x82\x6b\x82\x64\x82\x62\x82\x73\x81\x40\x81\x40\x8f\x49\x97\xb9",
    "\x94\xd4\x91\x67\x96\xbc\x82\xc9\x83\x5e\x83\x62\x83\x60\x81\x40\x94\xd4\x91\x67\x95\x5c",
    "\x89\xe6\x96\xca\x82\xc9\x83\x5e\x83\x62\x83\x60\x82\xc5\x95\xc2\x82\xb6\x82\xe9",
};

void view_help(const char *address)
{
    gfx_surface s = scr_surface();
    background(&s);
    gfx_round_rect(&s, 6, 8, 244, 16, 7, C_PANEL);
    scr_text_center(128, 10, (const uint8_t *)TXT_HELP, C_WARM);
    for (unsigned i = 0; i < sizeof help_lines / sizeof *help_lines; i++) {
        int y = 32 + 16 * (int)i;
        if (i + 1 < sizeof help_lines / sizeof *help_lines) gfx_round_rect(&s, 6, y - 2, 244, 15, 5, C_PANEL);
        scr_text(12, y, (const uint8_t *)help_lines[i], i + 1 == sizeof help_lines / sizeof *help_lines ? C_DIM : C_FG, 250);
    }
    if (address && address[0]) { char u[40]; snprintf(u, sizeof u, "http://%s/", address); scr_str(12, 180, u, C_ACCENT, SCR_W); }
    scr_flush();
}

void view_scan(unsigned ch, unsigned found)
{
    char t[40];
    gfx_surface s = scr_surface();
    background(&s);
    gfx_round_rect(&s, 10, 62, 236, 64, 12, C_PANEL);
    scr_text_center(128, 72, (const uint8_t *)SCANNING_TXT, C_WARM);
    snprintf(t, sizeof t, "ch%02u / %u     %u", ch, CH_MAX, found);
    scr_text_center(128, 90, (const uint8_t *)t, C_FG);
    int full = 204, w = (int)((ch - (CH_MIN - 1)) * full / (CH_MAX - CH_MIN + 1));
    gfx_round_rect(&s, 26, 108, full, 6, 3, C_PANEL2);
    if (w >= 6) gfx_round_rect(&s, 26, 108, w, 6, 3, C_ACCENT);
    scr_flush();
}

void view_caption_overlay(uint16_t *frame, const cc_screen *cc)
{
    enum { LINE_H = 14, BAND_PAD = 3 };
    if (!cc->n) return;
    int top = SCR_H - (int)cc->n * LINE_H - BAND_PAD * 2;
    for (int i = top * SCR_W; i < SCR_W * SCR_H; i++) frame[i] = (uint16_t)(0x8000 | ((frame[i] >> 2) & 0x1ce7));   // a quarter of the brightness
    for (unsigned k = 0; k < cc->n; k++) {
        int x = (SCR_W - scr_text_width(cc->line[k])) / 2, y = top + BAND_PAD + (int)k * LINE_H;
        if (x < 0) x = 0;
        scr_text_on(frame, SCR_W, SCR_H, x + 1, y + 1, cc->line[k], RGB(0, 0, 0));
        scr_text_on(frame, SCR_W, SCR_H, x, y, cc->line[k], RGB(31, 31, 31));
    }
}
