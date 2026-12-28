/* SPDX-License-Identifier: MIT */
/* How sound shares the machine with Ridgeline.
 *
 * Maxmod must mix every 1/60 second, but drawing one frame takes about three
 * times that. So the mixing happens in the VBlank interrupt, in the middle of
 * whatever is being drawn.
 *
 * That makes it unsafe for the main program to call Maxmod: the interrupt could
 * arrive half-way through. Requests go into a small queue instead, and the
 * interrupt makes the calls.
 *
 * Maxmod uses timer 0 and DMA 1, 2 and 3. Ridgeline uses DMA 0, and DMA 3 only
 * in rl_init, which must therefore come before sound_init. */
#include <maxmod.h>
#include "sound.h"

#define MUSIC_CHANNELS 8
#define MIX_CHANNELS   12       /* the other four are for effects */
#define SAMPLES        224      /* a 60th of a second at 13 kHz */
#define EWRAM          __attribute__((section(".sbss"), aligned(4)))

extern const unsigned char soundbank[];

static unsigned char module_state[MUSIC_CHANNELS * 40] EWRAM;
static unsigned char active_state[MIX_CHANNELS * 28] EWRAM;
static unsigned char mixer_state[MIX_CHANNELS * 24] EWRAM;
static unsigned char wave[SAMPLES * 4] EWRAM;
static unsigned mixing[SAMPLES];                /* in IWRAM, for speed */

#define QUEUE 8
static mm_sound_effect queue[QUEUE] EWRAM;
static volatile unsigned queued, taken;
static volatile int wanted = -1;
static int playing = -1, loudness;

void sound_init(void)
{
    static mm_gba_system system;
    system.mixing_mode = MM_MIX_13KHZ;
    system.mod_channel_count = MUSIC_CHANNELS;
    system.mix_channel_count = MIX_CHANNELS;
    system.module_channels = (mm_addr)module_state;
    system.active_channels = (mm_addr)active_state;
    system.mixing_channels = (mm_addr)mixer_state;
    system.mixing_memory = (mm_addr)mixing;
    system.wave_memory = (mm_addr)wave;
    system.soundbank = (mm_addr)soundbank;
    mmInit(&system);
}

void sound_vblank(void) { mmVBlank(); }

void sound_frame(void)
{
    /* Music fades out over a second before the next tune starts. */
    if (playing != wanted) {
        loudness -= 20;
        if (loudness <= 0 || playing < 0) {
            playing = wanted;
            loudness = 1024;
            mmStart((mm_word)playing, MM_PLAY_LOOP);
        }
        mmSetModuleVolume((mm_word)loudness);
    } else if (loudness < 1024) {
        loudness = 1024;
        mmSetModuleVolume(1024);
    }
    while (taken != queued) {
        mmEffectEx(&queue[taken % QUEUE]);
        taken++;
    }
    if (mp_writepos) mmFrame();         /* not set until the second interrupt */
}

void sound_music(int module) { wanted = module; }

void sound_play(int effect, int volume, int panning, int rate)
{
    mm_sound_effect *e = &queue[queued % QUEUE];
    if (queued - taken >= QUEUE || volume < 4) return;
    e->id = (mm_word)effect;
    e->rate = (mm_hword)rate;
    e->handle = 0;
    e->volume = (mm_byte)(volume > 255 ? 255 : volume);
    e->panning = (mm_byte)(panning < 0 ? 0 : panning > 255 ? 255 : panning);
    __asm__ volatile("" ::: "memory");          /* fill it in before counting it */
    queued++;
}

void sound_play_at(int effect, rl_s32 x, rl_s32 y, int volume, const rl_camera *ear)
{
    const int dx = rl_offset(ear->x, x) >> 16, dy = rl_offset(ear->y, y) >> 16;
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    const int far = ax > ay ? ax + ay / 2 : ay + ax / 2;
    const int side = (dx * rl_cos(ear->yaw) + dy * rl_sin(ear->yaw)) >> 14;
    sound_play(effect, volume * 48 / (48 + far), 128 + side * 100 / (far + 8), 1024);
}
