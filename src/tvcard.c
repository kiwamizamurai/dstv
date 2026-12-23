// Hardware layer: slot-1 card access, TV chip boot and mailbox, video frames, audio. Nothing here knows about the UI.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <nds.h>
#include <nds/card.h>
#include "read_card.h"
#include "plc.h"
#include "tvcard.h"
#include <fat.h>
#include "dbg.h"

extern u32 probeGetPortFlags(void);
extern void probeSetPortFlags(u32);
extern u32 *probeHeaderData(void);
extern bool probeNormalChip(void);

static sNDSHeaderExt hdr;
static int tv_load_stage1(void);
int tv_card_init(void)
{
    int r = cardInit(&hdr);
    if (r != 0) return r;
    return tv_load_stage1() ? TV_ERR_STAGE1 : 0;
}
static void raw_block(u32 addr, u8 *dst)
{
    cardParamCommand(CARD_CMD_DATA_READ, addr, probeGetPortFlags() | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
                     (void *)dst, 0x200 / sizeof(u32));
}
static void card_xfer(u32 flags, u32 *dst, u32 len, const u8 *wire)
{
    u8 cmd[8] __attribute__((aligned(4)));
    for (int i = 0; i < 8; i++) cmd[7 - i] = wire[i];
    int old = enterCriticalSection();   // audio is serviced from a timer IRQ: keep each card command atomic
    cardPolledTransfer(flags, dst, len, cmd);
    leaveCriticalSection(old);
}

// DS-TV custom commands, as found in the app's ARM9 code (read-only helpers only: no C5 writes here)
static u32 tv_read32(u32 addr, u8 target)
{
    u8 cmd[8] __attribute__((aligned(4))) = { 0xC1, target, addr >> 24, addr >> 16, addr >> 8, addr, 0xFF, 0xFF };
    u32 out = 0;
    card_xfer(0xA7406000u, &out, 4, cmd);
    return out;
}
static u32 tv_read32f(u32 flags, u32 addr, u8 target)
{
    u8 cmd[8] __attribute__((aligned(4))) = { 0xC1, target, addr >> 24, addr >> 16, addr >> 8, addr, 0xFF, 0xFF };
    u32 out = 0;
    card_xfer(flags, &out, 4, cmd);
    return out;
}
static void tv_write16(u32 addr, u16 val, u8 target)
{
    u8 cmd[8] __attribute__((aligned(4))) = { 0xC5, target, addr >> 24, addr >> 16, addr >> 8, addr, val >> 8, val };
    card_xfer(0xA0406000u, NULL, 0, cmd);
}
static void tv_bulk(u32 addr, u8 *dst)
{
    u8 cmd[8] __attribute__((aligned(4))) = { 0xC3, 0x00, addr >> 24, addr >> 16, addr >> 8, addr, 0x02, 0x00 };
    card_xfer(0xA1406000u, (u32 *)dst, 0x200, cmd);
}


// register helpers as the app uses them: the 32-bit word read back is byte-reversed
static u32 tv_r(u32 addr, u8 t) { u32 r = tv_read32f(0xA7406000u, addr, t); return __builtin_bswap32(r); }

// step 1-2 of the app's chip boot (0x2020bec): set up, then "pump" until the chip answers 6
static int tv_boot1(char *reply, size_t cap)
{
    tv_write16(0x60100, 1, 0); tv_write16(0x6000a, 0xc, 0); tv_write16(0x60002, 0xc, 0); tv_write16(0x60100, 0, 0);
    dsidbg_log("boot1: setup done; st60000=%08lx st60006=%08lx", (unsigned long)tv_r(0x60000, 0), (unsigned long)tv_r(0x60006, 0));
    for (int round = 0; round < 12; round++) {
        tv_write16(0x60002, 0x80, 0);
        int n = 0; u32 st = 0;
        for (; n < 20000; n++) { st = tv_r(0x60000, 0); if ((st & 0x7f) >= 1) break; }
        u32 d = tv_r(0x60006, 0);
        dsidbg_log("pump %d: wait=%d st=%08lx data=%08lx", round, n, (unsigned long)st, (unsigned long)d);
        if ((d & 0xff) == 6) { snprintf(reply, cap, "ack 6 at round %d", round); return 0; }
    }
    snprintf(reply, cap, "no ack");
    return -1;
}


