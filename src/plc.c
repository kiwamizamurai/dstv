#include "plc.h"
#include <string.h>

// The search runs inside the audio interrupt on a 67 MHz ARM9, so it is kept small: 32-bit arithmetic on samples scaled down to 12 bits,
// a coarse pass on every 8th sample, then a fine pass around the winner (about 10k multiply-adds in all).
enum { DECIM = 8, COARSE_WIN = 40, FINE_WIN = 160, SHIFT = 4 };

// c*|c|/e for the last `win` samples against the same stretch `lag` earlier, sampled every `step`; 0 if they anti-correlate.
static long long score(const int16_t *h, unsigned n, unsigned lag, unsigned step, unsigned win)
{
    int c = 0, e = 0;
    for (unsigned k = 0, i = n - win * step; k < win; k++, i += step) {
        int a = h[i] >> SHIFT, b = h[i - lag] >> SHIFT;
        c += a * b; e += b * b;
    }
    if (c <= 0) return 0;
    return (long long)c * c / (e + 1);
}

unsigned plc_find_lag(const int16_t *h, unsigned n)
{
    if (n < PLC_MAX_LAG + FINE_WIN + DECIM) return 0;
    long long best = 0; unsigned best_lag = 0;
    long long sc[PLC_MAX_LAG / DECIM + 1];
    for (unsigned lag = PLC_MIN_LAG; lag <= PLC_MAX_LAG; lag += DECIM) {   // coarse pass
        long long s = sc[lag / DECIM] = score(h, n, lag, DECIM, COARSE_WIN);
        if (s > best) best = s;
    }
    if (!best) return 0;
    for (unsigned lag = PLC_MIN_LAG; lag <= PLC_MAX_LAG; lag += DECIM)   // a multiple of the period scores about the same: take the shortest lag that is nearly as good
        if (sc[lag / DECIM] >= best - best / 8) { best_lag = lag; break; }
    unsigned lo = best_lag > PLC_MIN_LAG + DECIM ? best_lag - DECIM : PLC_MIN_LAG, hi = best_lag + DECIM < PLC_MAX_LAG ? best_lag + DECIM : PLC_MAX_LAG;
    best = 0;
    for (unsigned lag = lo; lag <= hi; lag++) {   // fine pass on every 2nd sample
        long long s = score(h, n, lag, 2, FINE_WIN);
        if (s > best) { best = s; best_lag = lag; }
    }
    // An integer lag is off by a fraction of a sample per period, and the error piles up as the period repeats. A whole number of periods
    // has a smaller relative error, so use the multiple (up to PLC_MAX_LAG / 2) whose fine-tuned score stays nearly as good.
    long long keep = best; unsigned lag1 = best_lag;
    for (unsigned m = 2; m * lag1 <= PLC_MAX_LAG / 2; m++) {
        unsigned c = m * lag1, bl = c; long long bs = 0;
        for (unsigned l = c - 2; l <= c + 2; l++) { long long s = score(h, n, l, 2, FINE_WIN); if (s > bs) { bs = s; bl = l; } }
        if (bs >= keep - keep / 10) { best_lag = bl; if (bs > keep) keep = bs; }
    }
    return best_lag;
}

void plc_init(plc *p) { memset(p, 0, sizeof *p); }

void plc_good(plc *p, int16_t *chunk, unsigned len)
{
    if (p->lost) {   // cross-fade: the concealed continuation fades out while the real sound fades in
        for (unsigned i = 0; i < PLC_OLA && i < len; i++) {
            int w = (int)(i * 256 / PLC_OLA);
            chunk[i] = (int16_t)((chunk[i] * w + p->tail[i] * (256 - w)) >> 8);
        }
        p->lost = 0;
    }
    if (len >= PLC_HIST) { memcpy(p->hist, chunk + len - PLC_HIST, sizeof p->hist); p->have = PLC_HIST; }
    else {
        memmove(p->hist, p->hist + len, (PLC_HIST - len) * sizeof(int16_t));
        memcpy(p->hist + PLC_HIST - len, chunk, len * sizeof(int16_t));
        p->have = p->have + len > PLC_HIST ? PLC_HIST : p->have + len;
    }
}

void plc_lost(plc *p, int16_t *out, unsigned len)
{
    if (!p->lost) p->lag = p->have < PLC_HIST ? 0 : (p->hint ? p->hint : plc_find_lag(p->hist, p->have));
    if (!p->lag || p->lost >= PLC_FADE) {   // nothing to repeat (no history, no pitch found) or the gap is already faded out
        memset(out, 0, len * sizeof *out); memset(p->tail, 0, sizeof p->tail); p->lost += len; return;
    }
    // Periodic extension: x[n] = x[n - lag], starting from the end of the history (so the phase carries on from the last real sample).
    // It runs on the audio interrupt, so the loop does no division: the fade is a 16.16 gain that steps down, the phase an index that wraps.
    const int16_t *base = p->hist + PLC_HIST - p->lag;   // the last period of real sound
    unsigned lag = p->lag, idx = p->lost % lag;
    int g = (int)(((long long)(PLC_FADE - p->lost) << 16) / PLC_FADE);   // 65536 = unity
    const int step = (int)(65536 / PLC_FADE);
    for (unsigned i = 0; i < len + PLC_OLA; i++) {
        int s = (base[idx] * (g >> 8)) >> 8;
        if (++idx == lag) idx = 0;
        g -= step; if (g < 0) g = 0;
        if (i < len) out[i] = (int16_t)s; else p->tail[i - len] = (int16_t)s;
    }
    p->lost += len;
}
