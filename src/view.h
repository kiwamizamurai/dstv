// Drawing of the bottom-screen views, plus the small animation state they need (button presses, cursor glide, fades).
// Drawing reads the app state and never changes it.
#ifndef DSTV_VIEW_H
#define DSTV_VIEW_H
#include "app.h"
#include "cc.h"

typedef struct { unsigned signal, frames, audio_chunks, audio_missed; } stats;

void view_list(const app *a, const stats *s);
void view_guide(const app *a);
void view_scan(unsigned ch, unsigned found);
// Darkens the bottom of the 256x192 top-screen frame and writes the caption lines on it.
void view_caption_overlay(uint16_t *frame, const cc_screen *cc);

// Touch layout shared with the controller.
enum { VIEW_PROGRAM_TOP = 26, VIEW_LIST_HEADER_TOP = 62, VIEW_ROWS_TOP = 78, VIEW_ROW_H = 14, VIEW_BUTTONS_TOP = 164,
       VIEW_SCAN_BTN_W = 65, VIEW_SORT_BTN_W = 127, VIEW_CAPTION_BTN_W = 189 };
enum { VIEW_BTN_SCAN, VIEW_BTN_SORT, VIEW_BTN_CAPTION, VIEW_BTN_HELP, VIEW_BTN_COUNT };

void view_help(const char *address);   // address: the web remote's IP, or ""   // the controls, as a screen
int  view_button_at(int px, int py);   // which bottom button a touch point is on, or -1
void view_press(int button);           // the button that is being held down right now, or -1
void view_fade_in(void);               // start the fade-in that follows a channel change
int  view_tick(const app *a);          // advances the animations one frame; returns 1 while the screen has to be redrawn
void view_debug_text(const char *s);   // debug builds: a line of text drawn over the bottom of the list ("" removes it)
void view_busy(const app *a);          // the list dimmed with a spinner, shown while the tuner settles (touches no hardware)

#endif
