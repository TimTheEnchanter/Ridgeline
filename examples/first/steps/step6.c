#include "ridgeline.h"      /* the engine */
#include "gba.h"            /* buttons and time */
#include "hud.h"            /* words on the screen */
#include "land.h"           /* your map, made from art/height.png */
#include "things.h"         /* your pictures, from art/objects.txt */
#include "sound.h"          /* playing sounds */
#include "soundbank.h"      /* the names of the sounds */

#define EYES RL_FIX(9)      /* how high they are above the ground */

/* Where the player is, and which way the eyes look. */
static rl_camera cam = { RL_FIX(LAND_SIZE / 2), RL_FIX(LAND_SIZE / 2), 0, 0, 0, 0 };

#define STARS 8
static rl_object stars[STARS];
static int found;

/* How far something is from the player, in texels. */
static int distance(const rl_object *o)
{
    int dx = rl_offset(cam.x, o->x) >> 16, dy = rl_offset(cam.y, o->y) >> 16;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

/* Puts something on dry, low ground, away from the player. */
static void hide(rl_object *o)
{
    do {
        o->x = RL_FIX(gba_random(LAND_SIZE));
        o->y = RL_FIX(gba_random(LAND_SIZE));
    } while (rl_height(o->x, o->y) < RL_FIX(SEA + 4) || rl_height(o->x, o->y) > RL_FIX(SEA + 40) || distance(o) < 60);
}

static void place_stars(void)
{
    for (int i = 0; i < STARS; i++) {
        stars[i].image = &star;
        stars[i].flags = RL_ON_GROUND;
        stars[i].height = RL_FIX(3);            /* they float a little */
        hide(&stars[i]);
    }
}

static void pick_up_stars(void)
{
    for (int i = 0; i < STARS; i++)
        if (stars[i].image && distance(&stars[i]) < 8) {
            stars[i].image = 0;                 /* no picture: it is gone */
            found++;
            sound_play(SFX_HEAL, 200, 128, 1024);
        }
}

static rl_object hunter;
static int caught;

static int stunned;

static void chase(int ticks)
{
    rl_u16 way = rl_angle(rl_offset(hunter.x, cam.x), rl_offset(hunter.y, cam.y));
    if (stunned > 0) {
        stunned -= ticks;
        return;
    }
    hunter.x += rl_sin(way) * ticks;            /* a third of your speed ... */
    hunter.y -= rl_cos(way) * ticks;
    hunter.x += rl_sin(way) * found * ticks / 4;        /* ... and faster with every star */
    hunter.y -= rl_cos(way) * found * ticks / 4;
    if (distance(&hunter) < 6) {
        caught = 1;
        sound_play(SFX_GROWL, 255, 128, 1024);
    }
}

/* Memory for the ground that changes: 40 blocks, in the GBA's large, slow part. */
static unsigned ground_memory[40 * 3840 / 4] __attribute__((section(".sbss")));

static void throw_fire(void)
{
    rl_ray ray;
    rl_hit hit;
    sound_play(SFX_FIRE, 180, 128, 1024);
    rl_aim(120, 80, &ray);                      /* through the middle of the screen */
    switch (rl_trace(&ray, 200, &hunter, 1, &things_scenery, &hit)) {
    case RL_HIT_OBJECT:
        stunned = 300;                          /* five seconds */
        break;
    case RL_HIT_GROUND:
    case RL_HIT_SCENERY:
        rl_blast(hit.x, hit.y, hit.height, 5, SEA + 1);
        sound_play_at(SFX_BLAST, hit.x, hit.y, 220, &cam);
        break;
    }
}

static void new_game(void)
{
    cam.x = cam.y = RL_FIX(LAND_SIZE / 2);
    cam.height = rl_height(cam.x, cam.y) + EYES;
    found = caught = stunned = 0;
    rl_restore_ground();
    place_stars();
    hunter.image = &ghost;
    hunter.flags = RL_ON_GROUND;
    hunter.height = RL_FIX(2);
    hide(&hunter);
}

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
    rl_set_changes(ground_memory, sizeof ground_memory);
    hud_init();
    sound_init();
    sound_music(MOD_EXPLORE);
    new_game();
    gba_start();

    for (;;) {
        int ticks = gba_ticks();
        unsigned pressed = gba_pressed();
        if (caught || found == STARS) {
            if (gba_keys() & KEY_START) new_game();
        } else {
            walk(gba_keys(), ticks);
            pick_up_stars();
            chase(ticks);
            if (pressed & KEY_A) throw_fire();
        }

        rl_render(&cam);                        /* the land */
        rl_add_objects(stars, STARS);
        rl_add_objects(&hunter, 1);
        rl_add_scenery(&things_scenery);        /* the trees */
        rl_show();                              /* the finished picture */

        hud_begin();
        hud_text(8, 8, "STARS", HUD_WHITE);
        hud_number(44, 8, found, 1, HUD_GOLD);
        if (found == STARS) hud_centred(60, "YOU FOUND THEM ALL!", HUD_GOLD);
        if (caught) hud_centred(60, "THE GHOST GOT YOU", HUD_RED);
        if (caught || found == STARS) hud_centred(76, "START: PLAY AGAIN", HUD_WHITE);
        else hud_text(117, 76, "+", stunned > 0 ? HUD_GREEN : HUD_WHITE);
        hud_end();
    }
}
