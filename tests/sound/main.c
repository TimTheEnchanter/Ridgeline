/* Plays the demo's music, with or without heavy drawing going on. Drawing must
 * not change a single sample; tests/sound/run.py compares recordings. Also
 * measures how much stack is used and how long the interrupt takes. */
#include "ridgeline.h"
#include "highlands.h"
#include "objects.h"
#include "sound.h"
#include "../../examples/flyover/sound/soundbank.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
volatile unsigned sound_mode = 9, sound_worst, sound_total, sound_count, stack_left;
static unsigned memory[40 * 3840 / 4] __attribute__((section(".sbss")));
extern unsigned __bss_end[];

void vblank_handler(void)
{
    unsigned before, after;
    sound_vblank();
    rl_vblank();
    before = REG16(0x04000108);
    sound_frame();
    after = REG16(0x04000108);
    before = (after - before) & 0xFFFF;             /* in 64-cycle units */
    sound_total += before;
    sound_count++;
    if (before > sound_worst) sound_worst = before;
}

int main(void)
{
    unsigned *p, n = 0;
    for (p = __bss_end; p < (unsigned *)__builtin_frame_address(0) - 32; p++) *p = 0x5AFE5AFE;
    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(RL_RGB(7, 13, 25), RL_RGB(23, 25, 28));
    rl_set_changes(memory, sizeof memory);
    REG16(0x0400010A) = 0x81;                       /* timer 2, one count per 64 cycles */
    while (sound_mode == 9) {}
    sound_init();
    sound_music(sound_mode >> 1);
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    for (;;) {
        if (sound_mode & 1) {
            rl_camera c = { RL_FIX(n * 7 & 1023), RL_FIX(n * 3 & 1023), 0, (rl_u16)(n * 500), 1200, -10 };
            c.height = rl_height(c.x, c.y) + RL_FIX(20);
            if (n % 8 == 0) rl_blast(c.x + rl_sin(c.yaw) * 160, c.y - rl_cos(c.yaw) * 160, c.height, 8, 29);
            rl_render(&c);
            rl_add_scenery(&objects_scenery);
            rl_show();
            n++;
        }
        for (p = __bss_end; *p == 0x5AFE5AFE; p++) {}
        stack_left = (unsigned)((char *)p - (char *)__bss_end);
    }
}
