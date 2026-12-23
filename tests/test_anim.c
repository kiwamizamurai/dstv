#include "check.h"
#include "../src/anim.h"

int main(void)
{
    CHECK(anim_ease_out(0) == 0);
    CHECK(anim_ease_out(256) == 256);
    CHECK(anim_ease_out(-50) == 0 && anim_ease_out(900) == 256);
    int prev = -1;
    for (int t = 0; t <= 256; t++) { int v = anim_ease_out(t); CHECK(v >= prev && v >= 0 && v <= 256); prev = v; }
    CHECK(anim_ease_out(128) > 128);                       // ease-out is ahead of linear at the half way point

    CHECK(anim_approach(0, 100, 30) == 30);
    CHECK(anim_approach(90, 100, 30) == 100);
    CHECK(anim_approach(100, 0, 30) == 70);
    CHECK(anim_approach(10, 0, 30) == 0);
    CHECK(anim_approach(5, 5, 30) == 5);

    CHECK(anim_mix555(0x8000, 0xffff, 0) == 0x8000);
    CHECK(anim_mix555(0x8000, 0xffff, 256) == 0xffff);
    CHECK(anim_mix555(0x8000 | 31, 0x8000 | (31 << 5), 128) == (0x8000 | 16 | (15 << 5)));   // red to green, halfway (the falling channel rounds up)
    CHECK((anim_mix555(0x1234, 0x5678, 77) & 0x8000) != 0);

    anim_press p = { 0 };
    anim_press_step(&p, 1); CHECK(p.level == 128);
    anim_press_step(&p, 1); anim_press_step(&p, 1); CHECK(p.level == 256);
    anim_press_step(&p, 0); CHECK(p.level == 216);
    for (int i = 0; i < 10; i++) anim_press_step(&p, 0);
    CHECK(p.level == 0);
    DONE("anim");
}
