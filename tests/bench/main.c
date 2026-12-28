/* Times rl_render from fixed viewpoints; tests/bench/run.py reads the results. */
#include "ridgeline.h"
#include "highlands.h"
#include "objects.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
#define VIEWS 48
#define MODES 10
volatile unsigned bench_cycles[MODES][VIEWS] __attribute__((section(".sbss")));
static unsigned memory[40 * 3840 / 4] __attribute__((section(".sbss")));
volatile unsigned columns = 180;
volatile unsigned bench_done, bench_hold = ~0u;
void vblank_handler(void) { rl_vblank(); }

static unsigned timed(const rl_camera *c, int forest)
{
#define FRAME() (rl_render(c), forest ? rl_add_scenery(&objects_scenery) : (void)0, rl_show())
    FRAME();                            /* settle: the page's sky is now ours */
    FRAME();
    while (REG16(0x04000006) != 100) {} /* let the page flip happen first */
    while (REG16(0x04000006) != 170) {}
    REG16(0x0400010A) = 0; REG16(0x0400010E) = 0;
    REG16(0x04000108) = 0; REG16(0x0400010C) = 0;
    REG16(0x0400010E) = 0x84; REG16(0x0400010A) = 0x80;
    FRAME();
    REG16(0x0400010A) = 0;
    return REG16(0x04000108) | (unsigned)REG16(0x0400010C) << 16;
}

int main(void)
{
    static const rl_u8 distance[MODES] = { 8, 6, 8, 6, 8, 8, 8, 8, 8, 8 };
    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(RL_RGB(7, 13, 25), RL_RGB(23, 25, 28));
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    for (int m = 0; m < MODES; m++) {
        rl_set_distance(distance[m]);
        rl_set_object_detail(m == 6 || m == 7 ? 6 : 7, columns);
        if (m == 8) rl_set_changes(memory, sizeof memory);
        for (int i = 0; i < VIEWS; i++) {
            rl_camera c = { RL_FIX((i * 389) & 1023), RL_FIX((i * 211 + 77) & 1023), 0,
                            (rl_u16)(i * 11003), (rl_s16)((i % 5 - 2) * 800), (rl_s16)(i % 3 * -12) };
            c.height = rl_height(c.x, c.y) + (m < 2 || m == 4 || m == 6 || m == 8 ? RL_FIX(60) : RL_FIX(9));
            if (m >= 8) {                           /* ten craters across the view */
                rl_restore_ground();
                c.height = rl_height(c.x, c.y) + (m == 8 ? RL_FIX(60) : RL_FIX(9));
                for (int k = 0; k < 10; k++) {
                    int z = 20 + k * 18, s = (k * 37 % 50 - 25) * z / 50;
                    rl_s32 x = c.x + rl_sin(c.yaw) * 4 * z + rl_cos(c.yaw) * 4 * s;
                    rl_s32 y = c.y - rl_cos(c.yaw) * 4 * z + rl_sin(c.yaw) * 4 * s;
                    rl_blast(x, y, rl_height(x, y), 7, 29);
                }
            }
            bench_cycles[m][i] = timed(&c, m >= 4);
        }
    }
    bench_done = 1;
    for (;;) {}
}
