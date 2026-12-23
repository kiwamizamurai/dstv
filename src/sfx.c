#include "sfx.h"
#include "romdata.h"
#include "swav.h"
#include <nds.h>

// The cartridge's sound data holds one wave archive of 48 samples (ROM 0x43e2c0). The application plays them through a small
// sequencer; dstv plays single samples directly, at the pitch the application's own effect sequences use or a little lower.
enum { SWAR_ROM_OFF = 0x43e2c0, SWAR_ROM_LEN = 120488, ROOT_NOTE = 60 };

typedef struct { unsigned char wave; signed char note; unsigned char volume; } sfx_def;
static const sfx_def defs[SFX_COUNT] = {
    [SFX_TAP]  = { 0, 67, 96 },     // a short click
    [SFX_OK]   = { 24, 66, 110 },   // a clear tone
    [SFX_BACK] = { 24, 60, 100 },   // the same tone, lower
    [SFX_BOOT] = { 1, 60, 110 },
};

static unsigned char *swar;
static int enabled = 1;

int sfx_init(void)
{
    swar = romdata_read(SWAR_ROM_OFF, SWAR_ROM_LEN);
    if (!swar) return 0;
    if (swav_count(swar, SWAR_ROM_LEN) < 0) { free(swar); swar = NULL; return 0; }
    DC_FlushRange(swar, SWAR_ROM_LEN);
    return 1;
}

void sfx_enable(int on) { enabled = on; }

void sfx_play(sfx_id id)
{
    swav w;
    if (!swar || !enabled || id >= SFX_COUNT || swav_open(swar, SWAR_ROM_LEN, defs[id].wave, &w) != 0) return;
    soundPlaySample(w.data, w.adpcm ? SoundFormat_ADPCM : SoundFormat_16Bit, w.bytes,
                    (u16)swav_rate_for_note(w.rate, defs[id].note, ROOT_NOTE), defs[id].volume, 64, false, 0);
}
