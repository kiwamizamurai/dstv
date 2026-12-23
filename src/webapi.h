// The web remote's protocol, free of sockets: reading a request line and writing the state as JSON. Names and titles stay
// Shift-JIS on the wire (as hex), because browsers decode that themselves (TextDecoder("shift_jis")).
#ifndef DSTV_WEBAPI_H
#define DSTV_WEBAPI_H
#include <stddef.h>
#include "app.h"
#include "cc.h"

enum web_kind { WEB_BAD = 0, WEB_PAGE, WEB_STATE, WEB_TUNE, WEB_CAPTION, WEB_SCAN, WEB_NOTFOUND };
typedef struct { enum web_kind kind; unsigned arg; } web_cmd;

// req: the received text; only its first line ("GET /api/tune?ch=41 HTTP/1.1") is read.
web_cmd web_parse_request(const char *req);
// Returns the length written (excluding NUL), or 0 if cap is too small.
size_t web_state_json(const app *a, const cc_screen *cc, char *out, size_t cap);

#endif
