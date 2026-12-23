// Hardware layer for the DS TV cartridge (NTR-016). All card-slot traffic goes through here.
#ifndef DSTV_TVCARD_H
#define DSTV_TVCARD_H
#include <stddef.h>

int  tv_card_init(void);                                  // 0 on success
enum { TV_ERR_STAGE1 = -100 };   // tv_card_init: the cartridge does not hold the expected stage-1 loader (another version?)
int  tv_up(char *reply, size_t cap);                      // boot the tuner chip (firmware is read from the cartridge)
int  tv_start(unsigned ch, char *reply, size_t cap);
int  tv_tune(unsigned ch);                                // physical channel 13..62
unsigned tv_strength(void);                               // raw signal level 0x00..0xff
void tv_av_setup(void);                                   // audio/video path setup after a tune (includes tv_si_enable)
void tv_si_enable(void);                                  // switch the SI tables on
int  tv_si_fetch(unsigned type, unsigned char *out, int max);   // type 0x20 = TOT, 0x40 = EIT p/f; returns message length or 0
int  tv_cc_fetch(unsigned char *out, int max);                    // polls the data channel (mailbox 1406); returns the reply length or 0 if nothing came
#ifdef DSTV_DEBUG
void tv_last_reply(unsigned *w1, unsigned *w2);                  // first two words of the latest mailbox reply
#endif
void tv_set_overlay(void (*fn)(uint16_t *rgb555));              // called with the 256x192 frame just before it is shown (NULL = none)
void tv_delay_ms(int ms);
void tv_set_idle_hook(void (*fn)(void));   // called once per frame while tv_delay_ms waits (never touches the card itself); NULL removes it
void tv_rom_read(unsigned off, unsigned len, unsigned char *dst);   // raw bytes of the cartridge ROM

void tv_video_init(void);                                 // top screen as a 256x192 RGB555 bitmap
int  tv_video_frame(int show);                            // one frame, 1 if a good frame was read (and shown)

void tv_audio_init(void);
void tv_audio_enable(int on);                             // the interrupt does nothing while disabled
void tv_audio_stop(void);
void tv_audio_start_if_requested(void);
void tv_audio_irq(void);                                  // call from a ~250 Hz timer interrupt
void tv_hold_audio(int on);                               // keep the audio interrupt off the card while the caller owns it
unsigned tv_audio_chunks(void);
unsigned tv_audio_missed(void);
unsigned tv_audio_stale(void);   // reads that returned the previous chunk again (and were dropped)
#ifdef DSTV_AUDDUMP
void tv_audio_dump_start(const char *name);
int tv_audio_dump_flush(void);
#endif
#if defined(DSTV_DEBUG) || defined(DSTV_AUDSTAT)
void tv_audio_debug(char *out, unsigned cap);   // audio polling statistics (debug builds)
#endif

#endif
