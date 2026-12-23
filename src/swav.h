// Reader for SWAR wave archives (the sound-effect samples of the cartridge's sound data). Pure: works on a buffer.
#ifndef DSTV_SWAV_H
#define DSTV_SWAV_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;     // sample data exactly as the sound hardware wants it (ADPCM includes its 4 byte header)
    unsigned bytes;
    unsigned rate;           // sample rate in Hz at the instrument's root note
    int adpcm;               // 1 = IMA-ADPCM, 0 = 16 bit PCM
} swav;

int swav_count(const uint8_t *swar, size_t len);                          // number of waves, or -1 if not a SWAR
int swav_open(const uint8_t *swar, size_t len, unsigned idx, swav *out);  // 0 on success
// Sample rate that plays a wave recorded at `root` as `note` (MIDI numbers), limited to what the sound hardware accepts.
unsigned swav_rate_for_note(unsigned rate, int note, int root);

#endif