static void (*idle_hook)(void);
void tv_set_idle_hook(void (*fn)(void)) { idle_hook = fn; }
// Waits `ms` of real time (timer 2 runs free at 32.7 kHz), one frame at a time, so a slow idle hook cannot stretch the wait.
void tv_delay_ms(int ms)
{
    u32 need = (u32)ms * 32728u / 1000u, got = 0;
    u16 last = TIMER_DATA(2);
    do {
        swiWaitForVBlank();
        keepalive();
        if (idle_hook) idle_hook();
        u16 now = TIMER_DATA(2);
        got += (u16)(now - last); last = now;
    } while (got < need);
}
static int tv_wait_count(void) { u32 st = 0; for (int n = 0; n < 20000; n++) { st = tv_r(0x60000, 0); if ((st & 0x7f) >= 1) return n; } return -1; }
static u32 tv_wait_ack(const char *tag)
{
    u32 d = 0;
    for (int n = 0; n < 2000; n++) { d = tv_r(0x60006, 0); if ((d & 0xff) == 6) { dsidbg_log("%s: ack after %d polls", tag, n); return d; } }
    dsidbg_log("%s: NO ACK, last=%08lx", tag, (unsigned long)d);
    return d;
}
// The 1604-byte stage-1 loader that the chip needs first is read from the cartridge's own ARM9 program (ROM file offset STAGE1_ROM_OFF), the
// same way the larger firmware is: nothing of it is compiled into dstv. The CRC-32 below is only a check that the right bytes were read
// (it is not the data), so a different cartridge version stops with a clear message instead of sending the chip something unknown.
enum { STAGE1_LEN = 1604, STAGE1_ROM_OFF = 0x15eec4, STAGE1_CRC32 = 0x264922ac };
static u8 stage1[STAGE1_LEN];

static u32 crc32_bytes(const u8 *p, unsigned n)
{
    u32 c = 0xffffffffu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1))); }
    return ~c;
}

static int tv_load_stage1(void)
{
    static u8 buf[((STAGE1_ROM_OFF & 0x1ff) + STAGE1_LEN + 0x1ff) & ~0x1ff] __attribute__((aligned(32)));
    unsigned base = STAGE1_ROM_OFF & ~0x1ffu, lead = STAGE1_ROM_OFF - base;
    tv_rom_read(base, lead + STAGE1_LEN, buf);
    memcpy(stage1, buf + lead, STAGE1_LEN);
    u32 crc = crc32_bytes(stage1, STAGE1_LEN);
    dsidbg_log("stage1 loader read from the cartridge, crc32=%08x (expected %08x)", (unsigned)crc, (unsigned)STAGE1_CRC32);
    return crc == STAGE1_CRC32 ? 0 : -1;
}

// stage 2 of the app's boot: send command AE 00 00 00 00, then the 0x644-byte bootstrap program, 4 bytes at a time
static int tv_boot2(char *reply, size_t cap)
{
    if (tv_boot1(reply, cap) != 0) return -1;
    tv_delay_ms(2);
    static const u8 c0[5] = { 0xAE, 0, 0, 0, 0 };
    for (int i = 0; i < 5; i++) tv_write16(0x60006, c0[i], 0);
    int w = tv_wait_count(); dsidbg_log("cmdAE: count wait=%d", w);
    u32 a = tv_wait_ack("cmdAE"); if ((a & 0xff) != 6) { snprintf(reply, cap, "no ack after AE"); return -1; }
    tv_delay_ms(2);
    for (unsigned i = 0; i + 4 <= sizeof stage1; i += 4) {
        for (int k = 0; k < 4; k++) tv_write16(0x60006, stage1[i + k], 0);
        swiDelay(2000);
    }
    dsidbg_log("uploaded %u bytes", (unsigned)sizeof stage1);
    a = tv_wait_ack("upload");
    snprintf(reply, cap, "stage2 last=%08lx", (unsigned long)a);
    return 0;
}


