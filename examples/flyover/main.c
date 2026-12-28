/* Flyover: a small game that uses most of Ridgeline.
 *
 *            Fly                          Walk
 * D-pad      turn, climb, dive            walk, turn
 * A          fire                         fire
 * L / R      slower / faster              step sideways
 * B          hold with L / R: nearer or   hold with up / down: look
 *            farther drawing distance
 * SELECT     switch to walking            switch to flying
 * START      hide or show the read-out
 *
 * Golems that see a walker come closer and throw rocks. Shots dig craters, fell
 * trees and break walls. Left alone for ten seconds, the demo plays itself. */
#include "ridgeline.h"
#include "highlands.h"
#include "objects.h"
#include "art/sites.h"
#include "sprites.h"
#include "sound.h"
#include "sound/soundbank.h"

#define REG16(a) (*(volatile rl_u16 *)(a))
#define REG32(a) (*(volatile rl_u32 *)(a))
#define OAM16    ((volatile rl_u16 *)0x07000000)
#define KEYS     (~REG16(0x04000130) & 0x3FF)
enum { A = 1, B = 2, SELECT = 4, START = 8, RIGHT = 16, LEFT = 32, UP = 64, DOWN = 128, R = 256, L = 512 };

#define BALLOONS 12
#define GOLEMS   9
#define SHOTS    8
#define BURSTS   8
#define TARGETS  (BALLOONS + GOLEMS)
#define SEA      29             /* the lowest a crater goes: just above the water */
#define FIRST_TILE 512          /* bitmap modes leave sprites the upper half */

#ifndef FIRST_VIEW
#define FIRST_VIEW { RL_FIX(CASTLE_X - 70), RL_FIX(CASTLE_Y + 90), RL_FIX(110), 0x1800, 0, 0 }
#endif

static volatile unsigned ticks;
volatile unsigned demo_frames;  /* read by the test scripts */
#define EWRAM __attribute__((section(".sbss")))

static rl_u16 shadow[128 * 4] EWRAM;
static int sprites;

/* Room for 40 changed blocks. */
static unsigned change_memory[40 * 3840 / 4] __attribute__((section(".sbss")));

/* The forest, copied from ROM so that trees can be knocked out of it. */
static rl_scenery woods;
static rl_u8 felled[2600 / 8 + 1] __attribute__((section(".sbss")));
static volatile int sprites_ready;

void vblank_handler(void)
{
    sound_vblank();                                 /* restarts the sound at an exact time */
    rl_vblank();
    if (sprites_ready) {
        for (int i = 0; i < 128 * 4; i++) OAM16[i] = shadow[i];
        sprites_ready = 0;
    }
    ticks++;
    sound_frame();                                  /* takes a while, so it goes last */
}

static void sprite(int a0, int a1, int a2)
{
    if (sprites >= 128) return;
    shadow[sprites * 4] = (rl_u16)a0;
    shadow[sprites * 4 + 1] = (rl_u16)a1;
    shadow[sprites * 4 + 2] = (rl_u16)a2;
    sprites++;
}

static void show_sprites(void)
{
    for (int i = sprites; i < 128; i++)
        shadow[i * 4] = 0x0200;                     /* hidden */
    sprites_ready = 1;                              /* copied at the next VBlank */
}

static void text(int x, int y, const char *s)
{
    static const char order[] = FONT_ORDER;
    for (; *s; s++, x += 6)
        for (int i = 0; order[i]; i++)
            if (order[i] == *s)
                sprite(y, x, FIRST_TILE + i);
}

static void number(int x, int y, int n)
{
    char s[3] = { (char)('0' + n / 10 % 10), (char)('0' + n % 10), 0 };
    text(x, y, s);
}

/* ------------------------------------------------------------- the world */

/* Drawn and hit-tested as one list: balloons, golems, then shots and bursts. */
static rl_object things[TARGETS + SHOTS + BURSTS] EWRAM;

static struct { rl_u16 yaw, back_at; rl_s16 angry, reload; } golem[GOLEMS] EWRAM;
static struct { rl_ray way; rl_s16 life; rl_u8 rock; } shot[SHOTS] EWRAM;
static rl_u16 burst_age[BURSTS];
static int golems_left = GOLEMS, shake, new_round = 1;

static int chance(int below)
{
    static unsigned seed = 7;
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (unsigned)below);
}

