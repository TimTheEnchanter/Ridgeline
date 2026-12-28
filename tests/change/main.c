/* Changes the ground in many places, then shows 60 scenes. Built twice: BAKED
 * leaves the changes out and expects them in the map. Both must look the same. */
#include "ridgeline.h"
#include "highlands.h"
#include "objects.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
#define SCENES 60
#define SITES 24
volatile unsigned scene_go, change_blocks, change_failed, overfill_done, change_cycles[SITES];
unsigned memory[48 * 3840 / 4] __attribute__((section(".sbss")));
void vblank_handler(void) { rl_vblank(); }

static void mound(rl_texel *t, int dx, int dy, void *data)
{
    int up = 20 - (dx * dx + dy * dy) / 5;
    if (up > 0) { t->height = (rl_u8)(t->height + up); t->colour = *(rl_u8 *)data; }
}

int main(void)
{
    rl_u8 colour;
    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(0, 0);
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
#ifndef BAKED
    change_blocks = rl_set_changes(memory, sizeof memory);
    colour = rl_find_colour(RL_RGB(28, 20, 8));
    for (int i = 0; i < SITES; i++) {
        /* Spread over an area that crosses the map's edges. */
        rl_s32 x = RL_FIX((i * 67 % 200 - 100) & 1023), y = RL_FIX((i * 119 % 200 - 100) & 1023);
        REG16(0x0400010A) = 0; REG16(0x0400010E) = 0; REG16(0x04000108) = 0; REG16(0x0400010C) = 0;
        REG16(0x0400010E) = 0x84; REG16(0x0400010A) = 0x80;
        if (i % 6 == 5) change_failed += !rl_shape(x, y, 10, mound, &colour);
        else change_failed += !rl_blast(x, y, rl_height(x, y), 3 + i % 9, 24);
        REG16(0x0400010A) = 0;
        change_cycles[i] = REG16(0x04000108) | (unsigned)REG16(0x0400010C) << 16;
    }
    /* Fill the memory several times over, so that blocks are given up; then put
     * everything back and make the changes that the pictures are checked with. */
    if (scene_go == 1000) {
        for (int i = 0; i < 400; i++) {
            rl_s32 x = RL_FIX(i * 389 & 1023), y = RL_FIX(i * 211 & 1023);
            if (i % 8 == 0) {
                rl_camera c = { x, y, RL_FIX(200), (rl_u16)(i * 700), 0, 0 };
                rl_render(&c);
                rl_show();
            }
            overfill_done += rl_blast(x, y, rl_height(x, y), 3 + i % 20, 24);
        }
        for (;;) {}
    }
#else
    (void)mound; (void)colour;
#endif
    for (int n = 0; n < SCENES; n++) {
        rl_camera c = { RL_FIX((n * 71 % 260 - 130) & 1023), RL_FIX((n * 113 % 260 - 130) & 1023), 0, (rl_u16)(n * 11003),
                        (rl_s16)((n % 5 - 2) * 700), (rl_s16)(n % 3 * -10) };
        rl_object o[8];
        c.height = rl_height(c.x, c.y) + RL_FIX(6 + n % 4 * 14);
        for (int i = 0; i < 8; i++) {
            int z = 14 + i * 21, s = (i * 37 % 60 - 30) * z / 60;
            o[i] = (rl_object){ c.x + rl_sin(c.yaw) * 4 * z + rl_cos(c.yaw) * 4 * s,
                                c.y - rl_cos(c.yaw) * 4 * z + rl_sin(c.yaw) * 4 * s, 0, i & 1 ? &golem_front_a : &pine, RL_ON_GROUND };
        }
        for (int twice = 0; twice < 2; twice++) {
            rl_render(&c);
            rl_add_objects(o, 8);
            rl_show();
        }
        while (scene_go < (unsigned)(n + 1)) {}
    }
    for (;;) {}
}
