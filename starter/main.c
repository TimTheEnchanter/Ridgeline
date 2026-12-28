#include "ridgeline.h"      /* the engine */
#include "gba.h"            /* buttons and time */
#include "hud.h"            /* words on the screen */
#include "land.h"           /* your map, made from art/height.png */
#include "things.h"         /* your pictures, from art/objects.txt */

#define EYES RL_FIX(9)      /* how high they are above the ground */

/* Where the player is, and which way the eyes look. */
static rl_camera cam = { RL_FIX(LAND_SIZE / 2), RL_FIX(LAND_SIZE / 2), 0, 0, 0, 0 };

static void walk(unsigned keys, int ticks)
{
    int pace = 0;
    rl_s32 east, south, ground, rise;

    if (keys & KEY_LEFT)  cam.yaw -= 240 * ticks;
    if (keys & KEY_RIGHT) cam.yaw += 240 * ticks;
    if (keys & KEY_UP)    pace = 3;
    if (keys & KEY_DOWN)  pace = -2;

    /* A quarter of a texel in the direction of the eyes. North is up the map,
     * where y gets smaller. */
    east = rl_sin(cam.yaw);
    south = -rl_cos(cam.yaw);

    /* Water is slow going, and steep ground slower, but nothing stops the player. */
    ground = rl_height(cam.x, cam.y);
    rise = rl_height(cam.x + east * 8, cam.y + south * 8) - ground;
    if (pace > 0 && ground <= RL_FIX(SEA)) pace = 2;
    if (pace > 0 && rise > RL_FIX(4)) pace = 1;
    cam.x += east * pace * ticks;
    cam.y += south * pace * ticks;

    /* The eyes follow the ground smoothly, and never sink into it. */
    ground = rl_height(cam.x, cam.y);
    cam.height += (ground + EYES - cam.height) * ticks / 10;
    if (cam.height < ground + RL_FIX(4)) cam.height = ground + RL_FIX(4);

    /* Look up when the way ahead is steep. */
    rise = rise > RL_FIX(12) ? 60 : rise > RL_FIX(2) ? rise * 5 >> 16 : 0;
    if (cam.pitch < rise) cam.pitch += ticks;
    if (cam.pitch > rise) cam.pitch -= ticks;
}

int main(void)
{
    rl_init();
    rl_set_map(&land);
    rl_set_sky(RL_RGB(7, 13, 25), LAND_HAZE);
    rl_set_scenery_near(8);
    hud_init();
    cam.height = rl_height(cam.x, cam.y) + EYES;
    gba_start();

    for (;;) {
        int ticks = gba_ticks();
        walk(gba_keys(), ticks);

        rl_render(&cam);                        /* the land */
        rl_add_scenery(&things_scenery);        /* the trees */
        rl_show();                              /* the finished picture */

        hud_begin();
        hud_centred(8, "WELCOME", HUD_WHITE);
        hud_end();
    }
}
