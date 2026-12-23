#include "web.h"
#include <dswifi9.h>
#include <nds.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

static const char page[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>DS TV</title><style>"
"body{margin:0;background:#0a1230;color:#eef;font:16px system-ui,sans-serif}main{max-width:480px;margin:auto;padding:12px}"
"h1{font-size:18px;margin:4px 0}.card{background:#14224f;border-radius:12px;padding:10px;margin:8px 0}"
".row{display:flex;justify-content:space-between;align-items:center;padding:10px;border-radius:10px;cursor:pointer}"
".row.on{background:#1d6fd0}.sig{letter-spacing:2px;color:#7cf}.dim{color:#9ab;font-size:14px}"
"button{background:#2a7be4;color:#fff;border:0;border-radius:10px;padding:10px 14px;margin:2px;font-size:15px}"
"#cc{min-height:3em;color:#ffd;white-space:pre-line}</style><main>"
"<h1>DS TV <span id=t class=dim></span></h1>"
"<div class=card><div id=now></div><div id=cc></div>"
"<button onclick=\"api('caption?on='+(S.cap?0:1))\">字幕 入/切</button><button onclick=\"api('scan')\">走査</button></div>"
"<div class=card id=list></div><div class=card id=prog></div></main><script>"
"var S={},D=new TextDecoder('shift_jis');"
"function h(x){var a=new Uint8Array(x.length/2);for(var i=0;i<a.length;i++)a[i]=parseInt(x.substr(i*2,2),16);return D.decode(a)}"
"function api(p){fetch('/api/'+p).then(function(){setTimeout(load,300)})}"
"function z(n){return(n<10?'0':'')+n}"
"function load(){fetch('/api/state').then(function(r){return r.json()}).then(function(s){S=s;"
"t.textContent=s.t||'';var L='';s.l.forEach(function(e){L+='<div class=\"row'+(e[0]==s.w?' on':'')+'\" onclick=\"api(\\'tune?ch='+e[0]+'\\')\"><span>'+e[0]+' '+(h(e[2])||'')+'</span><span class=sig>'+'|'.repeat(Math.min(5,e[1]))+'</span></div>'});"
"list.innerHTML=L;var P='',n=s.now;s.p.forEach(function(e,i){P+='<div class=\"'+(i+1==n?'':'dim')+'\">'+z(e[0])+':'+z(e[1])+'-'+z(e[2])+':'+z(e[3])+' '+h(e[4])+'</div>'});"
"prog.innerHTML=P;now.textContent=s.p[n-1]?h(s.p[n-1][4]):'';cc.textContent=s.cc.map(h).join('\\n')}).catch(function(){})}"
"load();setInterval(load,2500)</script>";

static volatile int wifi_state;   // 0 not started, 1 initializing, 2 init done, 3 failed
static int lsock = -1, csock = -1;
static unsigned conn_tick;
static char rq[512]; static size_t rq_n;
static char resp[6400], body[5600]; static size_t resp_n, resp_off;
static char addr[20];

#ifndef DSTV_DEBUG
static int wifi_thread(void *arg)
{
    (void)arg;
    if (Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY)) { Wifi_AutoConnect(); wifi_state = 2; }
    else wifi_state = 3;
    return 0;
}
#endif

void web_start(void)
{
    if (wifi_state) return;
#ifdef DSTV_DEBUG
    wifi_state = 2;   // the debug link already owns the Wi-Fi connection
#else
    wifi_state = 1;
    if (cothread_create(wifi_thread, NULL, 8 * 1024, COTHREAD_DETACHED) < 0) wifi_thread(NULL);
#endif
}

const char *web_address(void) { return addr; }

static void drop(void) { if (csock >= 0) { close(csock); csock = -1; } rq_n = 0; resp_n = resp_off = 0; }

static void reply(const char *type, const char *data, size_t n, int code)
{
    const char *st = code == 200 ? "200 OK" : (code == 404 ? "404 Not Found" : "400 Bad Request");
    int h = snprintf(resp, sizeof resp, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", st, type, (unsigned)n);
    if ((size_t)h + n > sizeof resp) n = sizeof resp - (size_t)h;
    memcpy(resp + h, data, n); resp_n = (size_t)h + n; resp_off = 0;
}

int web_poll(const app *a, const cc_screen *cc, web_cmd *cmd)
{
    static unsigned n;
    if (wifi_state != 2) return 0;
    if (lsock < 0) {
        if ((n++ & 31) || Wifi_AssocStatus() != ASSOCSTATUS_ASSOCIATED) return 0;
        struct in_addr ip; ip.s_addr = Wifi_GetIP();
        snprintf(addr, sizeof addr, "%s", inet_ntoa(ip));
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return 0;
        struct sockaddr_in sa; memset(&sa, 0, sizeof sa);
        sa.sin_family = AF_INET; sa.sin_port = htons(80); sa.sin_addr.s_addr = INADDR_ANY;
        if (bind(s, (struct sockaddr *)&sa, sizeof sa) < 0 || listen(s, 2) < 0) { close(s); return 0; }
        fcntl(s, F_SETFL, O_NONBLOCK);
        lsock = s;
        return 0;
    }
    if (csock < 0) {
        int c = accept(lsock, NULL, NULL);
        if (c < 0) return 0;
        fcntl(c, F_SETFL, O_NONBLOCK);
        csock = c; rq_n = 0; resp_n = resp_off = 0; conn_tick = 0;
        return 0;
    }
    if (++conn_tick > 300) { drop(); return 0; }   // a client that stalls is dropped after a few seconds
    if (!resp_n) {
        int r = recv(csock, rq + rq_n, sizeof rq - 1 - rq_n, 0);
        if (r == 0) { drop(); return 0; }
        if (r < 0) { if (errno != EAGAIN && errno != EWOULDBLOCK) drop(); return 0; }
        rq_n += (size_t)r; rq[rq_n] = 0;
        if (!strstr(rq, "\r\n") && rq_n < sizeof rq - 1) return 0;   // wait for the request line
        web_cmd c = web_parse_request(rq);
        int act = 0;
        switch (c.kind) {
        case WEB_PAGE: reply("text/html; charset=utf-8", page, sizeof page - 1, 200); break;
        case WEB_STATE: { size_t k = web_state_json(a, cc, body, sizeof body); reply("application/json", body, k, k ? 200 : 400); break; }
        case WEB_TUNE: case WEB_CAPTION: case WEB_SCAN: reply("text/plain", "ok", 2, 200); *cmd = c; act = 1; break;
        case WEB_NOTFOUND: reply("text/plain", "not found", 9, 404); break;
        default: reply("text/plain", "bad request", 11, 400); break;
        }
        return act;
    }
    int s = send(csock, resp + resp_off, resp_n - resp_off, 0);
    if (s > 0) resp_off += (size_t)s;
    if (resp_off >= resp_n || (s < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) drop();
    return 0;
}
