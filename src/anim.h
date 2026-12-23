// Small fixed-point animation helpers (no hardware access). Progress values run 0..256.
#ifndef DSTV_ANIM_H
#define DSTV_ANIM_H
#include <stdint.h>

#define ANIM_ONE 256

int anim_ease_out(int t);                              // cubic ease-out, 0..256 -> 0..256 (input is clamped)
int anim_approach(int cur, int target, int step);      // moves cur towards target by at most step
uint16_t anim_mix555(uint16_t a, uint16_t b, int t);   // blends two RGB555 colours; t = 0 gives a, 256 gives b

// Press feedback of a button: sinks fast when touched, recovers more slowly.
typedef struct { int level; } anim_press;
void anim_press_step(anim_press *p, int down);

#endif
