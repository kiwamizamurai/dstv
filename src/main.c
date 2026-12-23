// dstv: standalone viewer for the Nintendo "DS TV" one-seg tuner cartridge (NTR-016) on a modded DSi.
// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE.md). Not affiliated with or endorsed by Nintendo.
//
// Structure: tvcard.c (hardware) <- main.c (controller: state changes, input) -> view.c (drawing) -> screen.c (bitmap text).
// Hardware-independent logic lives in arib.c, si.c, nftr.c, stations.c and chlist.c, which have host-side tests in ../tests.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <nds.h>
#include <fat.h>
#include "app.h"
#include "boot.h"
#include "cc.h"
#include "romdata.h"
#include "screen.h"
#include "sfx.h"
#ifdef DSTV_WEB
#include "web.h"
#endif
#include "tvcard.h"
#include "view.h"

#include "dbg.h"

enum {
    CFG_MAX = 4096,
    MIN_LEVEL = 0x70,            // below this the RF level is noise
    SCAN_SETTLE_MS = 600, TUNE_SETTLE_MS = 800, CHIP_SETTLE_MS = 3000,
    SI_LEARN_TRIES = 6, SI_RETRY_MS = 700, GUIDE_TRIES = 8,
    WARMUP_FRAMES = 40,
    SI_REFRESH_LOOPS = 150, SI_FIRST_LOOPS = 90, SI_AFTER_TUNE_LOOPS = 120,
    SI_FETCH_BUF = 6144
};
#define CFG_PATH "sd:/dstv.cfg"

static app A;
static unsigned frames_shown;
static cc_screen cc_view;      // caption lines currently on screen (see the caption section below)

// ---------- cache of the channel list on the SD card ----------
static void cfg_save(const app *a)
{
    static char text[CFG_MAX];
    size_t n = chlist_serialize(&a->list, text, sizeof text);
    FILE *f = fopen(CFG_PATH, "w");
    if (!f) return;
    fwrite(text, 1, n, f);
    fclose(f);
}

static int cfg_load(app *a)
{
    static char text[CFG_MAX];
    FILE *f = fopen(CFG_PATH, "r");
    if (!f) return 0;
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    return chlist_parse(&a->list, text);
}

// ---------- list cursor ----------
static void scroll_to_cursor(app *a)
{
    if (a->cursor < a->list_off) a->list_off = a->cursor;
    else if (a->cursor >= a->list_off + LIST_ROWS) a->list_off = a->cursor - LIST_ROWS + 1;
}
static void cursor_to_watching(app *a)
{
    int i = chlist_find(&a->list, a->watching);
    if (i >= 0) a->cursor = (unsigned)i;
    scroll_to_cursor(a);
}
static void resort(app *a)
{
    chlist_sort(&a->list);
    a->list_off = 0; a->cursor = 0;
    cursor_to_watching(a);
}

// ---------- broadcast service information ----------
static void reset_si(app *a) { a->have_time = a->have_eit = 0; a->eit.n = 0; a->now_idx = -1; }

// Fetches TOT, EIT (and the NIT while the network name is unknown) for the tuned channel.
// Returns a bitmask: 1 = time received, 2 = program tables received, 4 = network name received.
static int si_update(app *a)
{
    static unsigned char buf[SI_FETCH_BUF];
    int got = 0;
    int n = tv_si_fetch(0x20, buf, sizeof buf);
    dsidbg_log("si tot n=%d", n);
    si_time t;
    if (n > 0 && si_parse_tot(buf, (size_t)n, &t) == 0) { a->now = t; a->have_time = 1; got |= 1; }
    n = tv_si_fetch(0x40, buf, sizeof buf);
    dsidbg_log("si eit n=%d", n);
    si_eit e;
    if (n > 0 && si_parse_eit(buf, (size_t)n, &e) == 0) {
        a->eit = e; a->have_eit = 1; got |= 2;
        if (a->tuned < CH_SLOTS) a->list.network_id[a->tuned] = e.network_id;
    }
    if (a->tuned < CH_SLOTS && !a->list.name[a->tuned][0]) {   // network name from the NIT (type 0x04, which the original application requests too)
        n = tv_si_fetch(0x04, buf, sizeof buf);
        si_nit nit;
        if (n > 0 && si_parse_nit(buf, (size_t)n, &nit) == 0 && nit.name[0]) {
            memcpy(a->list.name[a->tuned], nit.name, CH_NAME_LEN);
            a->list.name[a->tuned][CH_NAME_LEN - 1] = 0;
            if (!a->list.network_id[a->tuned]) a->list.network_id[a->tuned] = nit.network_id;
            got |= 4;
#ifdef DSTV_DEBUG
            { char hx[80]; int o = 0; for (const unsigned char *s = nit.name; *s && o < 70; s++) o += snprintf(hx + o, sizeof hx - o, "%02x", *s); dsidbg_log("nit ch=%u id=%04x name=%s", a->tuned, nit.network_id, hx); }
#endif
        }
    }
    a->now_idx = (a->have_eit && a->have_time) ? si_now_index(&a->eit, a->now.hour, a->now.minute) : -1;
    return got;
}

