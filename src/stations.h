// Lookup in the broadcaster table that is stored in the cartridge ROM.
#ifndef DSTV_STATIONS_H
#define DSTV_STATIONS_H
#include <stddef.h>
#include <stdint.h>

#define STATION_ROW_BYTES 28   // u16 network id (LE), u8 physical channel, u8 index, 24 bytes Shift-JIS name (NUL padded)
#define STATION_NAME_BYTES 24

// Name (Shift-JIS, not necessarily NUL terminated within 24 bytes) for the network id seen on `channel`.
// Prefers the row for that physical channel, otherwise any row of that network. NULL if unknown.
const uint8_t *station_lookup(const uint8_t *rows, int row_count, unsigned network_id, unsigned channel);

#endif
