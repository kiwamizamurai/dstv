#include "anim.h"

int anim_ease_out(int t)
{
    if (t < 0) t = 0;
    if (t > ANIM_ONE) t = ANIM_ONE;
    int u = ANIM_ONE - t;                               // 1 - (1-t)^3
    return ANIM_ONE - (u * u / ANIM_ONE) * u / ANIM_ONE;
}

int anim_approach(int cur, int target, int step)
{
    if (cur < target) { cur += step; if (cur > target) cur = target; }
    else if (cur > target) { cur -= step; if (cur < target) cur = target; }
    return cur;
}

uint16_t anim_mix555(uint16_t a, uint16_t b, int t)
{
    if (t < 0) t = 0;
    if (t > ANIM_ONE) t = ANIM_ONE;
    unsigned out = 0x8000;
    for (int shift = 0; shift <= 10; shift += 5) {
        int ca = (a >> shift) & 31, cb = (b >> shift) & 31;
        out |= (unsigned)(ca + (cb - ca) * t / ANIM_ONE) << shift;
    }
    return (uint16_t)out;
}

void anim_press_step(anim_press *p, int down)
{
    p->level = anim_approach(p->level, down ? ANIM_ONE : 0, down ? 128 : 40);
}
