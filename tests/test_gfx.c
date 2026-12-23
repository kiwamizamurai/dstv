#include "check.h"
#include "../src/gfx.h"

enum { W = 40, H = 30 };
static uint16_t buf[W * H];
static gfx_surface S = { buf, W, H };
static void clear(void) { for (int i = 0; i < W * H; i++) buf[i] = 0x8000; }
static int count(uint16_t c) { int n = 0; for (int i = 0; i < W * H; i++) n += buf[i] == c; return n; }
static uint16_t at(int x, int y) { return buf[y * W + x]; }

int main(void)
{
    const uint16_t C = 0xffff;
    clear(); gfx_rect(&S, 2, 3, 5, 4, C); CHECK_INT(count(C), 20); CHECK(at(2, 3) == C && at(6, 6) == C && at(7, 6) != C);
    clear(); gfx_rect(&S, -5, -5, 10, 10, C); CHECK_INT(count(C), 25);                       // clipped at the top-left
    clear(); gfx_rect(&S, 35, 25, 20, 20, C); CHECK_INT(count(C), 25);                       // clipped at the bottom-right
    clear(); gfx_rect(&S, 100, 100, 5, 5, C); CHECK_INT(count(C), 0);

    clear(); gfx_round_rect(&S, 4, 4, 20, 14, 5, C);
    CHECK(at(4, 4) != C && at(23, 4) != C && at(4, 17) != C && at(23, 17) != C);              // corners are cut
    CHECK(at(14, 4) == C && at(4, 11) == C && at(23, 11) == C && at(14, 17) == C);            // edges are full
    CHECK(count(C) < 20 * 14 && count(C) > 20 * 14 - 4 * 25);
    clear(); gfx_round_rect(&S, 0, 0, 10, 10, 99, C); CHECK(count(C) > 60 && count(C) <= 100);   // radius larger than the box is limited
    clear(); gfx_round_rect(&S, 0, 0, 10, 10, 0, C); CHECK_INT(count(C), 100);

    clear(); gfx_disc(&S, 20, 15, 8, C);
    CHECK(at(20, 15) == C && at(28, 15) == C && at(12, 15) == C && at(20, 7) == C && at(20, 23) == C && at(29, 15) != C);
    int area = count(C); CHECK(area > 190 && area < 215);                                      // pi * 8 * 8 = 201
    clear(); gfx_disc(&S, 0, 0, 5, C); CHECK(count(C) > 20);                                   // off the edge: clipped, no crash

    clear(); gfx_ring(&S, 20, 15, 10, 3, C);
    CHECK(at(20, 15) != C && at(30, 15) == C && at(28, 15) == C && at(27, 15) != C);
    clear(); gfx_ring(&S, 20, 15, 4, 9, C); CHECK(at(20, 15) == C);                            // thicker than the radius = a disc

    clear(); gfx_line(&S, 2, 2, 12, 2, C); CHECK_INT(count(C), 11);
    clear(); gfx_line(&S, 2, 2, 12, 12, C); CHECK_INT(count(C), 11); CHECK(at(7, 7) == C);
    clear(); gfx_line(&S, 12, 12, 2, 2, C); CHECK_INT(count(C), 11);
    clear(); gfx_line(&S, 5, 20, 5, 10, C); CHECK_INT(count(C), 11);
    clear(); gfx_line(&S, -50, -50, 100, 100, C); CHECK(count(C) >= 30);

    clear(); gfx_gradient_v(&S, 0, H, 0x8000, 0xffff);
    CHECK(at(0, 0) == 0x8000 && at(5, H - 1) == 0xffff && at(W - 1, 15) == at(0, 15));
    CHECK((at(0, 20) & 31) > (at(0, 10) & 31));
    clear(); gfx_gradient_v(&S, 10, 1, 0x8000, 0xffff); CHECK(at(0, 10) == 0x8000);            // a one row gradient must not divide by zero

    clear(); gfx_rect(&S, 0, 0, W, H, 0x8000 | 20); gfx_fade(&S, 0x8000, 0); CHECK_INT(count(0x8000 | 20), W * H);
    gfx_fade(&S, 0x8000, 256); CHECK_INT(count(0x8000), W * H);
    clear(); gfx_rect(&S, 0, 0, W, H, 0x8000 | 20); gfx_fade(&S, 0x8000, 128); CHECK_INT(at(3, 3) & 31, 10);
    DONE("gfx");
}
