// Packet-loss concealment for the tuner's audio: when a chunk never arrives, the gap is filled with the last pitch period of the
// sound, repeated, instead of silence; real sound that follows is cross-faded in so there is no click. Written from the published
// idea of waveform substitution (pitch repetition + overlap-add + fade-out over long gaps). One instance per channel; no hardware.
#ifndef DSTV_PLC_H
#define DSTV_PLC_H
#include <stdint.h>

enum { PLC_HIST = 1600, PLC_OLA = 64, PLC_MIN_LAG = 48, PLC_MAX_LAG = 800, PLC_FADE = 1600 };   // fade to silence over one chunk (33 ms)

typedef struct {
    int16_t hist[PLC_HIST];     // the most recent good samples
    unsigned have;              // how many of them are valid
    int16_t tail[PLC_OLA];      // the concealed signal's continuation, for blending into the next good chunk
    unsigned lost;              // samples concealed in a row so far
    unsigned lag;               // pitch period in use during a loss
    unsigned hint;              // a period found for the other channel: used instead of searching (0 = search)
} plc;

void plc_init(plc *p);
// A good chunk arrived: blends its start with the concealed continuation if a loss came before, then remembers its end.
void plc_good(plc *p, int16_t *chunk, unsigned len);
// A chunk is missing: writes len concealment samples to out.
void plc_lost(plc *p, int16_t *out, unsigned len);
// Exposed for tests: the pitch period (in samples) of the end of hist, or 0 if there is no usable history.
unsigned plc_find_lag(const int16_t *hist, unsigned n);

#endif