// pump: write 0x80 to 0x60002, wait for FIFO, read one byte from 0x60006; repeat until it is 6
static int tv_pump6(const char *tag, int rounds)
{
    for (int r = 0; r < rounds; r++) {
        tv_write16(0x60002, 0x80, 0);
        int w = tv_wait_count();
        u32 d = tv_r(0x60006, 0);
        dsidbg_log("%s pump %d: wait=%d data=%08lx", tag, r, w, (unsigned long)d);
        if ((d & 0xff) == 6) return 0;
        tv_delay_ms(2);
    }
    return -1;
}
static int tv_boot4(char *reply, size_t cap)
{
    if (tv_boot2(reply, cap) != 0) return -1;
    tv_delay_ms(2);
    u32 v = 0xff; int n;
    for (n = 0; n < 20000; n++) { v = tv_r(0x60002, 0); if (v == 0) break; }
    dsidbg_log("after upload: 0x60002=%08lx after %d polls", (unsigned long)v, n);
    tv_delay_ms(1);
    if (tv_pump6("run", 40) != 0) { snprintf(reply, cap, "no 6 after upload"); return -1; }
    tv_delay_ms(2);
    static const u8 c2[5] = { 0xAE, 0x44, 0x00, 0xFF, 0xFF };
    for (int i = 0; i < 5; i++) tv_write16(0x60006, c2[i], 0);
    tv_wait_count();
    tv_wait_ack("AE44");
    tv_delay_ms(2);
    static const u8 c3[4] = { 0x08, 0x00, 0xFF, 0xFF };
    for (int i = 0; i < 4; i++) tv_write16(0x60006, c3[i], 0);
    for (int k = 0; k < 400; k++) {
        v = tv_r(0x20e, 0);
        if (k < 6 || (v & 0xc) != 0xc) dsidbg_log("status 0x20e #%d = %08lx", k, (unsigned long)v);
        if ((v & 0xc) == 4) { snprintf(reply, cap, "BOOT OK (0x20e=%08lx)", (unsigned long)v); return 0; }
        if ((v & 0xc) == 8) { snprintf(reply, cap, "boot error 0x20e=%08lx", (unsigned long)v); return -1; }
        tv_delay_ms(2);
    }
    snprintf(reply, cap, "boot timeout 0x20e=%08lx", (unsigned long)v);
    return -1;
}


// mailbox transaction as the app does it (0x202201c): write 16-bit words to 0x6000e (target 3), wait for 0x60008 >= 8, read two 32-bit words
static int tv_mb(const u16 *w, int n, u32 *r1, u32 *r2)
{
    for (int i = 0; i < n; i++) tv_write16(0x6000e, w[i], 3);
    u32 cnt = 0; int k;
    for (k = 0; k < 2000; k++) { cnt = tv_r(0x60008, 0); if (cnt >= 8) break; swiDelay(20000); }
    u32 a = __builtin_bswap32(tv_read32(0x6000e, 3));
    u32 b = __builtin_bswap32(tv_read32(0x6000e, 3));
    dsidbg_log("mb: cmd=%04x n=%d count=%lu(k=%d) r1=%08lx r2=%08lx left=%08lx", w[0], n, (unsigned long)cnt, k, (unsigned long)a, (unsigned long)b, (unsigned long)tv_r(0x60008, 0));
    if (r1) *r1 = a;
    if (r2) *r2 = b;
    return cnt >= 8 ? 0 : -1;
}


// main firmware of the TV chip: lives in the ROM (ARM9 offset 0xaa4cc, file offset 0xae4cc), 0xb09f8 bytes
#define FW_ROM_OFF 0xae4ccu
#define FW_LEN     0xb09f8u
static u8 fwbuf[FW_LEN + 0x400] __attribute__((aligned(32)));

static void fw_read_from_rom(void)
{
    u32 start = FW_ROM_OFF & ~0x1ffu, end = (FW_ROM_OFF + FW_LEN + 0x1ff) & ~0x1ffu;
    static u8 blk[0x200] __attribute__((aligned(32)));
    for (u32 a = start; a < end; a += 0x200) {
        raw_block(a, blk);
        for (u32 i = 0; i < 0x200; i++) {
            u32 pos = a + i;
            if (pos >= FW_ROM_OFF && pos < FW_ROM_OFF + FW_LEN) fwbuf[pos - FW_ROM_OFF] = blk[i];
        }
    }
}

static u32 tv_pending(void) { return tv_r(0x60026, 0) & 0xff; }

