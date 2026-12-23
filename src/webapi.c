#include "webapi.h"
#include <stdio.h>
#include <string.h>

static int starts(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }

web_cmd web_parse_request(const char *req)
{
    web_cmd c = { WEB_BAD, 0 };
    if (!starts(req, "GET ")) return c;
    const char *p = req + 4;
    if (starts(p, "/api/state ")) c.kind = WEB_STATE;
    else if (starts(p, "/api/scan ")) c.kind = WEB_SCAN;
    else if (starts(p, "/api/caption?on=0 ")) { c.kind = WEB_CAPTION; c.arg = 0; }
    else if (starts(p, "/api/caption?on=1 ")) { c.kind = WEB_CAPTION; c.arg = 1; }
    else if (starts(p, "/api/tune?ch=")) {
        p += strlen("/api/tune?ch=");
        unsigned v = 0, digits = 0;
        while (*p >= '0' && *p <= '9' && digits < 4) { v = v * 10 + (unsigned)(*p - '0'); p++; digits++; }
        if (digits && *p == ' ' && v >= CH_MIN && v <= CH_MAX) { c.kind = WEB_TUNE; c.arg = v; }
    } else if (starts(p, "/ ") || starts(p, "/index.html ")) c.kind = WEB_PAGE;
    else c.kind = WEB_NOTFOUND;
    return c;
}

typedef struct { char *p; size_t cap, n; int ok; } w;
static void put(w *o, const char *fmt, unsigned a, unsigned b, unsigned c, unsigned d)
{
    if (!o->ok) return;
    int k = snprintf(o->p + o->n, o->cap - o->n, fmt, a, b, c, d);
    if (k < 0 || (size_t)k >= o->cap - o->n) o->ok = 0; else o->n += (size_t)k;
}
static void hex(w *o, const unsigned char *s, size_t max)
{
    put(o, "\"", 0, 0, 0, 0);
    for (size_t i = 0; i < max && s[i]; i++) put(o, "%02x", s[i], 0, 0, 0);
    put(o, "\"", 0, 0, 0, 0);
}

size_t web_state_json(const app *a, const cc_screen *cc, char *out, size_t cap)
{
    w o = { out, cap, 0, cap > 0 };
    put(&o, "{\"w\":%u,\"cap\":%u,\"now\":%u,", a->watching, a->caption_on ? 1 : 0, a->have_eit ? (unsigned)(a->now_idx + 1) : 0, 0);
    if (a->have_time) put(&o, "\"t\":\"%02u:%02u\",", (unsigned)a->now.hour, (unsigned)a->now.minute, 0, 0);
    put(&o, "\"l\":[", 0, 0, 0, 0);
    for (unsigned i = 0; i < a->list.n; i++) {
        unsigned ch = a->list.e[i].ch;
        put(&o, i ? ",[%u,%u," : "[%u,%u,", ch, a->list.e[i].level, 0, 0);
        hex(&o, ch < CH_SLOTS ? a->list.name[ch] : (const unsigned char *)"", CH_NAME_LEN);
        put(&o, "]", 0, 0, 0, 0);
    }
    put(&o, "],\"p\":[", 0, 0, 0, 0);
    for (int i = 0; a->have_eit && i < a->eit.n; i++) {
        const si_event *v = &a->eit.ev[i];
        put(&o, i ? ",[%u,%u,%u," : "[%u,%u,%u,", (unsigned)v->start_h, (unsigned)v->start_m, (unsigned)v->end_h, 0);
        put(&o, "%u,", (unsigned)v->end_m, 0, 0, 0);
        hex(&o, v->title, SI_TITLE_LEN);
        put(&o, "]", 0, 0, 0, 0);
    }
    put(&o, "],\"cc\":[", 0, 0, 0, 0);
    for (unsigned i = 0; cc && i < cc->n; i++) {
        if (i) put(&o, ",", 0, 0, 0, 0);
        hex(&o, cc->line[i], CC_LINE_BYTES);
    }
    put(&o, "]}", 0, 0, 0, 0);
    if (!o.ok) { if (cap) out[0] = 0; return 0; }
    return o.n;
}
