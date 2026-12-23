// Parsing of the broadcast service-information tables that the tuner hands out (ARIB STD-B10): TOT and EIT[p/f].
#ifndef DSTV_SI_H
#define DSTV_SI_H
#include <stddef.h>
#include <stdint.h>

#define SI_MAX_EVENTS 16
#define SI_TITLE_LEN 56
#define SI_MSG_HDR 5   // the mailbox reply carries 5 bytes before the MPEG-TS section

typedef struct { int year, month, day, hour, minute; } si_time;

typedef struct {
    unsigned id;
    int start_h, start_m, end_h, end_m;
    unsigned sort_key;                 // start time in minutes since MJD 0, for ordering
    uint8_t title[SI_TITLE_LEN];       // Shift-JIS, NUL terminated
} si_event;

typedef struct {
    unsigned service_id, network_id;
    si_event ev[SI_MAX_EVENTS];
    int n;
} si_eit;

#define SI_NAME_LEN 32

typedef struct { unsigned network_id; uint8_t name[SI_NAME_LEN]; } si_nit;   // name: Shift-JIS, NUL terminated, may be empty

int si_bcd(uint8_t v);
void si_mjd_to_date(unsigned mjd, int *year, int *month, int *day);

// msg: a full mailbox reply of n bytes. Both return 0 on success, -1 if msg is not the expected table.
int si_parse_tot(const uint8_t *msg, size_t n, si_time *out);
int si_parse_eit(const uint8_t *msg, size_t n, si_eit *out);
// NIT (table 0x40, mailbox type 0x04): network id and the network name descriptor. -1 if msg is not a NIT.
int si_parse_nit(const uint8_t *msg, size_t n, si_nit *out);

// Index of the event that is on air at hour:minute (wraps midnight), or -1.
int si_now_index(const si_eit *e, int hour, int minute);

#endif
