#include "check.h"
#include "../src/chlist.h"

int main(void)
{
    chlist l; chlist_init(&l);
    CHECK_INT(l.last_ch, CH_MIN);
    CHECK_INT(chlist_add(&l, 41, 172), 0); CHECK_INT(chlist_add(&l, 32, 143), 0); CHECK_INT(chlist_add(&l, 37, 129), 0); CHECK_INT(chlist_add(&l, 18, 129), 0);
    CHECK_INT(chlist_add(&l, 12, 100), -1); CHECK_INT(chlist_add(&l, 63, 100), -1);   // outside 13..62
    l.sort = SORT_BY_LEVEL; chlist_sort(&l);
    CHECK_INT(l.e[0].ch, 41); CHECK_INT(l.e[1].ch, 32);
    CHECK_INT(l.e[2].ch, 37); CHECK_INT(l.e[3].ch, 18);          // equal levels keep their order (stable)
    l.sort = SORT_BY_CHANNEL; chlist_sort(&l);
    CHECK_INT(l.e[0].ch, 18); CHECK_INT(l.e[3].ch, 41);
    CHECK_INT(chlist_find(&l, 37), 2); CHECK_INT(chlist_find(&l, 99), -1);
    // zapping wraps in both directions; an unknown current channel starts at the top
    CHECK_INT(chlist_step(&l, 41, 1), 18); CHECK_INT(chlist_step(&l, 18, 0), 41); CHECK_INT(chlist_step(&l, 32, 1), 37);
    CHECK_INT(chlist_step(&l, 57, 1), 18);
    chlist empty; chlist_init(&empty); CHECK_INT(chlist_step(&empty, 41, 1), -1);
    // filling it up
    chlist f; chlist_init(&f); for (unsigned i = 0; i < CHLIST_MAX; i++) CHECK_INT(chlist_add(&f, 13 + (i % 50), i), 0);
    CHECK_INT(chlist_add(&f, 32, 1), -1);
    chlist_remove_last(&f); CHECK_INT(f.n, CHLIST_MAX - 1);

    // cache round trip
    l.last_ch = 32; l.network_id[32] = 1001; l.network_id[41] = 1002; l.sort = SORT_BY_CHANNEL;
    char buf[1024]; size_t n = chlist_serialize(&l, buf, sizeof buf); CHECK(n > 0);
    chlist r; CHECK_INT(chlist_parse(&r, buf), 4);
    CHECK_INT(r.last_ch, 32); CHECK_INT(r.sort, SORT_BY_CHANNEL); CHECK_INT(r.network_id[32], 1001); CHECK_INT(r.network_id[41], 1002);
    CHECK_INT(r.e[0].ch, 18); CHECK_INT(r.e[3].ch, 41);
    // serializing into a buffer that is too small never overruns
    char tiny[16]; size_t t = chlist_serialize(&l, tiny, sizeof tiny); CHECK(t < sizeof tiny);
    // damaged cache files: garbage, out-of-range channels, no trailing newline
    CHECK_INT(chlist_parse(&r, "garbage\nch 99 1 1\nch x y z\n"), 0);
    CHECK_INT(r.last_ch, CH_MIN);
    CHECK_INT(chlist_parse(&r, "last 99 0\nch 30 100 5"), 1); CHECK_INT(r.last_ch, CH_MIN); CHECK_INT(r.network_id[30], 5);
    // names are stored as hex (they are Shift-JIS bytes) and survive the round trip
    { chlist n; chlist_init(&n); chlist_add(&n, 52, 130); chlist_add(&n, 53, 120);
      n.network_id[52] = 7; n.network_id[53] = 8; memcpy(n.name[52], "\x83\x65\x83\x58 X", 6); n.name[53][0] = 0;
      char b[512]; size_t k = chlist_serialize(&n, b, sizeof b); CHECK(k > 0);
      chlist q; CHECK_INT(chlist_parse(&q, b), 2); CHECK_STR(q.name[52], "\x83\x65\x83\x58 X"); CHECK_STR(q.name[53], "");
      // damaged name lines: odd hex, non-hex, over-long, missing
      CHECK_INT(chlist_parse(&q, "ch 52 130 7\nname 52 zz\n"), 1); CHECK_STR(q.name[52], "");
      CHECK_INT(chlist_parse(&q, "ch 52 130 7\nname 52 4\n"), 1); CHECK_STR(q.name[52], "");
      CHECK_INT(chlist_parse(&q, "ch 52 130 7\nname 52 41424344454647484950515253545556575859606162636465666768697071727374\n"), 1);
      CHECK(strlen((const char *)q.name[52]) < CH_NAME_LEN);
      CHECK_INT(chlist_parse(&q, "ch 52 130 7\nname 99 4142\nname 52\n"), 1); }
    CHECK_INT(chlist_parse(&r, ""), 0);
    DONE("chlist");
}
