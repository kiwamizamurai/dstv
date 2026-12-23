#include <stdio.h>
#include <string.h>
#include "../src/webapi.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    CHECK(web_parse_request("GET / HTTP/1.1\r\n").kind == WEB_PAGE);
    CHECK(web_parse_request("GET /api/state HTTP/1.1\r\n").kind == WEB_STATE);
    web_cmd t = web_parse_request("GET /api/tune?ch=41 HTTP/1.1\r\n");
    CHECK(t.kind == WEB_TUNE && t.arg == 41);
    CHECK(web_parse_request("GET /api/tune?ch=99 HTTP/1.1\r\n").kind == WEB_BAD);   // out of range
    CHECK(web_parse_request("GET /api/tune?ch=1x HTTP/1.1\r\n").kind == WEB_BAD);
    CHECK(web_parse_request("GET /api/tune?ch= HTTP/1.1\r\n").kind == WEB_BAD);
    CHECK(web_parse_request("GET /api/tune?ch=12345678 HTTP/1.1\r\n").kind == WEB_BAD);
    web_cmd c = web_parse_request("GET /api/caption?on=1 HTTP/1.1\r\n");
    CHECK(c.kind == WEB_CAPTION && c.arg == 1);
    CHECK(web_parse_request("GET /api/caption?on=0 HTTP/1.1\r\n").arg == 0);
    CHECK(web_parse_request("GET /api/scan HTTP/1.1\r\n").kind == WEB_SCAN);
    CHECK(web_parse_request("GET /nope HTTP/1.1\r\n").kind == WEB_NOTFOUND);
    CHECK(web_parse_request("POST / HTTP/1.1\r\n").kind == WEB_BAD);
    CHECK(web_parse_request("").kind == WEB_BAD);

    static app a; chlist_init(&a.list);
    chlist_add(&a.list, 41, 5); chlist_add(&a.list, 52, 3);
    memcpy(a.list.name[41], "AB", 3);
    a.watching = 41; a.caption_on = 1; a.have_time = 1; a.now.hour = 9; a.now.minute = 5;
    a.have_eit = 1; a.eit.n = 1; a.eit.ev[0].start_h = 9; a.eit.ev[0].start_m = 0; a.eit.ev[0].end_h = 10; a.eit.ev[0].end_m = 30;
    memcpy(a.eit.ev[0].title, "T\x81\x40", 4); a.now_idx = 0;
    cc_screen cc; cc_clear(&cc); cc_apply(&cc, (const uint8_t *)"Z", 1);
    char buf[2048];
    size_t n = web_state_json(&a, &cc, buf, sizeof buf);
    CHECK(n == strlen(buf) && n > 0);
    CHECK(strstr(buf, "\"w\":41") && strstr(buf, "\"cap\":1") && strstr(buf, "\"now\":1"));
    CHECK(strstr(buf, "\"t\":\"09:05\""));
    CHECK(strstr(buf, "[41,5,\"4142\"]"));            // name as hex
    CHECK(strstr(buf, "[52,3,\"\"]"));                 // no name known
    CHECK(strstr(buf, "[9,0,10,30,\"548140\"]"));      // program: times then hex title
    CHECK(strstr(buf, "\"cc\":[\"5a\"]"));
    CHECK(web_state_json(&a, &cc, buf, 40) == 0);      // too small: reports failure, leaves an empty string
    CHECK(buf[0] == 0);
    printf("webapi: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
