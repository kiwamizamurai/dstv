#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/plc.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
enum { CH = 1600 };
static double F = 440.0, SR = 48000.0;
static void tone(int16_t *o, unsigned start, unsigned n, double amp) { for (unsigned i = 0; i < n; i++) o[i] = (int16_t)(amp * sin(2 * M_PI * F * (start + i) / SR) + 0.3 * amp * sin(2 * M_PI * 2 * F * (start + i) / SR)); }
static double corr(const int16_t *a, const int16_t *b, unsigned n) { double c = 0, x = 1, y = 1; for (unsigned i = 0; i < n; i++) { c += (double)a[i] * b[i]; x += (double)a[i] * a[i]; y += (double)b[i] * b[i]; } return c / sqrt(x * y); }
static double rms(const int16_t *a, unsigned n) { double s = 0; for (unsigned i = 0; i < n; i++) s += (double)a[i] * a[i]; return sqrt(s / n); }

int main(void)
{
    static int16_t sig[CH * 12], out[CH], good[CH];
    tone(sig, 0, CH * 12, 8000);
    // the pitch search finds the period of a 440 Hz tone (109.09 samples), or a multiple of it
    unsigned lag = plc_find_lag(sig + 0, PLC_HIST);
    double ratio = lag / (SR / F); printf("pitch lag found: %u (%.2f periods)\n", lag, ratio);
    CHECK(lag && fabs(ratio - floor(ratio + 0.5)) < 0.03);   // a whole number of periods of the tone
    CHECK(plc_find_lag(sig, 100) == 0);   // too little history

    plc p; plc_init(&p);
    for (int k = 0; k < 4; k++) { memcpy(good, sig + k * CH, sizeof good); plc_good(&p, good, CH); }
    plc_lost(&p, out, CH);   // chunk 4 missing
    printf("corr with the true continuation: %.3f\n", corr(out, sig + 4 * CH, CH));
    CHECK(corr(out, sig + 4 * CH, CH) > 0.8);                       // follows the true continuation (the fade-out lowers the plain correlation)
    double r = rms(out, CH), rt = rms(sig + 4 * CH, CH);
    CHECK(r > 0.3 * rt && r < 1.05 * rt);                            // it fades out over the chunk, so quieter than the truth but not silent
    CHECK(abs(out[0] - sig[4 * CH]) < 1500);                         // continues from the last real sample (no jump)
    memcpy(good, sig + 5 * CH, sizeof good); int16_t orig5 = good[0]; (void)orig5;
    plc_good(&p, good, CH);   // chunk 5 arrives after the loss: cross-faded start
    CHECK(abs(good[0] - sig[5 * CH]) < 12000);   // starts on the concealed signal, so it may differ from the truth by the fade and a little phase
    CHECK(abs(good[CH - 1] - sig[6 * CH - 1]) == 0);                 // the rest is untouched
    // junction between the concealed chunk's last sample and the first sample of the next: no big jump
    CHECK(abs(good[0] - out[CH - 1]) < 1500);   // a tone's own sample step is about 600: no click

    // a long gap fades to silence
    plc_init(&p);
    for (int k = 0; k < 4; k++) { memcpy(good, sig + k * CH, sizeof good); plc_good(&p, good, CH); }
    double first = 0, last = 0;
    for (int k = 0; k < 8; k++) { plc_lost(&p, out, CH); if (k == 0) first = rms(out, CH); last = rms(out, CH); }
    CHECK(first > 500); CHECK(last < 1.0);

    // silence in, silence out; no history, silence out
    plc_init(&p); plc_lost(&p, out, CH); CHECK(rms(out, CH) == 0);
    plc_init(&p); memset(good, 0, sizeof good); for (int k = 0; k < 3; k++) plc_good(&p, good, CH);
    plc_lost(&p, out, CH); CHECK(rms(out, CH) == 0);

    // noise has no pitch: concealment must stay bounded (no blow-up)
    plc_init(&p); srand(1); for (int k = 0; k < 3; k++) { for (int i = 0; i < CH; i++) good[i] = (int16_t)(rand() % 4000 - 2000); plc_good(&p, good, CH); }
    plc_lost(&p, out, CH); int mx = 0; for (int i = 0; i < CH; i++) if (abs(out[i]) > mx) mx = abs(out[i]);
    CHECK(mx <= 2000);

    // clipped, loud input: no overflow
    plc_init(&p); for (int i = 0; i < CH; i++) good[i] = (i / 50) % 2 ? 32767 : -32768;
    for (int k = 0; k < 3; k++) plc_good(&p, good, CH);
    plc_lost(&p, out, CH); mx = 0; for (int i = 0; i < CH; i++) if (abs(out[i]) > mx) mx = abs(out[i]);
    CHECK(mx <= 32768);
    printf("plc: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