// The audio interrupt must stay off the card while we run a mailbox transaction.
static int si_update_exclusive(app *a)
{
    tv_hold_audio(1);
    int got = si_update(a);
    tv_hold_audio(0);
    return got;
}

// ---------- tuning and scanning ----------
// While the tuner settles the list stays on screen, dimmed, with a spinner (drawn once per frame from tv_delay_ms).
static const app *busy_app;
static void busy_hook(void) { view_busy(busy_app); }

static void change_channel(app *a, unsigned ch)
{
    keepalive();
    busy_app = a; tv_set_idle_hook(busy_hook);
    tv_audio_enable(0); tv_audio_stop();
    a->watching = a->tuned = ch; a->list.last_ch = ch;
    cc_clear(&cc_view);
    reset_si(a);
    tv_tune(ch); tv_delay_ms(TUNE_SETTLE_MS); tv_av_setup();
    for (int i = 0; i < WARMUP_FRAMES; i++) tv_video_frame(0);
    tv_audio_init();
    tv_audio_enable(1);
    tv_set_idle_hook(NULL);
    view_fade_in();
}

// After a retune: wait for the broadcast's own time/tables. Returns 1 if the channel delivers a stream.
static int learn_network(app *a)
{
    tv_si_enable();
    int got = 0;
    for (int tries = 0; tries < SI_LEARN_TRIES && !a->list.network_id[a->tuned]; tries++) {
        tv_delay_ms(SI_RETRY_MS); keepalive();
        reset_si(a);
        got |= si_update(a);
    }
    return (got & 1) || a->list.network_id[a->tuned];
}

static void scan_all(app *a)
{
    a->list.n = 0;
    for (unsigned ch = CH_MIN; ch <= CH_MAX; ch++) {
        tv_tune(ch); a->tuned = ch;
        tv_delay_ms(SCAN_SETTLE_MS); keepalive();
        unsigned level = tv_strength();
        if (level >= MIN_LEVEL && chlist_add(&a->list, ch, level) == 0 && !a->list.network_id[ch]) {
            if (!learn_network(a)) chlist_remove_last(&a->list);   // strong RF but no time/tables: no stream is locked, leave it out
        }
        view_scan(ch, a->list.n);
    }
    resort(a);
    cfg_save(a);
}

static void rescan(app *a)
{
    unsigned keep = a->watching;
    tv_audio_enable(0); tv_audio_stop();
    scan_all(a);
    change_channel(a, keep);   // the scan left the tuner on another channel
    cursor_to_watching(a);
}

// START: the guide comes from the tuned channel, so tune to the cursor's channel first when it differs.
static void open_guide(app *a)
{
    if (a->list.n && a->list.e[a->cursor].ch != a->watching) {
        change_channel(a, a->list.e[a->cursor].ch);
        cfg_save(a);
        frames_shown = 0;
        for (int tries = 0; tries < GUIDE_TRIES && !a->have_eit; tries++) {
            tv_delay_ms(TUNE_SETTLE_MS); keepalive();
            si_update_exclusive(a);
        }
    }
    a->guide = 1;
}

// ---------- broadcast captions (the tuner's periodic data channel) ----------
enum { CC_POLL_LOOPS = 5, CC_HIDE_SECONDS = 12 };
static time_t cc_last_text;

static void cc_overlay(uint16_t *frame) { view_caption_overlay(frame, &cc_view); }

static void caption_set(app *a, int on)
{
    a->caption_on = on;
    cc_clear(&cc_view);
    tv_set_overlay(on ? cc_overlay : NULL);
}

