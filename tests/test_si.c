#include "check.h"
#include "../src/si.h"
#include <stdlib.h>

#define BCD(v) ((uint8_t)((((v) / 10) << 4) | ((v) % 10)))

// Builds a mailbox reply with one EIT[p/f] section per (id, hh, mm, dur_h, dur_m, title) entry.
typedef struct { unsigned id; int h, m, dh, dm; const char *sjis; } ev_spec;

static size_t put_section(uint8_t *b, unsigned svc, unsigned onid, int sec_no, const ev_spec *ev, int nev)
{
    uint8_t *s = b; size_t o = 0;
    s[o++] = 0x4e; s[o++] = 0; s[o++] = 0;   // table id, length (patched)
    s[o++] = svc >> 8; s[o++] = svc & 255; s[o++] = 0xc1; s[o++] = sec_no; s[o++] = 1;
    s[o++] = 0x40; s[o++] = 0x03; s[o++] = onid >> 8; s[o++] = onid & 255; s[o++] = 0; s[o++] = 0x4e;
    for (int i = 0; i < nev; i++) {
        size_t nl = strlen(ev[i].sjis);
        s[o++] = ev[i].id >> 8; s[o++] = ev[i].id & 255;
        s[o++] = 0xe9; s[o++] = 0x62;                        // MJD 59746
        s[o++] = BCD(ev[i].h); s[o++] = BCD(ev[i].m); s[o++] = 0;
        s[o++] = BCD(ev[i].dh); s[o++] = BCD(ev[i].dm); s[o++] = 0;
        size_t dl = 2 + 3 + 1 + nl + 1;                      // short_event: tag, len, lang(3), name_len, name, text_len
        s[o++] = 0x80 | (dl >> 8); s[o++] = dl & 255;
        s[o++] = 0x4d; s[o++] = (uint8_t)(dl - 2); s[o++] = 'j'; s[o++] = 'p'; s[o++] = 'n';
        s[o++] = (uint8_t)nl; memcpy(s + o, ev[i].sjis, nl); o += nl; s[o++] = 0;
    }
    o += 4;                                                  // CRC (not checked)
    size_t sl = o - 3; s[1] = 0xf0 | (sl >> 8); s[2] = sl & 255;
    return o;
}

