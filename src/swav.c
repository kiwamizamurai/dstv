#include "swav.h"

enum { WAVE_COUNT_AT = 0x38, WAVE_TABLE_AT = 0x3c, WAVE_HEAD = 12, MAX_RATE = 65535 };

static unsigned u16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static unsigned u32(const uint8_t *p) { return u16(p) | (u16(p + 2) << 16); }

int swav_count(const uint8_t *swar, size_t len)
{
    if (len < WAVE_TABLE_AT || swar[0] != 'S' || swar[1] != 'W' || swar[2] != 'A' || swar[3] != 'R') return -1;
    return (int)u32(swar + WAVE_COUNT_AT);
}

int swav_open(const uint8_t *swar, size_t len, unsigned idx, swav *out)
{
    int n = swav_count(swar, len);
    if (n < 0 || idx >= (unsigned)n || len < WAVE_TABLE_AT + 4 * (size_t)n) return -1;
    size_t at = u32(swar + WAVE_TABLE_AT + 4 * idx);
    if (at + WAVE_HEAD > len) return -1;
    const uint8_t *w = swar + at;
    unsigned type = w[0], loop_start = u16(w + 4 + 2), nonloop = u32(w + 8);   // fields: type, loop flag, rate, time, loop start, length
    if (type != 1 && type != 2) return -1;
    size_t bytes = ((size_t)loop_start + nonloop) * 4;
    if (!bytes || at + WAVE_HEAD + bytes > len) return -1;
    out->data = w + WAVE_HEAD; out->bytes = (unsigned)bytes; out->rate = u16(w + 2); out->adpcm = type == 2;
    return 0;
}

unsigned swav_rate_for_note(unsigned rate, int note, int root)
{
    static const unsigned semitone[12] = { 4096, 4340, 4598, 4871, 5161, 5468, 5793, 6137, 6502, 6889, 7298, 7732 };   // 2^(k/12) * 4096
    int d = note - root, octave = d >= 0 ? d / 12 : -((11 - d) / 12), k = d - octave * 12;
    unsigned long long r = (unsigned long long)rate * semitone[k] / 4096;
    if (octave > 0) r = octave > 8 ? MAX_RATE : r << octave; else if (octave < 0) r = -octave > 16 ? 0 : r >> -octave;
    if (r > MAX_RATE) r = MAX_RATE;
    return r ? (unsigned)r : 1;
}
