/* Shows 60 scenes, each without and then with one solid block standing in the
 * terrain. tests/occlude/run.py works out by brute force what should be seen. */
#include "ridgeline.h"
#include "highlands.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
#define SCENES 60
volatile rl_s32 scene_info[SCENES][8] __attribute__((section(".sbss")));
volatile unsigned scene_go;
void vblank_handler(void) { rl_vblank(); }
#define T8 0,32, 0,32, 0,32, 0,32, 0,32, 0,32, 0,32, 0,32
static const rl_u8 block0[8 * 2 + 8 * 32] = { T8, [16 ... 271] = 1 };
static const rl_u8 block1[4 * 2 + 4 * 16] = { 0,16, 0,16, 0,16, 0,16, [8 ... 71] = 1 };
static const rl_u8 block2[2 * 2 + 2 * 8] = { 0,8, 0,8, [4 ... 19] = 1 };
static const rl_image block = { 8, 32, 6 << 8, 24 << 8, 0, 87381, 49152, { block0, block1, block2 } };

int main(void)
{
    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(0, 0);
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    for (int n = 0; n < SCENES; n++) {
        rl_camera c = { RL_FIX((n * 389 + 31) & 1023), RL_FIX((n * 211 + 177) & 1023), 0, (rl_u16)(n * 11003),
                        (rl_s16)((n % 5 - 2) * 700), (rl_s16)(n % 3 * -10) };
        int z = 12 + n * 397 % 330, s = (n * 53 % 100 - 50) * z / 80;
        rl_object o = { c.x + rl_sin(c.yaw) * 4 * z + rl_cos(c.yaw) * 4 * s,
                        c.y - rl_cos(c.yaw) * 4 * z + rl_sin(c.yaw) * 4 * s, 0, &block, RL_ON_GROUND };
        c.height = rl_height(c.x, c.y) + RL_FIX(6 + n % 4 * 14);
        for (int with = 0; with < 2; with++) {
            for (int twice = 0; twice < 2; twice++) {
                rl_render(&c);
                if (with) rl_add_objects(&o, 1);
                rl_show();
            }
            scene_info[n][0] = c.x; scene_info[n][1] = c.y; scene_info[n][2] = c.height;
            scene_info[n][3] = c.yaw; scene_info[n][4] = c.roll; scene_info[n][5] = c.pitch;
            scene_info[n][6] = o.x; scene_info[n][7] = o.y;
            while (scene_go < (unsigned)(n * 2 + with + 1)) {}
        }
    }
    for (;;) {}
}