// One poll of the data channel. The chip answers with an empty message while no caption is being sent.
static void caption_poll(void)
{
    static unsigned char reply[1024];
    tv_hold_audio(1); int n = tv_cc_fetch(reply, sizeof reply); tv_hold_audio(0);
    if (n <= 0) return;
#ifdef DSTV_DEBUG
    if (n > 30) {   // debug build: save raw caption replies to the SD card
        static unsigned saved;
        FILE *f = saved < 400 ? fopen("sd:/cc_raw.bin", saved ? "ab" : "wb") : NULL;
        if (f) { unsigned char h2[2] = { (unsigned char)(n >> 8), (unsigned char)n }; fwrite(h2, 1, 2, f); fwrite(reply, 1, (size_t)n, f); fclose(f); saved++; }
    }
#endif
    cc_msg msg;
    int pr = cc_parse(reply, (size_t)n, &msg);
#ifdef DSTV_DEBUG
    dsidbg_log("cc n=%d parse=%d stmt=%d tl=%u", n, pr, msg.is_statement, (unsigned)msg.text_len);
#endif
    if (pr != CC_OK || !msg.is_statement || !msg.text) return;
    cc_apply(&cc_view, msg.text, msg.text_len);
    cc_last_text = time(NULL);
#ifdef DSTV_DEBUG
    dsidbg_log("cc lines=%u first_len=%u", cc_view.n, cc_view.n ? cc_view.len[0] : 0);
#endif
}

// ---------- input ----------
typedef struct { unsigned tune; int redraw, quit, rescan; } action;

static void move_cursor(app *a, int delta)
{
    if (delta > 0 && a->cursor + 1 < a->list.n) a->cursor++;
    else if (delta < 0 && a->cursor) a->cursor--;
    scroll_to_cursor(a);
}

static void toggle_sort(app *a)
{
    a->list.sort = a->list.sort == SORT_BY_LEVEL ? SORT_BY_CHANNEL : SORT_BY_LEVEL;
    resort(a);
    cfg_save(a);
}

static void zap(app *a, action *act, int forward)
{
    int ch = chlist_step(&a->list, a->watching, forward);
    if (ch < 0) ch = forward ? (a->watching < CH_MAX ? (int)a->watching + 1 : CH_MIN) : (a->watching > CH_MIN ? (int)a->watching - 1 : CH_MAX);
    act->tune = (unsigned)ch;
    int i = chlist_find(&a->list, (unsigned)ch);
    if (i >= 0) { a->cursor = (unsigned)i; scroll_to_cursor(a); }
}

static void handle_touch(app *a, action *act, int px, int py)
{
    dsidbg_log("touch px=%d py=%d n=%u watching=%u", px, py, a->list.n, a->watching);
    act->redraw = 1;
    if (a->guide) { sfx_play(SFX_BACK); a->guide = 0; return; }
    if (py >= VIEW_PROGRAM_TOP && py < VIEW_LIST_HEADER_TOP) { sfx_play(SFX_TAP); open_guide(a); return; }
    if (py >= VIEW_BUTTONS_TOP) {
        sfx_play(SFX_TAP);
        switch (view_button_at(px, py)) {
        case VIEW_BTN_SCAN: act->rescan = 1; break;
        case VIEW_BTN_SORT: toggle_sort(a); break;
        case VIEW_BTN_CAPTION: caption_set(a, !a->caption_on); break;
        case VIEW_BTN_HELP: a->help = 1; break;
        }
        return;
    }
    if (py >= VIEW_ROWS_TOP) {
        unsigned idx = a->list_off + (unsigned)(py - VIEW_ROWS_TOP) / VIEW_ROW_H;
        if (idx < a->list.n) { a->cursor = idx; act->tune = a->list.e[idx].ch; sfx_play(SFX_OK); }
    }
}