int main(void)
{
    CHECK_INT(si_bcd(0x59), 59); CHECK_INT(si_bcd(0x07), 7); CHECK_INT(si_bcd(0x00), 0);
    int y, m, d;
    si_mjd_to_date(45218, &y, &m, &d); CHECK_INT(y, 1982); CHECK_INT(m, 9); CHECK_INT(d, 6);       // ETSI EN 300 468 annex C example
    si_mjd_to_date(59580, &y, &m, &d); CHECK_INT(y, 2022); CHECK_INT(m, 1); CHECK_INT(d, 1);
    si_mjd_to_date(59640, &y, &m, &d); CHECK_INT(y, 2022); CHECK_INT(m, 3); CHECK_INT(d, 2);

    // TOT: 5 header bytes, table 0x73, MJD at 8..9, BCD time at 10..12
    uint8_t tot[19] = { 0x34, 0x05, 0, 0x13, 0x20, 0x73, 0x70, 0x0c, 0xe9, 0x62, 0x15, 0x32, 0x41, 0 };
    si_time t; CHECK_INT(si_parse_tot(tot, sizeof tot, &t), 0);
    CHECK_INT(t.hour, 15); CHECK_INT(t.minute, 32); CHECK_INT(t.year, 2022); CHECK_INT(t.month, 6); CHECK_INT(t.day, 16);   // MJD 0xe962 = 59746
    tot[5] = 0x70; CHECK_INT(si_parse_tot(tot, sizeof tot, &t), -1);
    CHECK_INT(si_parse_tot(tot, 5, &t), -1);

    // EIT with three sections out of order: later events first, as the chip delivers them
    uint8_t msg[1024] = { 0x44, 0x05, 0, 0, 0 }; size_t o = SI_MSG_HDR;
    ev_spec later[] = { { 3, 22, 45, 1, 0, "\x1b\x2a\x31" "\xa2" "\xa4" }, { 4, 23, 45, 0, 5, "N" } };
    ev_spec pres[] = { { 1, 21, 0, 1, 0, "\x0e" "A" "\x0f" "\xa2" } };
    ev_spec foll[] = { { 2, 22, 0, 0, 45, "B" } };
    o += put_section(msg + o, 0x0100, 0x4001, 2, later, 2);
    o += put_section(msg + o, 0x0100, 0x4001, 0, pres, 1);
    o += put_section(msg + o, 0x0100, 0x4001, 1, foll, 1);
    si_eit e; CHECK_INT(si_parse_eit(msg, o, &e), 0);
    CHECK_INT(e.n, 4); CHECK_INT(e.service_id, 0x0100); CHECK_INT(e.network_id, 0x4001);
    CHECK_INT(e.ev[0].id, 1); CHECK_INT(e.ev[1].id, 2); CHECK_INT(e.ev[2].id, 3); CHECK_INT(e.ev[3].id, 4);   // sorted by start time
    CHECK_INT(e.ev[0].start_h, 21); CHECK_INT(e.ev[0].end_h, 22); CHECK_INT(e.ev[0].end_m, 0);
    CHECK_INT(e.ev[1].end_h, 22); CHECK_INT(e.ev[1].end_m, 45);
    CHECK_INT(e.ev[3].end_h, 23); CHECK_INT(e.ev[3].end_m, 50);
    CHECK_STR(e.ev[0].title, "A\x82\xa0"); CHECK_STR(e.ev[2].title, "\x83\x41\x83\x43");   // titles are ARIB text on the wire, Shift-JIS after parsing
    // "now": inside, on the boundary, before the first event, and across midnight
    CHECK_INT(si_now_index(&e, 21, 30), 0); CHECK_INT(si_now_index(&e, 22, 0), 1); CHECK_INT(si_now_index(&e, 22, 44), 1);
    CHECK_INT(si_now_index(&e, 12, 0), -1);

    // duplicate event ids are kept once
    o = SI_MSG_HDR; o += put_section(msg + o, 1, 2, 0, pres, 1); o += put_section(msg + o, 1, 2, 1, pres, 1);
    CHECK_INT(si_parse_eit(msg, o, &e), 0); CHECK_INT(e.n, 1);

    // hostile input: truncated message, bad lengths, wrong table
    o = SI_MSG_HDR; o += put_section(msg + o, 1, 2, 0, pres, 1);
    for (size_t cut = 0; cut < o; cut++) { si_eit x; (void)si_parse_eit(msg, cut, &x); }   // must not crash or read past `cut`
    msg[SI_MSG_HDR + 1] = 0xff; msg[SI_MSG_HDR + 2] = 0xff;
    CHECK_INT(si_parse_eit(msg, o, &e), -1);
    msg[SI_MSG_HDR] = 0x73; CHECK_INT(si_parse_eit(msg, o, &e), -1);
    // NIT: network id and the network-name descriptor, after another descriptor that must be skipped
    {
        uint8_t n[128] = { 0x34, 0x05, 0, 0x30, 0x04 }; size_t o = SI_MSG_HDR;
        const uint8_t name[] = { 0x0e, 'T', 'E', 'S', 'T', 'N', 'E', 'T' };
        size_t dl = 4 + 2 + sizeof name;                       // skipped descriptor (4) + name descriptor
        size_t sl = 2 + 3 + 2 + dl + 2 + 4;
        n[o++] = 0x40; n[o++] = (uint8_t)(0xf0 | (sl >> 8)); n[o++] = (uint8_t)sl; n[o++] = 0x40; n[o++] = 0x02;
        n[o++] = 0xc1; n[o++] = 0; n[o++] = 0; n[o++] = (uint8_t)(0xf0 | (dl >> 8)); n[o++] = (uint8_t)dl;
        n[o++] = 0xfe; n[o++] = 2; n[o++] = 3; n[o++] = 1;       // another descriptor
        n[o++] = 0x40; n[o++] = sizeof name; memcpy(n + o, name, sizeof name); o += sizeof name;
        n[o++] = 0xf0; n[o++] = 0; o += 4;                       // empty TS loop, CRC
        si_nit nit; CHECK_INT(si_parse_nit(n, o, &nit), 0);
        CHECK_INT(nit.network_id, 0x4002); CHECK_STR(nit.name, "TESTNET");
        CHECK_INT(si_parse_nit(n, o - 8, &nit), -1);            // truncated: section runs past the message
        for (size_t cut = 0; cut < o; cut++) { si_nit x; (void)si_parse_nit(n, cut, &x); }
        n[SI_MSG_HDR] = 0x4e; CHECK_INT(si_parse_nit(n, o, &nit), -1);   // not a NIT
        n[SI_MSG_HDR] = 0x40; n[SI_MSG_HDR + 8] = 0xff; n[SI_MSG_HDR + 9] = 0xff; CHECK_INT(si_parse_nit(n, o, &nit), -1);   // descriptor length too large
        // a NIT without a name descriptor yields an empty name
        uint8_t e[64] = { 0, 0, 0, 0, 0, 0x40, 0xf0, 12, 0x40, 0x02, 0xc1, 0, 0, 0xf0, 0, 0xf0, 0, 0, 0, 0, 0 };
        CHECK_INT(si_parse_nit(e, sizeof e, &nit), 0); CHECK_STR(nit.name, "");
    }
    DONE("si");
}