// stage after the bootstrap (app: 0x2020228): push the main firmware through port 0x600f0 with flow control on 0x60026
static int tv_fwload(char *reply, size_t cap)
{
    fw_read_from_rom();
    dsidbg_log("fw: read %lu bytes from ROM; first=%02x%02x%02x%02x%02x%02x%02x%02x", (unsigned long)FW_LEN, fwbuf[0], fwbuf[1], fwbuf[2], fwbuf[3], fwbuf[4], fwbuf[5], fwbuf[6], fwbuf[7]);
    for (u32 i = 0; i < 76; i++) tv_write16(0x600f0, fwbuf[i], 0);
    u32 p = 0; int n;
    for (n = 0; n < 1000; n++) { p = tv_pending(); if (p <= 75) break; }
    dsidbg_log("fw: first 76 bytes sent, pending=%lu after %d polls", (unsigned long)p, n);
    u32 off = 76, stall = 0;
    while (off < FW_LEN) {
        if ((off & 0x3f) == 0) {
            for (n = 0; n < 1000; n++) { p = tv_pending(); if (p <= 64) break; }
            if (n == 1000) stall++;
            if ((off & 0xffff) == 0) dsidbg_log("fw: off=%06lx pending=%lu stalls=%lu", (unsigned long)off, (unsigned long)p, (unsigned long)stall);
        }
        for (int k = 0; k < 4 && off + k < FW_LEN; k++) tv_write16(0x600f0, fwbuf[off + k], 0);
        off += 4;
    }
    for (n = 0; n < 20000; n++) { p = tv_pending(); if (p == 0) break; }
    dsidbg_log("fw: all sent; pending=%lu after %d polls (stalls=%lu)", (unsigned long)p, n, (unsigned long)stall);
    u32 v = 0;
    for (int k = 0; k < 600; k++) {
        v = tv_r(0x20e, 0);
        if ((k % 50) == 0 || (v & 0xc) == 0xc || (v & 0xc) == 8) dsidbg_log("fw: status 0x20e #%d = %08lx", k, (unsigned long)v);
        if ((v & 0xc) == 0xc) { snprintf(reply, cap, "FW OK (0x20e=%08lx)", (unsigned long)v); return 0; }
        if ((v & 0xc) == 8) { snprintf(reply, cap, "FW error (0x20e=%08lx)", (unsigned long)v); return -1; }
        tv_delay_ms(4);
    }
    snprintf(reply, cap, "FW timeout (0x20e=%08lx)", (unsigned long)v);
    return -1;
}


int tv_up(char *reply, size_t cap)
{
    static const struct { u32 a; u16 v; } seq[] = { {0,1},{0,0},{0x240,0xffff},{0x242,0xffff},{0x248,0},{0x24a,0},{0x254,0x40},
                                                     {0x226,0},{0x200,0},{0x202,0xca},{0x204,0xca},{0x206,0},{0x208,0x100},{0x20a,0x100} };
    for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++) tv_write16(seq[i].a, seq[i].v, 0);
    if (tv_boot4(reply, cap) != 0) return -1;
    return tv_fwload(reply, cap);
}
// read one chip register through the mailbox (cmd 1509); returns the raw 2 reply words
static int tv_reg(u8 reg, u32 *w1, u32 *w2)
{
    u16 m[3] = { 0x1509, 6, (u16)((reg << 8) | 1) };
    return tv_mb(m, 3, w1, w2);
}


// app init after fwload (0x2020994): reg0<-2, wait reg4 bit8, then mailbox 1102 with the channel
int tv_start(unsigned ch, char *reply, size_t cap)
{
    tv_write16(0x0, 2, 0);
    u32 v = 0; int n;
    for (n = 0; n < 100000; n++) { v = tv_r(0x4, 0); if (v & 0x100) break; }
    dsidbg_log("start: reg4=%04lx after %d polls", (unsigned long)v, n);
    u16 m[3] = { 0x1102, 5, (u16)(ch << 8) };
    u32 w1 = 0, w2 = 0; int rc = tv_mb(m, 3, &w1, &w2);
    snprintf(reply, cap, "start ch%u rc=%d r1=%08lx r2=%08lx reg4=%04lx", ch, rc, (unsigned long)w1, (unsigned long)w2, (unsigned long)v);
    return rc;
}