static void handle_keys(app *a, action *act, unsigned keys)
{
    if (a->help && keys) { sfx_play(SFX_BACK); a->help = 0; act->redraw = 1; return; }   // any key or touch closes the help
    if (keys & KEY_SELECT) act->quit = 1;
    if (keys & KEY_START) { sfx_play(a->guide ? SFX_BACK : SFX_TAP); if (a->guide) a->guide = 0; else open_guide(a); act->redraw = 1; }
    if (keys & KEY_B) { if (a->guide) { sfx_play(SFX_BACK); a->guide = 0; } else { sfx_play(SFX_TAP); caption_set(a, !a->caption_on); } act->redraw = 1; }
    if (keys & KEY_X) { sfx_play(SFX_TAP); a->guide = 0; act->rescan = 1; act->redraw = 1; }
    if (keys & KEY_Y) { sfx_play(SFX_TAP); toggle_sort(a); act->redraw = 1; }
    if (keys & KEY_DOWN) { sfx_play(SFX_TAP); move_cursor(a, 1); act->redraw = 1; }
    if (keys & KEY_UP) { sfx_play(SFX_TAP); move_cursor(a, -1); act->redraw = 1; }
    if ((keys & KEY_A) && a->list.n) { sfx_play(SFX_OK); act->tune = a->list.e[a->cursor].ch; }
    if (keys & (KEY_LEFT | KEY_RIGHT | KEY_L | KEY_R)) { sfx_play(SFX_OK); zap(a, act, (keys & (KEY_RIGHT | KEY_R)) != 0); }
    if (keys & KEY_TOUCH) { touchPosition t; touchRead(&t); handle_touch(a, act, t.px, t.py); }
}

#ifdef DSTV_WEB
static const char *web_ip(void) { return web_address(); }
#else
static const char *web_ip(void) { return ""; }
#endif

static void redraw(const app *a)
{
    if (a->help) { view_help(web_ip()); return; }
    if (a->guide) { view_guide(a); return; }
    stats s = { tv_strength(), frames_shown, tv_audio_chunks(), tv_audio_missed() };
    view_list(a, &s);
}

#ifdef DSTV_DEBUG
static int shot_hook(int screen, uint16_t *pixels)
{
    if (screen != DSIDBG_SCREEN_BOTTOM) { memcpy(pixels, BG_GFX, SCR_W * SCR_H * sizeof(uint16_t)); return 0; }   // top screen: the video bitmap
    memcpy(pixels, scr_pixels(), SCR_W * SCR_H * sizeof(uint16_t));
    return 0;
}
#endif

static void halt(const char *what, int code)
{
    consoleDemoInit();   // the start-up animation owns the screens; bring the text console back to show the error
    printf("%s (%d)\n", what, code);
    for (;;) swiWaitForVBlank();
}

