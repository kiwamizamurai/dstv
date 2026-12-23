#include "stations.h"

const uint8_t *station_lookup(const uint8_t *rows, int row_count, unsigned network_id, unsigned channel)
{
    if (!rows || !network_id) return NULL;
    const uint8_t *any = NULL;
    for (int i = 0; i < row_count; i++) {
        const uint8_t *r = rows + (size_t)STATION_ROW_BYTES * (size_t)i;
        if ((unsigned)(r[0] | (r[1] << 8)) != network_id) continue;
        if (r[2] == channel) return r + 4;
        if (!any) any = r + 4;
    }
    return any;
}