// ---------------- application ----------------
static u8 blk[512] __attribute__((aligned(32)));
static u8 frame[3 * 0x8000] __attribute__((aligned(32)));
static u8 tl[0xE00] __attribute__((aligned(32))), tr[0xE00] __attribute__((aligned(32)));
#define CH 1600
#define SLOTS 8
static s16 ringL[CH * SLOTS] __attribute__((aligned(32))), ringR[CH * SLOTS] __attribute__((aligned(32)));
static unsigned a_slot, a_total, a_playing, a_last, a_skipped, a_elapsed;
// A chunk that never arrived is replaced by silence. With -DDSTV_PLC the gap is filled with the repeated last pitch period instead (plc.c);
// that option is experimental and off by default.
#ifdef DSTV_PLC
static plc plcL, plcR;   // fill the gaps left by missed chunks (see plc.h)
static unsigned plc_max_ticks;   // statistics: the longest single concealment, in timer-2 ticks
static void conceal_slot(void)
{
    u16 t0 = TIMER_DATA(2);
    plc_lost(&plcL, ringL + a_slot * CH, CH);
    plcR.hint = plcL.lag;   // the two channels carry the same sound: one pitch search serves both
    plc_lost(&plcR, ringR + a_slot * CH, CH);
    unsigned d = (u16)(TIMER_DATA(2) - t0); if (d > plc_max_ticks) plc_max_ticks = d;
}
#else
static unsigned plc_max_ticks __attribute__((unused));
static void conceal_slot(void)
{
    memset(ringL + a_slot * CH, 0, CH * sizeof(s16));
    memset(ringR + a_slot * CH, 0, CH * sizeof(s16));
}
#endif
static u32 a_hash; static int a_have_hash; static unsigned a_stale;   // stale-chunk filter
enum { A_PERIOD_TICKS = 1109 };   // one chunk on timer 2, as measured
enum { A_NOMINAL_RATE = 48000, A_MAX_TRIM = 1000, A_TRIM_DIV = 3 };
static unsigned a_rate = A_NOMINAL_RATE;   // playback rate in Hz: the nominal rate trimmed a little so the buffer fill stays put
static volatile unsigned a_rate_target = A_NOMINAL_RATE;
static long a_fill_shift; static unsigned a_fill_t; static int a_fill_init;   // buffer fill relative to when playback began, in samples
#ifdef DSTV_AUDDUMP
enum { DUMP_CHUNKS = 150 };
static u8 dump_buf[DUMP_CHUNKS][4 + 2 * 0xE00];   // per chunk: u16 ticks since the previous chunk, u16 0, left window, right window
static unsigned dump_n, dump_written; static u16 dump_last;
#endif
static volatile int video_busy, in_audio, a_start_req, audio_enabled;
static int chL = -1, chR = -1;

