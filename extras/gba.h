/* SPDX-License-Identifier: MIT */
/* Buttons, time and the screen interrupt, for games that use no other library. */
#ifndef GBA_H
#define GBA_H

enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32,
       KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512 };

/* Starts the VBlank interrupt, which shows finished pictures. Call it last, when the
 * map is set and everything else is ready. */
void gba_start(void);

/* The buttons that are down now, such as KEY_A | KEY_UP. */
unsigned gba_keys(void);

/* The buttons that went down since the last call. */
unsigned gba_pressed(void);

/* How many screen frames (60 a second) have gone by since the last call, 1 to 8.
 * Multiply speeds by it, and the game runs equally fast however long drawing takes. */
int gba_ticks(void);

/* A random number from 0 up to, but not including, n. */
int gba_random(int n);
#endif