static void place_golem(int i)
{
    static const rl_s16 homes[3][2] = {
        { CASTLE_X, CASTLE_Y }, { VILLAGE1_X, VILLAGE1_Y }, { VILLAGE2_X, VILLAGE2_Y } };
    rl_u16 at = (rl_u16)(i * 7300);
    rl_object *o = &things[BALLOONS + i];
    o->x = RL_FIX(homes[i % 3][0]) + rl_sin(at) * 128;
    o->y = RL_FIX(homes[i % 3][1]) - rl_cos(at) * 128;
    o->height = 0;
    o->flags = RL_ON_GROUND;
    o->image = &golem_front_a;
    golem[i].yaw = (rl_u16)(at + 0x4000);
    golem[i].angry = 0;
    golem[i].reload = 90;
}

static void add_burst(rl_s32 x, rl_s32 y, rl_s32 height)
{
    static int next;
    rl_object *o = &things[TARGETS + SHOTS + next];
    o->x = x;
    o->y = y;
    o->height = height - RL_FIX(8);
    o->flags = 0;
    burst_age[next] = 1;
    next = (next + 1) % BURSTS;
}

static void fire(const rl_ray *way, int rock)
{
    for (int i = 0; i < SHOTS; i++)
        if (!shot[i].life) {
            shot[i].way = *way;
            shot[i].life = rock ? 200 : 110;        /* ticks */
            shot[i].rock = (rl_u8)rock;
            return;
        }
}

static void move_balloons(unsigned now)
{
    static const rl_s16 moored[BALLOONS][2] = {
        { CASTLE_X - 60, CASTLE_Y + 20 }, { CASTLE_X + 50, CASTLE_Y - 90 }, { VILLAGE1_X + 40, VILLAGE1_Y + 50 },
        { VILLAGE2_X - 40, VILLAGE2_Y - 40 }, { 800, 520 }, { 590, 640 }, { 230, 720 }, { 120, 260 },
        { 900, 220 }, { 420, 540 }, { 700, 860 }, { 330, 60 } };
    for (int i = 0; i < BALLOONS; i++) {
        rl_u16 phase = (rl_u16)(now * 24 + i * 9000);
        rl_object *o = &things[i];
        o->x = RL_FIX(moored[i][0]) + rl_sin(phase) * 48;
        o->y = RL_FIX(moored[i][1]) + rl_cos(phase) * 48;
        o->height = RL_FIX(28) + rl_sin((rl_u16)(phase * 3)) * 12;
        o->flags = RL_ON_GROUND;
        if (new_round) o->image = &balloon;
    }
    new_round = 0;
}

/* A third of the golems think each frame, and one of them looks around, which
 * spreads out the cost. */