void tv_audio_init(void)
{
    tv_write16(0x2, 0x80, 0); tv_delay_ms(2);
    tv_write16(0x2, 0x80, 0);
    u32 r2 = tv_r(0x2, 0), r258 = tv_r(0x258, 0);
    if (((r2 & 8) >> 3) == ((r258 & 0x800) >> 11)) tv_write16(0x2, 0x80, 0);
    for (unsigned w = 0; w < 100000; w++) { r2 = tv_r(0x2, 0); if (r2 & 4) break; }
}
#if defined(DSTV_DEBUG) || defined(DSTV_AUDSTAT)
#define AUD_STATS 1
static struct { unsigned irq, calls, blocked_video, blocked_busy, not_ready, reads, maxgap_ticks, late40; } ast;   // audio statistics (debug builds)
static u16 ast_last_call;
void tv_audio_debug(char *out, unsigned cap)
{
    unsigned chunks = a_total + a_skipped;   // slots written, silent ones included
    unsigned per_us = chunks > 1 ? (unsigned)((unsigned long long)a_elapsed * 1000000ull / 32728ull / (chunks - 1)) : 0;
    snprintf(out, cap, "m%u s%u pm%u per%u r%u d%ld", a_skipped, a_stale, plc_max_ticks * 1000000u / 32728u, per_us, a_rate, a_fill_shift);
    ast.maxgap_ticks = 0;
}
#endif
static void audio_poll(void)
{
#ifdef AUD_STATS
    { u16 n = TIMER_DATA(2); unsigned g = (u16)(n - ast_last_call); ast_last_call = n; ast.calls++; if (g > ast.maxgap_ticks) ast.maxgap_ticks = g; if (g > 1310) ast.late40++; }
#endif
    int o = enterCriticalSection();
    if (a_playing) {   // played samples since the last poll
        u16 nw = TIMER_DATA(2); unsigned dtp = (u16)(nw - a_fill_t); a_fill_t = nw;
        if (a_fill_init) a_fill_shift -= (long)((unsigned long long)dtp * a_rate / 32728u);
    }
    if (a_playing && a_total) {   // no chunk for a while: the playing pointer would lap the ring and replay old sound (measured: a 272 ms echo), so keep silence ahead of it
        u16 now = TIMER_DATA(2);
        while ((u16)(now - a_last) >= 2 * A_PERIOD_TICKS && (u16)(now - a_last) < 30000) {
            conceal_slot();
            DC_FlushRange(ringL + a_slot * CH, CH * 2); DC_FlushRange(ringR + a_slot * CH, CH * 2);
            a_slot = (a_slot + 1) % SLOTS; a_skipped++; a_last += A_PERIOD_TICKS; a_fill_shift += CH;
        }
    }
    if (!audio_enabled || video_busy || in_audio) {
#ifdef AUD_STATS
        if (video_busy) ast.blocked_video++; else if (in_audio) ast.blocked_busy++;
#endif
        leaveCriticalSection(o); return;
    }
    in_audio = 1;
    leaveCriticalSection(o);
    if ((tv_r(0x2, 0) & 3) != 3) {
#ifdef AUD_STATS
        ast.not_ready++;
#endif
        in_audio = 0; return;
    }
#ifdef AUD_STATS
    ast.reads++;
#endif
    tv_write16(0x2, 0x80, 0);   // ack FIRST (measured: reading before the ack makes the 2nd channel discontinuous), then L, then R
    for (int k = 0; k < 7; k++) tv_bulk(0x40000 + k * 0x200, tl + k * 0x200);
    for (int k = 0; k < 7; k++) tv_bulk(0x41000 + k * 0x200, tr + k * 0x200);
    {   // the chip sometimes hands out the previous chunk again (measured: 40+ of 150 on weak channels); playing it twice is the audible "repeat"
        const u32 *w = (const u32 *)tl; u32 h = 2166136261u;
        for (int k = 0; k < CH / 2; k++) h = (h ^ w[k]) * 16777619u;
        if (a_have_hash && h == a_hash) {
#ifdef DSTV_DEBUG
            if ((a_stale % 150) == 0) dsidbg_log("stale#%u h=%08x w0=%08x w1=%08x total=%u playing=%u", a_stale, (unsigned)h, (unsigned)w[0], (unsigned)w[1], a_total, a_playing);
#endif
            a_stale++; in_audio = 0; return; }
        a_hash = h; a_have_hash = 1;
    }
    unsigned t = TIMER_DATA(2), n = 1;
    if (a_total) {   // chunk period is 33.3 ms = 1091 ticks of timer2 (32.7 kHz): infer how many chunks were missed
        unsigned dt = (u16)(t - a_last);
        n = (dt + A_PERIOD_TICKS / 2) / A_PERIOD_TICKS; if (n < 1) n = 1; if (n > SLOTS - 2) n = SLOTS - 2;
    }
    if (a_total) a_elapsed += (u16)(t - a_last);
    a_last = t;
    for (unsigned k = 1; k < n; k++) {   // missed chunks -> silence instead of stale data
        conceal_slot();
        DC_FlushRange(ringL + a_slot * CH, CH * 2); DC_FlushRange(ringR + a_slot * CH, CH * 2);
        a_slot = (a_slot + 1) % SLOTS; a_skipped++;
    }
#ifdef DSTV_AUDDUMP
    if (dump_n < DUMP_CHUNKS) { u16 d = (u16)(t - dump_last); dump_last = (u16)t; memcpy(dump_buf[dump_n], &d, 2); dump_buf[dump_n][2] = dump_buf[dump_n][3] = 0;
                                memcpy(dump_buf[dump_n] + 4, tl, 0xE00); memcpy(dump_buf[dump_n] + 4 + 0xE00, tr, 0xE00); dump_n++; }
#endif
#ifdef DSTV_PLC
    plc_good(&plcL, (int16_t *)tl, CH); plc_good(&plcR, (int16_t *)tr, CH);
#endif
    memcpy(ringL + a_slot * CH, tl, CH * 2); memcpy(ringR + a_slot * CH, tr, CH * 2);
    DC_FlushRange(ringL + a_slot * CH, CH * 2); DC_FlushRange(ringR + a_slot * CH, CH * 2);
    a_slot = (a_slot + 1) % SLOTS; a_total++;
    if (a_playing) {   // buffer fill since playback began = samples written (counted where they are written) - samples played (elapsed time at the current rate)
        if (a_fill_init) {
            long trim = a_fill_shift / A_TRIM_DIV;   // fill falling -> play slower, rising -> faster
            if (trim > A_MAX_TRIM) trim = A_MAX_TRIM; else if (trim < -A_MAX_TRIM) trim = -A_MAX_TRIM;
            a_rate_target = (unsigned)(A_NOMINAL_RATE + trim);
        }
        a_fill_init = 1;
        a_fill_shift += (long)n * CH;
    }
    if (!a_playing && a_total >= 3) a_start_req = 1;   // sound start is done from the main loop
    in_audio = 0;
}
void tv_audio_start_if_requested(void)
{
    if (a_start_req && !a_playing) {
        chL = soundPlaySample(ringL, SoundFormat_16Bit, sizeof ringL, a_rate, 127, 0, true, 0);
        chR = soundPlaySample(ringR, SoundFormat_16Bit, sizeof ringR, a_rate, 127, 127, true, 0);
        a_playing = 1; a_start_req = 0;
        a_fill_init = 0; a_fill_t = TIMER_DATA(2); a_rate_target = a_rate = A_NOMINAL_RATE;
    }
    unsigned want = a_rate_target;
    if (a_playing && (want + 2 < a_rate || want > a_rate + 2)) { a_rate = want; soundSetFreq(chL, (u16)want); soundSetFreq(chR, (u16)want); }
}
unsigned tv_audio_stale(void) { return a_stale; }

