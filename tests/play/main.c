/* Runs the game-play helpers on made-up inputs; tests/play/run.py checks them. */
#include "ridgeline.h"
#include "highlands.h"
#include "objects.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
#define N 400
volatile rl_s32 angles[N][3] __attribute__((section(".sbss")));
volatile rl_s32 sights[N][7] __attribute__((section(".sbss")));
volatile rl_s32 traces[N][12] __attribute__((section(".sbss")));
volatile rl_s32 aims[64][5] __attribute__((section(".sbss")));
volatile rl_s32 faces[64][4] __attribute__((section(".sbss")));
volatile unsigned play_done, sight_cycles, trace_cycles, removed_first, removed_again;
static unsigned char gone[2600 / 8 + 1];
void vblank_handler(void) { rl_vblank(); }
static unsigned seed = 1;
static int pick(int below) { seed = seed * 1103515245 + 12345; return (int)((seed >> 12) % (unsigned)below); }
static void start(void) { REG16(0x0400010A) = 0; REG16(0x0400010E) = 0; REG16(0x04000108) = 0; REG16(0x0400010C) = 0; REG16(0x0400010E) = 0x84; REG16(0x0400010A) = 0x80; }
static unsigned stop(void) { REG16(0x0400010A) = 0; return REG16(0x04000108) | (unsigned)REG16(0x0400010C) << 16; }

int main(void)
{
    static rl_object o[24];
    rl_scenery woods = objects_scenery;
    rl_init(); rl_set_map(&highlands); rl_set_sky(0, 0);
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    for (int i = 0; i < N; i++) {
        int scale = i & 1 ? 65536 : 77, x = (pick(601) - 300) * scale, y = (pick(601) - 300) * scale;
        angles[i][0] = x; angles[i][1] = y; angles[i][2] = rl_angle(x, y);
    }
    for (int i = 0; i < N; i++) {
        volatile rl_s32 *s = sights[i];
        s[0] = pick(1024) << 16; s[1] = pick(1024) << 16;
        s[3] = (s[0] + ((pick(201) - 100) << 16)) & 0x3FFFFFF; s[4] = (s[1] + ((pick(201) - 100) << 16)) & 0x3FFFFFF;
        s[2] = rl_height(s[0], s[1]) + (3 + pick(30)) * 65536; s[5] = rl_height(s[3], s[4]) + (3 + pick(30)) * 65536;
        start(); s[6] = rl_can_see(s[0], s[1], s[2], s[3], s[4], s[5]); sight_cycles += stop();
    }
    for (int i = 0; i < N; i++) {
        volatile rl_s32 *t = traces[i];
        rl_ray r; rl_hit h; int yaw = pick(65536);
        r.x = pick(1024) << 16; r.y = pick(1024) << 16; r.height = rl_height(r.x, r.y) + (4 + pick(40)) * 65536;
        r.dx = rl_sin(yaw) * 4; r.dy = -rl_cos(yaw) * 4; r.dheight = (pick(41) - 26) * 1024;
        for (int k = 0; k < 24; k++) {
            int d = 10 + pick(130);
            o[k] = (rl_object){ r.x + rl_sin(yaw) * 4 * d + (pick(41) - 20) * 65536, r.y - rl_cos(yaw) * 4 * d + (pick(41) - 20) * 65536,
                                k & 1 ? 0 : RL_FIX(20), &golem_front_a, RL_ON_GROUND };
        }
        t[0] = r.x; t[1] = r.y; t[2] = r.height; t[3] = r.dx; t[4] = r.dy; t[5] = r.dheight;
        t[6] = (rl_s32)(seed); /* so the checker can rebuild the objects */
        start(); rl_trace(&r, 150, i & 1 ? o : 0, 24, i & 2 ? &woods : 0, &h); trace_cycles += stop();
        t[7] = h.kind; t[8] = h.index; t[9] = h.distance;
        t[10] = h.x; t[11] = h.y;
    }
    for (int i = 0; i < 64; i++) {
        rl_camera c = { pick(1024) << 16, pick(1024) << 16, RL_FIX(200), (rl_u16)pick(65536), (rl_s16)((i % 3 - 1) * 1500), (rl_s16)(i % 20 - 10) };
        rl_ray r; rl_point p; int sx = 10 + pick(220), sy = 10 + pick(140), yaw = pick(65536), x, y;
        rl_render(&c); rl_show();
        rl_aim(sx, sy, &r);
        rl_project(r.x + r.dx * 60, r.y + r.dy * 60, r.height + r.dheight * 60, &p);
        aims[i][0] = sx; aims[i][1] = sy; aims[i][2] = p.x; aims[i][3] = p.y; aims[i][4] = p.depth;
        x = c.x + ((pick(201) - 100) << 16); y = c.y + ((pick(201) - 100) << 16);
        faces[i][0] = c.x - x; faces[i][1] = c.y - y; faces[i][2] = yaw; faces[i][3] = rl_facing(x, y, (rl_u16)yaw, 4 + i % 5);
    }
    woods.removed = gone;
    removed_first = rl_remove_scenery(&woods, RL_FIX(1020), RL_FIX(500), 60);
    removed_again = rl_remove_scenery(&woods, RL_FIX(1020), RL_FIX(500), 60);
    play_done = 1;
    for (;;) {}
}
