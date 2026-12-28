/* SPDX-License-Identifier: MIT */
/* Everything drawn over or around the world: sprites, text, light, the map. */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "ridgeline.h"
#include "art/sprites.h"

#define REG16(a) (*(volatile rl_u16 *)(a))
#define REG32(a) (*(volatile rl_u32 *)(a))
#define EWRAM __attribute__((section(".sbss")))

enum { TEXT, ICONS, GOLD, LOCKED, DANGER, LOGO };          /* sprite palettes */

void display_init(void);
void display_vblank(void);

void sprites_begin(void);
void sprites_end(void);                                     /* shown at the next VBlank */
void icon(int x, int y, int tile, int palette);
void arrow(int x, int y, rl_u16 angle, int palette);        /* centre; 0 points up */
int  text(int x, int y, const char *s, int palette);        /* returns the x after it */
void text_centred(int y, const char *s, int palette);
int  number(int x, int y, unsigned n, int digits, int palette);
void logo(int x, int y);

/* The light over the valley: 0 to 4 fires burning, 5 the King's red sky, 6 day.
 * It moves there slowly. light_now jumps. */
void light(int level);
void light_now(int level);
void light_step(int dt);
void light_hurt(void);                                      /* a short red flash */

void draw_map(const rl_map *map);                           /* 160x160 at x = 40 */
#endif