void tv_audio_stop(void)
{
    if (chL >= 0) soundKill(chL);
    if (chR >= 0) soundKill(chR);
    chL = chR = -1; a_playing = 0; a_start_req = 0; a_total = 0; a_slot = 0; a_elapsed = 0; a_skipped = 0; a_have_hash = 0;
#ifdef DSTV_PLC
    plc_init(&plcL); plc_init(&plcR);
#endif
}

void tv_audio_irq(void)
{
#ifdef AUD_STATS
    ast.irq++;
#endif
    audio_poll();
}
unsigned tv_strength(void) { u32 x, y; tv_reg(0x36, &x, &y); return y >> 24; }

int tv_tune(unsigned ch)
{
    u16 m[3] = { 0x1201, 5, (u16)(ch << 8) };
    u32 r1, r2; return tv_mb(m, 3, &r1, &r2);
}
void tv_si_enable(void);
void tv_av_setup(void)
{
    tv_si_enable();
    for (int i = 0; i < 32; i++) { tv_write16(0x500 + 2 * i, i, 0); tv_write16(0x540 + 2 * i, i, 0); tv_write16(0x580 + 2 * i, i, 0); }
    tv_write16(0x20c, 7, 0);
}

void tv_video_init(void)
{
    videoSetMode(MODE_5_2D | DISPLAY_BG3_ACTIVE);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    REG_BG3CNT = BG_BMP16_256x256 | BG_BMP_BASE(0);
    REG_BG3PA = 1 << 8; REG_BG3PB = 0; REG_BG3PC = 0; REG_BG3PD = 1 << 8; REG_BG3X = 0; REG_BG3Y = 0;
}

static void (*overlay)(uint16_t *rgb555);
void tv_set_overlay(void (*fn)(uint16_t *rgb555)) { overlay = fn; }

// one video frame; returns 1 if displayed. audio is polled between reads.
int tv_video_frame(int show)
{
    { unsigned w = 0; while (w < 400000 && tv_r(0x4, 0) != 0x0300) { w++; if ((w & 63) == 0) audio_poll(); } }
    tv_write16(0x4, 0x80, 0);
    { u16 t0 = TIMER_DATA(2); while ((u16)(TIMER_DATA(2) - t0) < 99) {} }   // 3 ms on the free-running timer 2 (32.7 kHz); timers 0 and 3 belong to the audio interrupt and the debug wifi stack
    { unsigned w = 0; while (w < 400000 && tv_r(0x4, 0) != 0x0300) { w++; if ((w & 63) == 0) audio_poll(); } }
    tv_bulk(0x80000, blk);
    int good = ((unsigned)tv_r(0x4, 0) == 0x0300);
    if (!good) return 0;   // body of a "bad" frame is skipped (next frame is fine)
    unsigned off = 0;
    for (int chunk = 0; chunk < 6; chunk++) {
        video_busy = 1;
        for (int k = 0; k < 32; k++) { tv_bulk(0x80000 + k * 0x200, blk); memcpy(frame + off, blk, 512); off += 512; }
        video_busy = 0;
        audio_poll(); tv_audio_start_if_requested();
    }
    if (show) { if (overlay) overlay((uint16_t *)frame); swiWaitForVBlank(); dmaCopy(frame, BG_GFX, sizeof frame); }
    return 1;
}

