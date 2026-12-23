#include "chlist.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

void chlist_init(chlist *l) { memset(l, 0, sizeof *l); l->last_ch = CH_MIN; }

int chlist_add(chlist *l, unsigned ch, unsigned level)
{
    if (l->n >= CHLIST_MAX || ch < CH_MIN || ch > CH_MAX) return -1;
    l->e[l->n].ch = ch; l->e[l->n].level = level; l->n++;
    return 0;
}

void chlist_remove_last(chlist *l) { if (l->n) l->n--; }

static int before(const chlist *l, const chlist_entry *a, const chlist_entry *b)
{
    return l->sort == SORT_BY_LEVEL ? a->level > b->level : a->ch < b->ch;
}

void chlist_sort(chlist *l)
{
    for (unsigned i = 1; i < l->n; i++) {   // insertion sort: stable
        chlist_entry x = l->e[i]; unsigned j = i;
        while (j > 0 && before(l, &x, &l->e[j - 1])) { l->e[j] = l->e[j - 1]; j--; }
        l->e[j] = x;
    }
}

int chlist_find(const chlist *l, unsigned ch)
{
    for (unsigned i = 0; i < l->n; i++) if (l->e[i].ch == ch) return (int)i;
    return -1;
}

int chlist_step(const chlist *l, unsigned current_ch, int forward)
{
    if (!l->n) return -1;
    int i = chlist_find(l, current_ch);
    if (i < 0) return (int)l->e[0].ch;
    unsigned k = forward ? ((unsigned)i + 1) % l->n : ((unsigned)i + l->n - 1) % l->n;
    return (int)l->e[k].ch;
}

size_t chlist_serialize(const chlist *l, char *out, size_t cap)
{
    size_t o = 0;
    int w = snprintf(out, cap, "last %u %u\n", l->last_ch, (unsigned)l->sort);
    if (w < 0 || (size_t)w >= cap) return 0;
    o = (size_t)w;
    for (unsigned i = 0; i < l->n; i++) {
        unsigned id = l->e[i].ch < CH_SLOTS ? l->network_id[l->e[i].ch] : 0;
        w = snprintf(out + o, cap - o, "ch %u %u %u\n", l->e[i].ch, l->e[i].level, id);
        if (w < 0 || (size_t)w >= cap - o) break;
        o += (size_t)w;
        if (id && l->e[i].ch < CH_SLOTS && l->name[l->e[i].ch][0]) {
            w = snprintf(out + o, cap - o, "name %u ", l->e[i].ch);
            if (w < 0 || (size_t)w >= cap - o) break;
            o += (size_t)w;
            for (const unsigned char *s = l->name[l->e[i].ch]; *s && o + 3 < cap; s++) o += (size_t)snprintf(out + o, cap - o, "%02x", *s);
            if (o + 2 >= cap) break;
            out[o++] = '\n'; out[o] = 0;
        }
    }
    return o;
}

int chlist_parse(chlist *l, const char *text)
{
    chlist_init(l);
    unsigned a, b, c;
    for (const char *p = text; *p; ) {
        if (sscanf(p, "last %u %u", &a, &b) == 2) {
            if (a >= CH_MIN && a <= CH_MAX) l->last_ch = a;
            l->sort = (b & 1) ? SORT_BY_CHANNEL : SORT_BY_LEVEL;
        } else if (sscanf(p, "ch %u %u %u", &a, &b, &c) == 3) {
            if (chlist_add(l, a, b) == 0) l->network_id[a] = c;
        } else if (sscanf(p, "name %u", &a) == 1 && a < CH_SLOTS) {
            const char *hex = strchr(p, ' '); hex = hex ? strchr(hex + 1, ' ') : NULL;
            size_t k = 0;
            for (hex = hex ? hex + 1 : ""; hex[0] && hex[1] && hex[0] != '\n' && k + 1 < CH_NAME_LEN; hex += 2) {
                unsigned v; char pair[3] = { hex[0], hex[1], 0 };
                if (!isxdigit((unsigned char)hex[0]) || !isxdigit((unsigned char)hex[1]) || sscanf(pair, "%2x", &v) != 1) break;
                l->name[a][k++] = (unsigned char)v;
            }
            l->name[a][k] = 0;
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    chlist_sort(l);
    return (int)l->n;
}