static void move_golems(unsigned now, int passed, const rl_camera *cam, int walking)
{
    static const rl_image *const pictures[3][3] = {
        { &golem_front_a, &golem_front_b, &golem_front_c },
        { &golem_side_a, &golem_side_b, &golem_side_c },
        { &golem_back_a, &golem_back_b, &golem_back_c } };
    static const rl_u8 stride[4] = { 0, 1, 2, 1 };
    static int looking, since[3];
    int dt;
    looking = (looking + 1) % GOLEMS;
    for (int i = 0; i < 3; i++) since[i] += passed;
    dt = since[looking % 3];
    since[looking % 3] = 0;

    for (int i = looking % 3; i < GOLEMS; i += 3) {
        rl_object *o = &things[BALLOONS + i];
        rl_s32 dx, dy, x, y, here;
        int far, side, moving = 1;

        if (!o->image) {                            /* rubble; whole again in a while */
            if (!golems_left && (rl_u16)(golem[i].back_at - now) > 0x8000) place_golem(i);
            continue;
        }
        dx = rl_offset(o->x, cam->x);
        dy = rl_offset(o->y, cam->y);
        far = ((dx < 0 ? -dx : dx) >> 16) + ((dy < 0 ? -dy : dy) >> 16);
        here = rl_height(o->x, o->y);
        if (i == looking && walking && far < 200
            && rl_can_see(o->x, o->y, here + RL_FIX(9), cam->x, cam->y, cam->height)) {
            if (golem[i].angry <= 0) sound_play_at(SFX_GROWL, o->x, o->y, 255, cam);
            golem[i].angry = 240;
        }

        if (golem[i].angry > 0) {
            golem[i].angry -= (rl_s16)dt;
            golem[i].yaw = rl_angle(dx, dy);
            moving = far > 45;
            golem[i].reload -= (rl_s16)dt;
            if (golem[i].reload <= 0 && far < 160 && walking) {
                /* Lob a rock so that it comes down on the player. */
                rl_ray way = { o->x, o->y, here + RL_FIX(10), 0, 0, 0 };
                int ticks_there = far * 2 / 3 + 1;
                way.dx = dx / ticks_there;
                way.dy = dy / ticks_there;
                way.dheight = (cam->height - RL_FIX(6) - way.height) / ticks_there + 650 * ticks_there;
                fire(&way, 1);
                sound_play_at(SFX_THROW, o->x, o->y, 255, cam);
                golem[i].reload = (rl_s16)(150 + chance(120));
            }
        } else {
            golem[i].yaw += (rl_u16)(22 * dt);      /* patrol in a circle */
        }
        if (moving) {
            int pace = (golem[i].angry > 0 ? 40 : 18) * dt;
            x = o->x + rl_sin(golem[i].yaw) * pace / 64;
            y = o->y - rl_cos(golem[i].yaw) * pace / 64;
            here = rl_height(x, y) - here;
            if (here < RL_FIX(3) && rl_height(x, y) > RL_FIX(SEA)) { o->x = x; o->y = y; }
            else if (golem[i].angry <= 0) golem[i].yaw += 0x1800;
        }
        side = rl_facing(o->x, o->y, golem[i].yaw, 4);
        o->image = pictures[side == 3 ? 1 : side][moving ? stride[(now / 9 + (unsigned)i) & 3] : 1];
        o->flags = (rl_u16)(RL_ON_GROUND | (side == 3 ? RL_FLIP : 0));
    }
}

static void move_shots(unsigned now, int dt, const rl_camera *cam)
{
    for (int i = 0; i < SHOTS; i++) {
        rl_object *o = &things[TARGETS + i];
        rl_ray *way = &shot[i].way;
        rl_hit hit;
        int steps = shot[i].rock ? dt : dt * 3, kind;

        o->image = 0;
        if (!shot[i].life) continue;
        /* Rocks fall, and hit only the ground; the player's shots hit everything. */
        kind = shot[i].rock ? rl_trace(way, steps, 0, 0, 0, &hit)
                            : rl_trace(way, steps, things, TARGETS, &woods, &hit);
        way->x += way->dx * steps;
        way->y += way->dy * steps;
        way->height += way->dheight * steps;
        if (shot[i].rock) way->dheight -= 1300 * dt;
        shot[i].life -= (rl_s16)dt;
        if (shot[i].life < 0) shot[i].life = 0;

        if (kind != RL_HIT_NOTHING) {
            shot[i].life = 0;
            add_burst(hit.x, hit.y, hit.height);
            if (kind == RL_HIT_OBJECT) {
                things[hit.index].image = 0;
                sound_play_at(hit.index >= BALLOONS ? SFX_CRUMBLE : SFX_POP, hit.x, hit.y, 255, cam);
                if (hit.index >= BALLOONS) {
                    golem[hit.index - BALLOONS].back_at = (rl_u16)(now + 600);
                    golems_left--;
                }
            } else {
                int size = shot[i].rock ? 4 : 7;
                rl_s32 ground = rl_height(hit.x, hit.y);
                sound_play_at(ground > RL_FIX(SEA) ? SFX_BLAST : SFX_SPLASH, hit.x, hit.y, shot[i].rock ? 200 : 255, cam);
                if (ground > RL_FIX(SEA)) {
                    if (kind == RL_HIT_SCENERY) hit.height = ground;
                    rl_blast(hit.x, hit.y, hit.height, size, SEA);
                }
                rl_remove_scenery(&woods, hit.x, hit.y, size + 1);
            }
            if (shot[i].rock) {
                rl_s32 dx = rl_offset(hit.x, cam->x) >> 16, dy = rl_offset(hit.y, cam->y) >> 16;
                if (dx * dx + dy * dy < 200) shake = 24;
            }
            continue;
        }
        if (!shot[i].life) continue;
        o->x = way->x;
        o->y = way->y;
        o->height = way->height - RL_FIX(1);
        o->flags = 0;
        o->image = shot[i].rock ? &rock : (now >> 2 & 1) ? &fire_a : &fire_b;
    }
}