#ifdef DSTV_DEBUG
static u32 last_w1, last_w2;
void tv_last_reply(unsigned *w1, unsigned *w2) { *w1 = last_w1; *w2 = last_w2; }
#endif
// Sends mailbox command {cmd, n, arg} and collects the reply message (32-byte pieces). Returns the message length or 0.
static int msg_fetch(u16 cmd, u16 n, u16 arg, u8 *out, int max)
{
    u16 m[3] = { cmd, n, arg };
    u32 w1, w2;
    if (tv_mb(m, 3, &w1, &w2) != 0) return 0;
    unsigned len = w1 & 0xffff;
#ifdef DSTV_DEBUG
    last_w1 = w1; last_w2 = w2;
#endif
    if (len <= 6 || len > (unsigned)max - 8) { while ((tv_r(0x60008, 0) & 0xff) > 0) (void)tv_read32(0x6000e, 3); return 0; }
    u32 raw1 = __builtin_bswap32(w1), raw2 = __builtin_bswap32(w2);
    memcpy(out, &raw1, 4); memcpy(out + 4, &raw2, 4);
    unsigned have = 8, idle = 0;
    // the chip hands the message out in 32-byte pieces: wait for the next piece instead of stopping at a momentary "0 left"
    while (have < len + 3 && have + 4 <= (unsigned)max && idle < 20000) {
        if ((tv_r(0x60008, 0) & 0xff) > 0) { u32 w = tv_read32(0x6000e, 3); memcpy(out + have, &w, 4); have += 4; idle = 0; } else idle++;
    }
    for (unsigned z = 0, i = 0; i < 20000 && z < 200; i++) {   // throw away whatever is left so the next mailbox command starts clean
        if ((tv_r(0x60008, 0) & 0xff) > 0) { (void)tv_read32(0x6000e, 3); z = 0; } else z++;
    }
    return (int)len;
}
int tv_si_fetch(unsigned type, u8 *out, int max) { return msg_fetch(0x1405, 6, (u16)(type << 8), out, max); }
int tv_cc_fetch(u8 *out, int max) { return msg_fetch(0x1406, 5, 0x800, out, max); }   // the periodic data channel the application polls while viewing
void tv_rom_read(unsigned off, unsigned len, unsigned char *dst)
{
    static u8 b[0x200] __attribute__((aligned(32)));
    for (u32 a = 0; a < len; a += 0x200) { raw_block(off + a, b); u32 n = len - a < 0x200 ? len - a : 0x200; memcpy(dst + a, b, n); }
}

// ---- public wrappers (the rest of the program never touches the globals above) ----
void tv_si_enable(void)   // the application's own two requests that switch the service-information tables on
{
    u16 a[3] = { 0x1401, 5, 0x800 }, b[3] = { 0x1402, 6, 0x6400 }; u32 x, y;
    tv_mb(a, 3, &x, &y); tv_mb(b, 3, &x, &y);
}
void tv_audio_enable(int on) { audio_enabled = on; }
void tv_hold_audio(int on) { video_busy = on; }
unsigned tv_audio_chunks(void) { return a_total; }
unsigned tv_audio_missed(void) { return a_skipped; }

#ifdef DSTV_AUDDUMP
// Debug builds: once the buffer is full, writes the raw audio windows of the last chunks to the SD card (call from the main loop).
// Returns 1 on the call that wrote the file.
static char dump_name[40];
void tv_audio_dump_start(const char *name) { snprintf(dump_name, sizeof dump_name, "%s", name); dump_n = 0; dump_written = 0; }
int tv_audio_dump_flush(void)
{
    if (dump_n < DUMP_CHUNKS || dump_written || !dump_name[0]) return 0;
    dump_written = 1;
    FILE *f = fopen(dump_name, "wb");
    if (f) { fwrite(dump_buf, 1, sizeof dump_buf, f); fclose(f); }
    dsidbg_log("aud dump written %s", dump_name);
    return 1;
}
#endif
