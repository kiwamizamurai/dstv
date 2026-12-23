// State shared by the controller (main.c) and the views (view.c).
#ifndef DSTV_APP_H
#define DSTV_APP_H
#include "chlist.h"
#include "si.h"

#define LIST_ROWS 6

typedef struct {
    chlist list;
    unsigned watching;          // channel on screen and speakers
    unsigned tuned;             // channel the tuner is set to (differs from `watching` only while scanning)
    unsigned cursor, list_off;  // list selection and first visible row
    int caption_on;             // show the broadcast captions over the picture
    int help;                   // showing the controls help
    int guide;                  // showing the program guide instead of the list
    int have_time; si_time now;
    int have_eit; si_eit eit; int now_idx;
} app;

#endif