static void move_bursts(int dt)
{
    static const rl_image *const steps[4] = { &burst_a, &burst_b, &burst_c, &burst_d };
    for (int i = 0; i < BURSTS; i++) {
        rl_object *o = &things[TARGETS + SHOTS + i];
        o->image = 0;
        if (!burst_age[i]) continue;
        if (burst_age[i] < 40) o->image = steps[burst_age[i] / 10];
        burst_age[i] = o->image ? (rl_u16)(burst_age[i] + dt) : 0;
    }
}

/* ------------------------------------------------------------- the player */

static void while_waiting(void) { while (rl_waiting()) {} }

/* Time in screen lines, 228 to a VBlank. */
static unsigned lines(void)
{
    unsigned t, v;
    do { t = ticks; v = REG16(0x04000006); } while (t != ticks);
    return t * 228 + (v >= 160 ? v - 160 : v + 68);
}

static int approach(int value, int target, int step)
{
    if (value < target - step) return value + step;
    if (value > target + step) return value - step;
    return target;
}

int main(void)
{
    rl_camera cam = FIRST_VIEW, view;
    int speed = 24000, bank = 0, climb = 0, walking = 0, look = 0, readout = 1;
    int distance = highlands.band_count, detail = 180, reload = 0, stepped = 0, danger = 0;
    unsigned last = 0, idle = 600, second = 0, frames = 0, fps = 0, old = 0;

    for (int i = 0; i < 16; i++) REG16(0x05000200 + i * 2) = sprite_palette[i];
    for (unsigned i = 0; i < sizeof font_tiles / 4; i++) REG32(0x06014000 + i * 4) = font_tiles[i];

    rl_init();
    rl_set_map(&highlands);
    sound_init();
    sound_music(MOD_EXPLORE);
    rl_set_changes(change_memory, sizeof change_memory);
    rl_set_sky(RL_RGB(7, 13, 25), RL_RGB(23, 25, 28));
    woods = objects_scenery;
    woods.removed = felled;
    for (int i = 0; i < GOLEMS; i++) place_golem(i);

    REG16(0x04000000) |= 0x1040;                    /* sprites on, 1D tiles */
    REG16(0x04000004) = 8;                          /* VBlank interrupt */
    REG16(0x04000200) = 1;
    REG16(0x04000208) = 1;

    for (;;) {
        const unsigned began = (while_waiting(), lines());
        unsigned now = ticks, passed = now - last, keys = KEYS, hit = keys & ~old;
        int dt = passed > 8 ? 8 : (int)passed, turn, rise, sideways;
        int playing_itself;
        rl_s32 ground;
        last = now;
        old = keys;
        idle = keys ? 0 : idle + passed;
        playing_itself = idle >= 600 && !walking;

        if (hit & SELECT) { walking = !walking; look = 0; }
        if (hit & START) readout = !readout;
        if (keys & B && !walking) {
            if (hit & L && distance > 1) rl_set_distance(--distance);
            if (hit & R && distance < highlands.band_count) rl_set_distance(++distance);
        }
        turn = !!(keys & RIGHT) - !!(keys & LEFT);
        rise = !!(keys & UP) - !!(keys & DOWN);
        sideways = !!(keys & R) - !!(keys & L);

        if (walking) {
            int pace = keys & B ? 0 : rise * dt;
            if (keys & B) look = approach(look, rise * 50, 2 * dt);
            sideways *= dt;
            cam.yaw += (rl_u16)(turn * 260 * dt);
            cam.x += rl_sin(cam.yaw) * pace + rl_cos(cam.yaw) * sideways;
            cam.y += rl_sin(cam.yaw) * sideways - rl_cos(cam.yaw) * pace;
            cam.pitch = (rl_s16)look;
            cam.roll = 0;
            ground = rl_height(cam.x, cam.y) + RL_FIX(9);
            cam.height += (ground - cam.height) / 4;
            stepped += (pace || sideways) ? dt : 0;
            if (stepped > 22) {
                stepped = 0;
                sound_play(SFX_STEP, 70, 110 + chance(36), 900 + chance(250));
            }
        } else {
            if (playing_itself)
                turn = rl_sin((rl_u16)(now * 37)) > 9000 ? 1 : rl_sin((rl_u16)(now * 37)) < -12000 ? -1 : 0;
            if (!(keys & B)) speed += sideways * 700 * dt;
            if (speed < 6000) speed = 6000;
            if (speed > 90000) speed = 90000;
            bank = approach(bank, turn * 2400, 90 * dt);
            climb = approach(climb, rise * 44, 2 * dt);
            cam.yaw += (rl_u16)(bank * dt / 14);
            cam.roll = (rl_s16)bank;
            cam.pitch = (rl_s16)(climb - 14);
            cam.x += (rl_sin(cam.yaw) * (speed >> 8) >> 6) * dt;
            cam.y -= (rl_cos(cam.yaw) * (speed >> 8) >> 6) * dt;
            cam.height += climb * (speed >> 8) * dt;
            ground = rl_height(cam.x, cam.y);
            {
                rl_s32 ahead = rl_height(cam.x + rl_sin(cam.yaw) * 160, cam.y - rl_cos(cam.yaw) * 160);
                rl_s32 wanted;
                if (ahead > ground) ground = ahead;
                wanted = ground + RL_FIX(playing_itself ? 46 : 14);
                if (cam.height < wanted) cam.height += (wanted - cam.height) / 32 * dt;
                else if (playing_itself) cam.height -= (cam.height - wanted) / 128 * dt;
            }
            if (cam.height > RL_FIX(330)) cam.height = RL_FIX(330);
        }
        if (cam.height < rl_height(cam.x, cam.y) + RL_FIX(4))
            cam.height = rl_height(cam.x, cam.y) + RL_FIX(4);

        view = cam;
        if (shake > 0) {
            shake -= dt;
            view.pitch += (rl_s16)(chance(9) - 4);
            view.roll += (rl_s16)(chance(700) - 350);
        }

        move_balloons(now);
        move_golems(now, dt, &cam, walking);
        move_shots(now, dt, &cam);

        /* The tune turns while a golem is after you, and for a while longer. */
        danger -= dt;
        for (int i = 0; i < GOLEMS; i++)
            if (walking && golem[i].angry > 0 && things[BALLOONS + i].image) danger = 240;
        sound_music(danger > 0 ? MOD_BATTLE : MOD_EXPLORE);

        move_bursts(dt);

        /* Spend what time is left on trees, and no more. */
        rl_set_object_detail(detail < 60 ? 5 : detail < 110 ? 6 : 7, detail);
        rl_render(&view);
        rl_add_objects(things, TARGETS + SHOTS + BURSTS);
        rl_add_scenery(&woods);
        rl_show();

        /* Fire along the line of sight just drawn. */
        reload -= dt;
        if (reload <= 0 && ((keys & A) || playing_itself)) {
            rl_ray way;
            if (playing_itself) rl_aim(40 + chance(160), 90 + chance(50), &way);
            else rl_aim(120, 80, &way);
            way.height -= RL_FIX(2);
            fire(&way, 0);
            sound_play(SFX_FIRE, 130, 128, 960 + chance(128));
            reload = playing_itself ? 80 : 28;
        }

        while (sprites_ready) {}
        sprites = 0;
        if (readout) {
            number(6, 6, (int)fps);
            text(21, 6, "FPS");
            text(100, 6, walking ? "WALK" : playing_itself ? "AUTO" : "FLY");
            text(192, 6, "LEFT");
            number(220, 6, golems_left);
        }
        if (!playing_itself) text(116, 76, "*");
        show_sprites();
        if (!golems_left) {
            int up = 0;
            for (int i = 0; i < GOLEMS; i++) up += things[BALLOONS + i].image != 0;
            if (up == GOLEMS) { golems_left = GOLEMS; new_round = 1; }
        }

        /* Three VBlanks a frame is 684 lines. Aim a little under, and correct by
         * about what the difference is worth in columns of trees. */
        {
            int spare = 640 - (int)(lines() - began);
            spare = spare * 5 / 8;
            detail += spare < -40 ? -40 : spare > 8 ? 8 : spare;
            if (detail < 30) detail = 30;
            if (detail > 180) detail = 180;
        }

        frames++;
        demo_frames++;
        if (ticks - second >= 60) {
            fps = (frames * 60 + (ticks - second) / 2) / (ticks - second);
            second = ticks;
            frames = 0;
        }
    }
}