int main(int argc, char **argv)
{
    consoleDemoInit();
    if (!fatInitDefault()) printf("no SD card access: the channel list will not be cached\n");
#ifdef DSTV_DEBUG
    { dsidbg_config cfg; dsidbg_config_defaults(&cfg); cfg.app_name = "dstv"; cfg.build_id = "dbg"; cfg.capture_bank = 3; cfg.flags = 0; cfg.screenshot = shot_hook; dsidbg_init(&cfg); }
#endif
    soundEnable();
    timerStart(2, ClockDivider_1024, 0, NULL);   // free-running clock used to detect missed audio chunks
    // The audio interrupt does nothing until tv_audio_enable(1): it must not touch the card during cardInit().
    timerStart(0, ClockDivider_1024, TIMER_FREQ_1024(250), tv_audio_irq);   // not timer 3: the debug build's wifi stack owns that one
    boot_start();
    tv_set_idle_hook(boot_frame);
    boot_progress(8);

    chlist_init(&A.list);
    A.now_idx = -1;
    char reply[160];
    int r = tv_card_init();
    if (r == TV_ERR_STAGE1) halt("This DS TV cartridge version is not supported", 0);
    if (r != 0) halt("cardInit failed. Insert the DS TV card", r);
    boot_progress(20);
    if (tv_up(reply, sizeof reply) != 0) halt("chip boot failed", 0);
    boot_progress(55);
    int loaded = romdata_load();
    sfx_init();
    boot_progress(65);
    cfg_load(&A);
    A.watching = A.tuned = A.list.last_ch;
    tv_start(A.watching, reply, sizeof reply);
    boot_progress(80);
    tv_delay_ms(CHIP_SETTLE_MS);
    tv_av_setup();
    boot_progress(92);
    for (int i = 0; i < WARMUP_FRAMES; i++) { tv_video_frame(0); if ((i & 7) == 7) boot_frame(); }   // the chip wants its frames read back to back: draw only now and then
    tv_audio_init();
    tv_audio_enable(1);
    sfx_play(SFX_BOOT);
    boot_finish();
    tv_set_idle_hook(NULL);
    scr_init(romdata_font());
    dsidbg_log("romdata=%d", loaded);
    (void)loaded;

    unsigned loops = 0, si_next = SI_FIRST_LOOPS;
    if (!A.list.n) rescan(&A);   // first run: build the list automatically
    cursor_to_watching(&A);
#ifdef DSTV_DEBUG
#ifndef DSTV_NOCC
    caption_set(&A, 1);   // captions on from the start so the display can be checked remotely
#endif
#endif
#ifdef DSTV_AUDDUMP
    { char nm[40]; snprintf(nm, sizeof nm, "sd:/aud_0_ch%u.bin", A.watching); tv_audio_dump_start(nm); }
#endif
#ifdef DSTV_WEB
    web_start();
#endif
    redraw(&A);
    for (;;) {
        keepalive();
        scanKeys();
        action act = { 0, 0, 0, 0 };
        if (!A.guide && (keysHeld() & KEY_TOUCH)) { touchPosition t; touchRead(&t); view_press(view_button_at(t.px, t.py)); }   // pressed look while the stylus is down
        else view_press(-1);
        handle_keys(&A, &act, keysDown());
#ifdef DSTV_WEB   // opt-in: the web remote is not part of the normal build
        { web_cmd wc;   // requests from the web remote act like the same touch/keys would
          if (web_poll(&A, &cc_view, &wc)) {
              if (wc.kind == WEB_TUNE && chlist_find(&A.list, wc.arg) >= 0) { act.tune = wc.arg; A.cursor = (unsigned)chlist_find(&A.list, wc.arg); }
              else if (wc.kind == WEB_CAPTION) { caption_set(&A, (int)wc.arg); act.redraw = 1; }
              else if (wc.kind == WEB_SCAN) act.rescan = 1;
          } }
#endif
#ifdef DSTV_AUTOZAP   // debug build: step to the next channel every ~20 s (stress test)
        if (loops > 0 && (loops % 700) == 0 && A.list.n) { int i = chlist_find(&A.list, A.watching); act.tune = A.list.e[(i + 1) % (int)A.list.n].ch; dsidbg_log("autozap -> %u", act.tune); }
#endif
        if (act.quit) break;
        if (act.rescan) { rescan(&A); frames_shown = 0; }
        if (act.tune && act.tune != A.watching) {
            change_channel(&A, act.tune); cfg_save(&A);
            frames_shown = 0; si_next = loops + SI_AFTER_TUNE_LOOPS; act.redraw = 1;
        }
        if (tv_video_frame(1)) frames_shown++;
        tv_audio_start_if_requested();
        loops++;
        if (A.caption_on) {
            if ((loops % CC_POLL_LOOPS) == 0) caption_poll();
            if (cc_view.n && time(NULL) - cc_last_text > CC_HIDE_SECONDS) cc_clear(&cc_view);   // do not leave a stale caption on screen
        }
        if (view_tick(&A)) act.redraw = 1;
#ifdef DSTV_AUDDUMP
        if (tv_audio_dump_flush()) {   // three channels in a row: the current one and the next two in the list
            static int stage = 1;
            if (stage < 3 && A.list.n) {
                int i = chlist_find(&A.list, A.watching); i = (i + 1) % (int)A.list.n;
                change_channel(&A, A.list.e[i].ch); frames_shown = 0;
                char nm[40]; snprintf(nm, sizeof nm, "sd:/aud_%d_ch%u.bin", stage, A.watching); tv_audio_dump_start(nm); stage++;
            }
        }
#endif
#if defined(DSTV_DEBUG) || defined(DSTV_AUDSTAT)
        if ((loops % 200) == 0) { char ab[160]; tv_audio_debug(ab, sizeof ab); view_debug_text(ab); dsidbg_log("aud chunks=%u missed=%u loops=%u %s", tv_audio_chunks(), tv_audio_missed(), loops, ab); }
#endif
#ifdef DSTV_NOSI
        si_next = ~0u;   // debug option: skip the service-information refresh
#endif
        if (loops >= si_next) { si_update_exclusive(&A); si_next = loops + SI_REFRESH_LOOPS; act.redraw = 1; }
        if (act.redraw || (loops % 40) == 0) redraw(&A);
    }
    tv_audio_stop();
    return 0;
}
