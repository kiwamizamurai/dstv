// The list of receivable channels, its ordering and its on-card cache format.
#ifndef DSTV_CHLIST_H
#define DSTV_CHLIST_H
#include <stddef.h>

#define CHLIST_MAX 50
#define CH_MIN 13
#define CH_MAX 62
#define CH_SLOTS 64   // indexable physical channel numbers
#define CH_NAME_LEN 32

enum chlist_sort { SORT_BY_LEVEL = 0, SORT_BY_CHANNEL = 1 };

typedef struct { unsigned ch, level; } chlist_entry;

typedef struct {
    chlist_entry e[CHLIST_MAX];
    unsigned n;
    enum chlist_sort sort;
    unsigned last_ch;                      // channel being watched when the list was saved
    unsigned network_id[CH_SLOTS];         // 0 = not learned yet
    unsigned char name[CH_SLOTS][CH_NAME_LEN];   // network name from the broadcast (Shift-JIS), "" = unknown
} chlist;

void chlist_init(chlist *l);
int chlist_add(chlist *l, unsigned ch, unsigned level);      // 0 on success, -1 if full or out of range
void chlist_remove_last(chlist *l);
void chlist_sort(chlist *l);                                   // stable, by l->sort
int chlist_find(const chlist *l, unsigned ch);                 // index or -1
int chlist_step(const chlist *l, unsigned current_ch, int forward);   // next/previous channel in the list (wraps); -1 if empty

// Text cache: "last <ch> <sort>\n", then per channel "ch <ch> <level> <network id>\n" and optionally "name <ch> <hex of the name>\n".
size_t chlist_serialize(const chlist *l, char *out, size_t cap);   // returns length (excluding NUL)
int chlist_parse(chlist *l, const char *text);                     // returns number of channels read

#endif
