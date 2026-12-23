// A small web remote: the DS joins the Wi-Fi saved in the console's settings and serves one page on port 80.
// Same-network use only; there is no login. Everything runs from web_poll(), called once per main-loop turn.
#ifndef DSTV_WEB_H
#define DSTV_WEB_H
#include "webapi.h"

void web_start(void);                      // begins joining Wi-Fi in the background; returns at once
// Serves pending connections. Returns 1 and fills *cmd when a request asks the app to act (tune, caption, scan).
int  web_poll(const app *a, const cc_screen *cc, web_cmd *cmd);
const char *web_address(void);             // "192.168.x.y" once connected, else ""
#endif
