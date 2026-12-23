// Data that is read from the cartridge in the slot at run time (never shipped with dstv): the 12 px font and the broadcaster table.
#ifndef DSTV_ROMDATA_H
#define DSTV_ROMDATA_H
#include "nftr.h"

int romdata_load(void);                 // returns a bitmask: 1 = font ok, 2 = station table ok
const nftr *romdata_font(void);         // NULL if the font could not be loaded
const unsigned char *romdata_station(unsigned network_id, unsigned channel);   // Shift-JIS name or NULL

// Reads `len` bytes at any ROM offset into a new buffer (free() it). NULL if out of memory.
unsigned char *romdata_read(unsigned off, unsigned len);

#endif
