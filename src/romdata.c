#include "romdata.h"
#include "stations.h"
#include "tvcard.h"
#include <nds.h>
#include <stdlib.h>
#include <string.h>

// Locations in the cartridge ROM (NitroFS): FontLD12x_LZ.bin is an LZ10-compressed NARC whose first file is an NFTR font.
enum {
    FONT_ROM_OFF = 0x1b4200, FONT_ROM_LEN = 121928,
    STATIONS_ROM_OFF = 0x162400, STATIONS_ROM_LEN = 0x2c00, STATIONS_FIRST_ROW = 0x12c, STATIONS_ROWS = 384
};

static nftr font;
static int font_ok;
static unsigned char *stations;

static int load_font(void)
{
    unsigned char *packed = (unsigned char *)malloc(FONT_ROM_LEN + 0x200);   // read in whole blocks
    if (!packed) return 0;
    tv_rom_read(FONT_ROM_OFF, FONT_ROM_LEN, packed);
    unsigned size = packed[1] | (packed[2] << 8) | ((unsigned)packed[3] << 16);
    unsigned char *narc = packed[0] == 0x10 ? (unsigned char *)malloc(size + 32) : NULL;
    int ok = 0;
    if (narc) {
        decompress(packed, narc, LZ77);
        ok = nftr_open_narc(&font, narc, size) == 0;   // the font keeps pointing into `narc`, which therefore stays allocated
        if (!ok) free(narc);
    }
    free(packed);
    return ok;
}

int romdata_load(void)
{
    font_ok = load_font();
    stations = (unsigned char *)malloc(STATIONS_ROM_LEN + 0x200);
    if (stations) tv_rom_read(STATIONS_ROM_OFF, STATIONS_ROM_LEN, stations);
    return (font_ok ? 1 : 0) | (stations ? 2 : 0);
}

const nftr *romdata_font(void) { return font_ok ? &font : NULL; }

const unsigned char *romdata_station(unsigned network_id, unsigned channel)
{
    return stations ? station_lookup(stations + STATIONS_FIRST_ROW, STATIONS_ROWS, network_id, channel) : NULL;
}

unsigned char *romdata_read(unsigned off, unsigned len)
{
    unsigned base = off & ~0x1ffu, lead = off - base;
    unsigned char *raw = (unsigned char *)malloc(lead + len + 0x200);   // tv_rom_read works in whole 512 byte blocks
    if (!raw) return NULL;
    tv_rom_read(base, lead + len, raw);
    if (lead) memmove(raw, raw + lead, len);
    return raw;
}
