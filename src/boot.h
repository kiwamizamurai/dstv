// Start-up animation: a small television on the bottom screen and a pulsing orb on the top screen while the tuner starts.
// It needs neither the cartridge font nor any ROM data, so it can run from the very first moment.
#ifndef DSTV_BOOT_H
#define DSTV_BOOT_H

void boot_start(void);             // switches both screens to bitmaps and draws the first frame
void boot_progress(int percent);   // the bar moves smoothly towards this value
void boot_frame(void);             // advances one frame and draws; also installed as the tuner's idle hook
void boot_finish(void);            // fades the bottom screen out (about a quarter of a second)

#endif
