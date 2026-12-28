/* Projects every ground point in view and keeps the highest screen row found in
 * each column. That must agree with the skyline the renderer drew. */
#include "ridgeline.h"
#include "highlands.h"
#define REG16(a) (*(volatile rl_u16 *)(a))
#define VIEWS 6
volatile rl_s16 skyline[VIEWS][RL_COLUMNS] __attribute__((section(".sbss")));
volatile unsigned skyline_view, skyline_go;
void vblank_handler(void) { rl_vblank(); }

int main(void)
{
    static const rl_s16 roll[VIEWS] = { 0, 0, 1800, -2400, 0, 1200 };
    static const rl_s16 pitch[VIEWS] = { 0, -20, 0, 10, 20, -30 };
    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(0, 0);
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    for (int n = 0; n < VIEWS; n++) {
        rl_camera c = { RL_FIX(100 + n * 171), RL_FIX(900 - n * 123), RL_FIX(190), (rl_u16)(n * 9973), roll[n], pitch[n] };
        rl_set_lens(n == 4 ? 200 : 160, n == 5 ? RL_FIX(2) / 3 : RL_FIX(1));
        for (int x = 0; x < RL_COLUMNS; x++) skyline[n][x] = 160;
        rl_render(&c); rl_show();
        rl_render(&c); rl_show();
        for (int y = -480; y < 480; y += 2)
            for (int x = -480; x < 480; x += 2) {
                rl_s32 wx = c.x + RL_FIX(x), wy = c.y + RL_FIX(y);
                rl_point p;
                rl_project(wx, wy, rl_height(wx, wy), &p);
                if (p.on_screen && p.depth > RL_FIX(8) && p.y < skyline[n][p.x >> 1]) skyline[n][p.x >> 1] = p.y;
            }
        skyline_view = n + 1;
        while (skyline_go < (unsigned)n + 1) {}
    }
    for (;;) {}
}
