/* SPDX-License-Identifier: MIT */
#include "gba.h"
#include "hud.h"
#include "ridgeline.h"
#ifdef WITH_SOUND
#include "sound.h"
#endif

#define REG16(a) (*(volatile rl_u16 *)(a))

static volatile unsigned frames;

/* platform/crt0.s calls this 60 times a second. */
void vblank_handler(void)
{
    frames++;
#ifdef WITH_SOUND
    sound_vblank();                     /* sound first: it cannot wait */
#endif
    rl_vblank();
    hud_vblank();
#ifdef WITH_SOUND
    sound_frame();
#endif
}

void gba_start(void)
{
    REG16(0x04000004) = 8;              /* the screen asks for an interrupt ... */
    REG16(0x04000200) |= 1;             /* ... and the processor listens */
    REG16(0x04000208) = 1;
}

unsigned gba_keys(void) { return ~REG16(0x04000130) & 0x3FF; }

unsigned gba_pressed(void)
{
    static unsigned before;
    const unsigned now = gba_keys(), fresh = now & ~before;
    before = now;
    return fresh;
}

int gba_ticks(void)
{
    static unsigned last;
    unsigned gone;
    while ((gone = frames - last) == 0) {}
    last += gone;
    return gone > 8 ? 8 : (int)gone;
}

int gba_random(int n)
{
    static rl_u32 seed = 12345;
    seed = seed * 1664525 + 1013904223 + frames;
    return (int)((seed >> 16) * (rl_u32)n >> 16);
}
