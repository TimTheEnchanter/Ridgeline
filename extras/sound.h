/* SPDX-License-Identifier: MIT */
/* Music and effects for the examples, through Maxmod. Link it with a sound bank
 * from mmutil, and use the numbers in that bank's soundbank.h. See sound.c for why these
 * wrap Maxmod's own calls. */
#ifndef SOUND_H
#define SOUND_H
#include "ridgeline.h"

void sound_init(void);
void sound_vblank(void);        /* first thing in the VBlank interrupt */
void sound_frame(void);         /* last thing in it */

void sound_music(int module);   /* fades over to it; nothing if already playing */
/* volume and panning 0..255; rate 1024 is normal pitch */
void sound_play(int effect, int volume, int panning, int rate);
/* Louder when near, and to the left or right as seen from the camera. */
void sound_play_at(int effect, rl_s32 x, rl_s32 y, int volume, const rl_camera *ear);
#endif
