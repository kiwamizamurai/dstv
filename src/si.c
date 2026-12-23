#include "si.h"
#include "arib.h"
#include <string.h>

enum { TABLE_TOT = 0x73, TABLE_EIT_PF = 0x4e, TABLE_NIT = 0x40, DESC_NETWORK_NAME = 0x40, NIT_FIXED = 10, DESC_SHORT_EVENT = 0x4d, EIT_FIXED = 14, EVENT_FIXED = 12, CRC_LEN = 4 };

int si_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

void si_mjd_to_date(unsigned mjd, int *year, int *month, int *day)
{
    int yp = (int)((mjd - 15078.2) / 365.25);
    int mp = (int)((mjd - 14956.1 - (int)(yp * 365.25)) / 30.6001);
    int d = (int)mjd - 14956 - (int)(yp * 365.25) - (int)(mp * 30.6001);
    int k = (mp == 14 || mp == 15) ? 1 : 0;
    *year = 1900 + yp + k; *month = mp - 1 - k * 12; *day = d;
}

int si_parse_tot(const uint8_t *m, size_t n, si_time *out)
{
    if (n < 14 || m[SI_MSG_HDR] != TABLE_TOT) return -1;
    unsigned mjd = ((unsigned)m[8] << 8) | m[9];
    si_mjd_to_date(mjd, &out->year, &out->month, &out->day);
    out->hour = si_bcd(m[10]); out->minute = si_bcd(m[11]);
    return 0;
}

static void read_title(const uint8_t *desc, int dl, uint8_t *title)
{
    title[0] = 0;
    for (int q = 0; q + 2 <= dl; ) {
        int tag = desc[q], l = desc[q + 1];
        if (q + 2 + l > dl) break;
        if (tag == DESC_SHORT_EVENT && l > 4) {
            int nl = desc[q + 5];
            if (nl > l - 4) nl = l - 4;
            arib_to_sjis(desc + q + 6, (size_t)nl, title, SI_TITLE_LEN);
        }
        q += 2 + l;
    }
}

static int has_event(const si_eit *o, unsigned id) { for (int i = 0; i < o->n; i++) if (o->ev[i].id == id) return 1; return 0; }

static void add_event(si_eit *o, const uint8_t *e, int dl)
{
    unsigned id = ((unsigned)e[0] << 8) | e[1];
    if (o->n >= SI_MAX_EVENTS || has_event(o, id)) return;
    si_event *v = &o->ev[o->n++];
    unsigned mjd = ((unsigned)e[2] << 8) | e[3];
    v->id = id; v->start_h = si_bcd(e[4]); v->start_m = si_bcd(e[5]);
    v->sort_key = mjd * 1440 + (unsigned)(v->start_h * 60 + v->start_m);
    int end = v->start_h * 60 + v->start_m + si_bcd(e[7]) * 60 + si_bcd(e[8]);
    v->end_h = (end / 60) % 24; v->end_m = end % 60;
    read_title(e + EVENT_FIXED, dl, v->title);
}

int si_parse_eit(const uint8_t *m, size_t n, si_eit *o)
{
    if (n < SI_MSG_HDR + EIT_FIXED + 4 || m[SI_MSG_HDR] != TABLE_EIT_PF) return -1;
    memset(o, 0, sizeof *o);
    size_t p = SI_MSG_HDR;
    // the reply holds several sections (present, following, later events), in any order
    while (p + EIT_FIXED <= n) {
        int sl = ((m[p + 1] & 0xf) << 8) | m[p + 2];
        if (m[p] != TABLE_EIT_PF || sl < 11 || p + 3 + (size_t)sl > n) break;
        o->service_id = ((unsigned)m[p + 3] << 8) | m[p + 4];
        o->network_id = ((unsigned)m[p + 10] << 8) | m[p + 11];
        size_t e = p + EIT_FIXED, end = p + 3 + (size_t)sl - CRC_LEN;
        while (e + EVENT_FIXED <= end) {
            int dl = ((m[e + 10] & 0xf) << 8) | m[e + 11];
            if (e + EVENT_FIXED + (size_t)dl > end) break;
            add_event(o, m + e, dl);
            e += EVENT_FIXED + (size_t)dl;
        }
        p += 3 + (size_t)sl;
    }
    for (int i = 0; i < o->n; i++)
        for (int j = i + 1; j < o->n; j++)
            if (o->ev[j].sort_key < o->ev[i].sort_key) { si_event t = o->ev[i]; o->ev[i] = o->ev[j]; o->ev[j] = t; }
    return o->n > 0 ? 0 : -1;
}

int si_now_index(const si_eit *e, int hour, int minute)
{
    int now = hour * 60 + minute;
    for (int i = 0; i < e->n; i++) {
        int s = e->ev[i].start_h * 60 + e->ev[i].start_m, f = e->ev[i].end_h * 60 + e->ev[i].end_m;
        int dur = (f - s + 1440) % 1440, rel = (now - s + 1440) % 1440;
        if (rel < dur) return i;
    }
    return -1;
}

int si_parse_nit(const uint8_t *m, size_t n, si_nit *o)
{
    if (n < SI_MSG_HDR + NIT_FIXED || m[SI_MSG_HDR] != TABLE_NIT) return -1;
    size_t p = SI_MSG_HDR;
    size_t sl = (size_t)(((m[p + 1] & 0xf) << 8) | m[p + 2]);
    if (p + 3 + sl > n) return -1;
    memset(o, 0, sizeof *o);
    o->network_id = ((unsigned)m[p + 3] << 8) | m[p + 4];
    size_t dl = (size_t)(((m[p + 8] & 0xf) << 8) | m[p + 9]);
    size_t d = p + NIT_FIXED, end = d + dl;
    if (end > p + 3 + sl) return -1;
    while (d + 2 <= end) {
        size_t l = m[d + 1];
        if (d + 2 + l > end) break;
        if (m[d] == DESC_NETWORK_NAME) { arib_to_sjis(m + d + 2, l, o->name, SI_NAME_LEN); break; }
        d += 2 + l;
    }
    return 0;
}
