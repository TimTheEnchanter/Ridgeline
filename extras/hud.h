/* SPDX-License-Identifier: MIT */
/* Words and numbers over the picture, made of hardware sprites. An extra: the engine
 * does not need it.
 *
 * Every frame, between two calls:
 *     hud_begin();
 *     hud_text(8, 8, "HELLO", HUD_WHITE);
 *     hud_end();
 *
 * Letters are 6 pixels apart and 8 high. One frame can show 128 letters and sprites.
 * Small letters are shown as capitals. */
#ifndef HUD_H
#define HUD_H
#include "ridgeline.h"

enum { HUD_WHITE, HUD_GOLD, HUD_RED, HUD_GREEN };       /* sprite palettes 0 to 3 */

void hud_init(void);                                    /* after rl_init */
void hud_vblank(void);                                  /* in the VBlank interrupt; gba.c does it */
void hud_begin(void);
void hud_end(void);                                     /* shown at the next VBlank */

int  hud_text(int x, int y, const char *words, int colour);     /* returns the x after it */
void hud_centred(int y, const char *words, int colour);
int  hud_number(int x, int y, unsigned number, int digits, int colour);    /* at least so many digits */

/* A sprite of your own: the three attributes, as the hardware has them. Its tiles go
 * from HUD_FREE_TILE to 1023, and palettes 4 to 15 are free. */
#define HUD_FREE_TILE 576
void hud_sprite(int attribute0, int attribute1, int attribute2);
#endif
