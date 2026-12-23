// Interface sound effects. The samples are read from the cartridge in the slot at run time (never shipped with dstv);
// without them every call does nothing.
#ifndef DSTV_SFX_H
#define DSTV_SFX_H

typedef enum { SFX_TAP, SFX_OK, SFX_BACK, SFX_BOOT, SFX_COUNT } sfx_id;

int  sfx_init(void);            // returns 1 when the samples were loaded
void sfx_play(sfx_id id);
void sfx_enable(int on);

#endif
