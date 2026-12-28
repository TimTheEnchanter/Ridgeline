/* SPDX-License-Identifier: MIT */
/* Five Fires: a small complete game on Ridgeline.
 *
 *   D-pad      walk and turn          (gliding: steer)
 *   L / R      step sideways
 *   A          throw fire
 *   B          hold with up / down to look   (gliding: come down faster)
 *   SELECT     at a burning beacon: ride its warm air
 *   START      map and pause
 *
 * Five beacons have gone out and the old stones have woken. Each beacon can be lit
 * again with a bolt of fire once its guardians have fallen. When all five burn, the
 * Stone King comes out of the castle. */
#include "ridgeline.h"
#include "valley.h"
#include "things.h"
#include "art/world.h"
#include "display.h"
#include "sound.h"
#include "sound/soundbank.h"

#define KEYS     (~REG16(0x04000130) & 0x3FF)
enum { A = 1, B = 2, SELECT = 4, START = 8, RIGHT = 16, LEFT = 32, UP = 64, DOWN = 128, R = 256, L = 512 };

#define PEBBLES  6
#define KING     GUARDS                 /* the King's place among the foes */
#define FOES     (GUARDS + 1 + PEBBLES)
#define FIRES    5
#define BALLOONS 8
#define TARGETS  (FOES + FIRES + BALLOONS)      /* what the player's fire can hit */
#define DROPPED  8                              /* hearts from foes and balloons */
#define HEARTS   (DROPPED + LYING)              /* and those that lie by the way */
#define SHOTS    12
#define BURSTS   10
#define EYE      RL_FIX(9)
#define HEALTH   6
#define KING_HP  30

enum { TITLE, INTRO, WALK, GLIDE, FALLEN, WON, ENDING };
enum { NOTHING, GOLEM, PEBBLE, STONE_KING };

typedef struct { rl_u8 kind, hp, home, blink, hunting; rl_u16 yaw; rl_s16 angry, reload, swing; } foe_t;
typedef struct { rl_ray way; rl_s16 life; rl_u8 rock, big, locked; } shot_t;

/* One list for drawing and for hits: foes, beacons, balloons, hearts, shots, bursts. */
static rl_object things[TARGETS + HEARTS + SHOTS + BURSTS] EWRAM;
#define beacon  (things + FOES)
#define balloons (things + FOES + FIRES)
#define hearts  (things + TARGETS)
#define flying  (things + TARGETS + HEARTS)
#define bursts  (things + TARGETS + HEARTS + SHOTS)

static foe_t foe[FOES] EWRAM;
static shot_t shot[SHOTS] EWRAM;
static rl_s16 burst_age[BURSTS] EWRAM, heart_age[HEARTS] EWRAM, balloon_gone[BALLOONS] EWRAM;
static rl_u8 lit[FIRES], guards_left[FIRES];
static unsigned change_memory[36 * 3840 / 4] EWRAM;
static rl_scenery woods;
static rl_u8 felled[PROPS / 8 + 1] EWRAM;

static volatile unsigned ticks;
volatile unsigned game_frames, game_mode, game_fires, game_falls, game_seconds, game_health;   /* for the tests */

static rl_camera cam;
static int mode, clock, health, safe, fires, falls, camp, shake, look, bank, spawn_wait, king_clock, played;
static int step_x, step_y;              /* how the player is moving, per tick */
static int danger, detail = 150;
static const char *line1, *line2;
static int line_time;

void vblank_handler(void)
{
    sound_vblank();
    rl_vblank();
    display_vblank();
    ticks++;
    sound_frame();
}

static int chance(int below)
{
    static unsigned seed = 7;
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (unsigned)below);
}

static void say(const char *a, const char *b, int time) { line1 = a; line2 = b; line_time = time; }

static int size(int v) { return v < 0 ? -v : v; }

/* Texels between two places, within a few percent. */
static int apart(rl_s32 x1, rl_s32 y1, rl_s32 x2, rl_s32 y2)
{
    const int dx = size(rl_offset(x1, x2) >> 16), dy = size(rl_offset(y1, y2) >> 16);
    return dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8;
}
static int from_player(const rl_object *o) { return apart(cam.x, cam.y, o->x, o->y); }

/* ------------------------------------------------------------------- effects */

static void burst(rl_s32 x, rl_s32 y, rl_s32 height)
{
    static int next;
    bursts[next].x = x;
    bursts[next].y = y;
    bursts[next].height = height - RL_FIX(8);
    burst_age[next] = 1;
    next = (next + 1) % BURSTS;
}

static void drop_heart(rl_s32 x, rl_s32 y)
{
    static int next;
    hearts[next].x = x;
    hearts[next].y = y;
    hearts[next].image = &heart;
    hearts[next].flags = RL_ON_GROUND;
    heart_age[next] = 2700;
    next = (next + 1) % DROPPED;
}

static void throw_it(const rl_ray *way, int rock, int big, int locked)
{
    for (int i = 0; i < SHOTS; i++)
        if (!shot[i].life) {
            shot[i].way = *way;
            shot[i].life = rock ? 220 : 62;         /* ticks */
            shot[i].rock = (rl_u8)rock;
            shot[i].big = (rl_u8)big;
            shot[i].locked = (rl_u8)locked;
            return;
        }
}

volatile unsigned game_hurt[4];           /* rocks, golems, pebbles, the King's stamp */

static void hurt_player(int by)
{
    if (safe > 0 || (mode != WALK && mode != GLIDE)) return;
    safe = 120;
    game_hurt[by]++;
    shake = 20;
    health--;
    light_hurt();
    sound_play(SFX_HURT, 230, 128, 1024);
    if (health <= 0) {
        mode = FALLEN;
        clock = 0;
        falls++;
        say("YOU FALL...", 0, 200);
    }
}

static void heal(int by)
{
    health += by;
    if (health > HEALTH) health = HEALTH;
    sound_play(SFX_HEAL, 170, 128, 1024);
}

/* ---------------------------------------------------------------------- foes */

static void place_guard(int i)
{
    rl_object *o = &things[i];
    foe[i].kind = GOLEM;
    foe[i].home = (rl_u8)guard_at[i][2];
    foe[i].yaw = (rl_u16)(i * 9001);
    foe[i].hunting = 0;
    foe[i].angry = foe[i].swing = 0;
    foe[i].reload = (rl_s16)(80 + chance(80));
    o->x = RL_FIX(guard_at[i][0]);
    o->y = RL_FIX(guard_at[i][1]);
    o->height = 0;
}

static int wake_pebble(rl_s32 x, rl_s32 y)
{
    if (rl_height(x, y) <= RL_FIX(SEA + 1)) return 0;
    for (int i = KING + 1; i < FOES; i++)
        if (!foe[i].kind) {
            foe[i].kind = PEBBLE;
            foe[i].hp = 1;
            foe[i].home = 255;
            foe[i].angry = 900;
            foe[i].swing = 0;
            things[i].x = x;
            things[i].y = y;
            things[i].height = 0;
            burst(x, y, rl_height(x, y) + RL_FIX(4));
            sound_play_at(SFX_CRUMBLE, x, y, 220, &cam);
            return 1;
        }
    return 0;
}

/* Only so many golems come for the player at a time; the others stand and wait. */
static int hunters(void)
{
    int n = 0;
    for (int i = 0; i < GUARDS; i++) n += foe[i].kind && foe[i].hunting;
    return n;
}

static void hurt_foe(int i)
{
    foe_t *f = &foe[i];
    rl_object *o = &things[i];
    if (!f->kind) return;
    f->angry = 700;
    f->blink = 9;
    if (f->kind == GOLEM && !f->hunting) {                  /* it takes another's place */
        if (hunters() >= (fires ? 2 : 1))
            for (int k = 0; k < GUARDS; k++) if (foe[k].hunting) { foe[k].hunting = 0; break; }
        f->hunting = 1;
    }
    if (f->kind == STONE_KING && f->hp == 1 && mode != WALK && mode != GLIDE) return;   /* not from beyond a fall */
    if (--f->hp) {
        sound_play_at(SFX_STEP, o->x, o->y, 255, &cam);
        if (f->kind == STONE_KING && (f->hp == KING_HP * 2 / 3 || f->hp == KING_HP / 3)) {
            sound_play_at(SFX_ROAR, o->x, o->y, 255, &cam);
            for (int k = 0; k < 2; k++)
                wake_pebble(o->x + rl_sin((rl_u16)(k * 32768)) * 80, o->y + rl_cos((rl_u16)(k * 32768)) * 80);
        }
        return;
    }
    burst(o->x, o->y, rl_height(o->x, o->y) + RL_FIX(6));
    sound_play_at(SFX_CRUMBLE, o->x, o->y, 255, &cam);
    if (f->kind == GOLEM) {
        guards_left[f->home]--;
        if (!guards_left[f->home]) say("ITS GUARDIANS HAVE FALLEN.", "THROW FIRE AT THE BEACON.", 300);
        drop_heart(o->x, o->y);
    }
    if (f->kind == PEBBLE && health < HEALTH && from_player(o) > 8 && chance(3) == 0) drop_heart(o->x, o->y);
    if (f->kind == STONE_KING) {
        mode = WON;
        clock = 0;
        look = 0;
        light(6);
        for (int k = KING + 1; k < FOES; k++) foe[k].kind = NOTHING;
        for (int k = 0; k < SHOTS; k++) shot[k].life = 0;
        say("THE STONE KING FALLS!", 0, 300);
    }
    f->kind = NOTHING;
}

/* Lob a rock to come down where the player will be. */
static void lob(const rl_object *o, rl_s32 from, int lead, int stray, int big)
{
    rl_ray way = { o->x, o->y, from, 0, 0, 0 };
    const int far = from_player(o), time = far * 2 / 3 + 10;
    const rl_s32 dx = rl_offset(o->x, cam.x) + step_x / 4 * lead * time + (chance(stray * 2 + 1) - stray) * 65536;
    const rl_s32 dy = rl_offset(o->y, cam.y) + step_y / 4 * lead * time + (chance(stray * 2 + 1) - stray) * 65536;
    way.dx = dx / time;
    way.dy = dy / time;
    way.dheight = (cam.height - RL_FIX(6) - from) / time + 650 * time;
    throw_it(&way, 1, big, 0);
    sound_play_at(SFX_THROW, o->x, o->y, 255, &cam);
}

static void stomp(rl_object *o)
{
    shake = 30;
    sound_play_at(SFX_STOMP, o->x, o->y, 255, &cam);
    for (int k = 0; k < 6; k++) {
        const rl_s32 x = o->x + rl_sin((rl_u16)(k * 10923)) * 110, y = o->y + rl_cos((rl_u16)(k * 10923)) * 110;
        burst(x, y, rl_height(x, y) + RL_FIX(5));
    }
    if (mode == WALK && from_player(o) < 40) hurt_player(3);
}

static void move_foes(int passed)
{
    static const rl_image *const pictures[3][3][3] = {
        { { &golem_front_a, &golem_front_b, &golem_front_c }, { &golem_side_a, &golem_side_b, &golem_side_c }, { &golem_back_a, &golem_back_b, &golem_back_c } },
        { { &pebble_front_a, &pebble_front_b, &pebble_front_c }, { &pebble_side_a, &pebble_side_b, &pebble_side_c }, { &pebble_back_a, &pebble_back_b, &pebble_back_c } },
        { { &king_front_a, &king_front_b, &king_front_c }, { &king_side_a, &king_side_b, &king_side_c }, { &king_back_a, &king_back_b, &king_back_c } } };
    static const rl_u8 stride[4] = { 0, 1, 2, 1 };
    static int turn, since[3];
    int dt;

    /* A third of them think each frame. */
    turn = (turn + 1) % 12;
    for (int i = 0; i < 3; i++) since[i] += passed;
    dt = since[turn % 3];
    since[turn % 3] = 0;

    for (int i = turn % 3; i < FOES; i += 3) {
        foe_t *f = &foe[i];
        rl_object *o = &things[i];
        int far, side, pace, moving = 1;
        rl_s32 here, x, y;

        far = from_player(o);
        if (!f->kind || (far > 300 && f->kind != STONE_KING)) {
            if (f->kind == PEBBLE) f->kind = NOTHING;           /* lost interest */
            o->image = 0;
            continue;
        }
        here = rl_height(o->x, o->y);
        if (f->blink) f->blink = (rl_u8)(f->blink > dt ? f->blink - dt : 0);
        if (f->reload > 0) f->reload -= (rl_s16)dt;
        if (f->swing > 0) f->swing -= (rl_s16)dt;

        /* Have they noticed? One in four looks properly, by turns. */
        if (f->kind == GOLEM && far < 150 && (i / 3 & 3) == turn / 3
            && rl_can_see(o->x, o->y, here + RL_FIX(9), cam.x, cam.y, cam.height)) {
            if (f->angry <= 0) sound_play_at(SFX_GROWL, o->x, o->y, 255, &cam);
            f->angry = 400;
        }
        if (f->kind == GOLEM) {
            if (f->angry <= 0) f->hunting = 0;
            else if (!f->hunting && hunters() < (fires ? 2 : 1)) { f->hunting = 1; if (f->reload < 60) f->reload = 60; }
        }

        if (f->angry > 0 || f->kind != GOLEM) {
            if (f->angry > 0) f->angry -= (rl_s16)dt;
            f->yaw = rl_angle(rl_offset(o->x, cam.x), rl_offset(o->y, cam.y));
            if (f->kind == PEBBLE) {
                pace = 26;
                if (far < 7 || f->angry <= 0) {                 /* got there, or gave up */
                    if (far < 7) hurt_player(2);
                    f->hp = 1;
                    hurt_foe(i);
                    continue;
                }
            } else if (f->kind == GOLEM) {
                pace = 11;
                moving = far > 14 && f->hunting;
                if (far < 13 && f->swing <= 0 && mode == WALK) { hurt_player(1); f->swing = 80; }
                if (f->hunting && f->reload <= 0 && far > 20 && far < 150) {
                    lob(o, here + RL_FIX(10), f->home / 2, 5 - f->home / 2, 0);
                    f->reload = (rl_s16)(230 - f->home * 12 + chance(110));
                }
            } else {
                pace = 9;
                moving = far > 24;
                if (f->swing <= 0 && far < 34) { stomp(o); f->swing = 190; }
                if (f->reload <= 0 && far < 260) {
                    lob(o, here + RL_FIX(26), 2, 4, 1);
                    lob(o, here + RL_FIX(26), 0, 16, 1);
                    if (f->hp < KING_HP / 2) lob(o, here + RL_FIX(26), 4, 12, 1);
                    f->reload = (rl_s16)(140 + f->hp * 3 + chance(60));
                }
            }
        } else {
            /* Pace round the beacon; turn home when too far out. */
            const rl_object *home = &beacon[f->home];
            pace = 5;
            if (apart(o->x, o->y, home->x, home->y) > 46) f->yaw = rl_angle(rl_offset(o->x, home->x), rl_offset(o->y, home->y));
            else f->yaw += (rl_u16)(20 * dt);
        }
        if (moving) {
            x = o->x + rl_sin(f->yaw) * pace * dt / 16;
            y = o->y - rl_cos(f->yaw) * pace * dt / 16;
            const int up = (rl_height(x, y) - here) >> 16, most = f->kind == GOLEM ? 5 : f->kind == PEBBLE ? 16 : 255;
            if (f->kind == PEBBLE && up > 3) { x = o->x + (x - o->x) / 2; y = o->y + (y - o->y) / 2; }
            if (rl_height(x, y) > RL_FIX(SEA) && up < most) { o->x = x; o->y = y; }
            else if (f->angry <= 0) f->yaw += 0x1800;
        }
        side = rl_facing(o->x, o->y, f->yaw, 4);
        o->image = f->blink & 2 ? 0 : pictures[f->kind - 1][side == 3 ? 1 : side][moving ? stride[(ticks / (f->kind == PEBBLE ? 5u : f->kind == GOLEM ? 9u : 14u) + (unsigned)i) & 3] : 1];
        o->flags = (rl_u16)(RL_ON_GROUND | (side == 3 ? RL_FLIP : 0));
        if (f->angry > 0 || f->kind != GOLEM) danger = 200;
    }
}

/* ------------------------------------------------------------ fires and shots */

static void light_beacon(int i)
{
    static const char *const count[FIRES] = { "ONE FIRE BURNS.", "TWO FIRES BURN.", "THREE FIRES BURN.", "FOUR FIRES BURN.", "ALL FIVE FIRES BURN!" };
    if (lit[i]) return;
    if (guards_left[i]) {
        static char left[] = "GUARDIANS STANDING: 0";
        left[sizeof left - 2] = (char)('0' + guards_left[i]);
        say("THE FIRE WILL NOT TAKE.", left, 200);
        return;
    }
    lit[i] = 1;
    camp = i;
    fires++;
    health = HEALTH;
    sound_play(SFX_LIGHT, 255, 128, 1024);
    light(fires);
    if (fires < FIRES) say(count[fires - 1], "SELECT: RIDE ITS WARM AIR.", 420);
    else { say(count[4], "THE GROUND SHAKES...", 320); king_clock = 1; }
}

/* Craters stay shallow enough to see out of: six below the ground as it was, or
 * below the ground that the castle and the villages stand on. */
static int floor_at(rl_s32 x, rl_s32 y)
{
    static const rl_s16 built[3][2] = { { CASTLE_X, CASTLE_Y + 8 }, { START_X, START_Y }, { TOWN_X, TOWN_Y } };
    int tx = x >> 16, ty = y >> 16, low;
    for (int i = 0; i < 3; i++)
        if (apart(x, y, RL_FIX(built[i][0]), RL_FIX(built[i][1])) < 30) { tx = built[i][0]; ty = built[i][1]; }
    low = valley.bands[0].planes[(ty & 1023) << 10 | (tx & 1023)] - 6;
    return low > SEA + 1 ? low : SEA + 1;
}

static void move_shots(int dt)
{
    for (int i = 0; i < SHOTS; i++) {
        rl_object *o = &flying[i];
        shot_t *s = &shot[i];
        rl_ray *way = &s->way;
        rl_hit hit;
        const int steps = s->rock ? dt : dt * 3;
        int kind;

        o->image = 0;
        if (!s->life) continue;
        kind = s->rock ? rl_trace(way, steps, 0, 0, 0, &hit) : rl_trace(way, steps, things, TARGETS, s->locked || s->life > 56 ? 0 : &woods, &hit);
        way->x += way->dx * steps;
        way->y += way->dy * steps;
        way->height += way->dheight * steps;
        s->life = (rl_s16)(s->life > dt ? s->life - dt : 0);
        if (s->rock) {
            way->dheight -= 1300 * dt;
            if (kind == RL_HIT_NOTHING && apart(way->x, way->y, cam.x, cam.y) < 6 && size(way->height - cam.height) < RL_FIX(9)) {
                hurt_player(0);
                burst(way->x, way->y, way->height);
                s->life = 0;
                continue;
            }
        }
        if (kind == RL_HIT_NOTHING) {
            if (!s->life) continue;
            o->x = way->x;
            o->y = way->y;
            o->height = way->height - RL_FIX(1);
            o->flags = 0;
            o->image = s->rock ? s->big ? &boulder : &rock : (ticks >> 2 & 1) ? &fire_a : &fire_b;
            continue;
        }

        s->life = 0;
        burst(hit.x, hit.y, hit.height);
        if (kind == RL_HIT_OBJECT) {
            if (hit.index < FOES) hurt_foe(hit.index);
            else if (hit.index < FOES + FIRES) light_beacon(hit.index - FOES);
            else {
                const int k = hit.index - FOES - FIRES;
                balloons[k].image = 0;
                balloon_gone[k] = 3600;
                sound_play_at(SFX_POP, hit.x, hit.y, 255, &cam);
                if (rl_height(hit.x, hit.y) > RL_FIX(SEA + 1)) drop_heart(hit.x, hit.y);
            }
            continue;
        }
        {
            const int hole = s->rock ? s->big ? 6 : 4 : 5;
            const rl_s32 ground = rl_height(hit.x, hit.y);
            int clear = 1;
            sound_play_at(ground > RL_FIX(SEA) ? SFX_BLAST : SFX_SPLASH, hit.x, hit.y, s->rock ? 200 : 235, &cam);
            /* The beacons' hilltops are proof against everything. */
            for (int k = 0; k < FIRES; k++) clear &= apart(hit.x, hit.y, beacon[k].x, beacon[k].y) > 22 + hole;
            if (ground > RL_FIX(SEA) && clear) {
                if (kind == RL_HIT_SCENERY) hit.height = ground;
                rl_blast(hit.x, hit.y, hit.height, hole, floor_at(hit.x, hit.y));
            }
            rl_remove_scenery(&woods, hit.x, hit.y, hole + 1);
            if (s->rock) {
                const int far = apart(hit.x, hit.y, cam.x, cam.y);
                if (far < 40) shake = 14;
                if (far < 3 + hole && size(hit.height - cam.height) < RL_FIX(20)) hurt_player(0);
            } else {
                /* Near misses count. */
                for (int k = 0; k < FIRES; k++)
                    if (!lit[k] && !guards_left[k] && apart(hit.x, hit.y, beacon[k].x, beacon[k].y) < 15) light_beacon(k);
                for (int k = 0; k < FOES; k++)
                    if (foe[k].kind && things[k].image && apart(hit.x, hit.y, things[k].x, things[k].y) < (foe[k].kind == STONE_KING ? 12 : 7)) hurt_foe(k);
            }
        }
    }
}

/* What the player means to hit: the target nearest the cross, if it is near it. */
static int aim(rl_ray *way)
{
    int best = 26, found = -1;
    rl_aim(120, 80, way);
    way->height -= RL_FIX(2);
    for (int i = 0; i < TARGETS; i++) {
        const rl_object *o = &things[i];
        rl_point p;
        int off;
        rl_s32 middle;
        if (!o->image || from_player(o) > 175) continue;
        if (i >= FOES && i < FOES + FIRES && lit[i - FOES]) continue;
        middle = o->height + (o->flags & RL_ON_GROUND ? rl_height(o->x, o->y) : 0) + (i < FOES ? o->image->world_height * 140 : i < FOES + FIRES ? o->image->world_height * 215 : o->image->world_height * 90);
        rl_project(o->x, o->y, middle, &p);
        if (!p.on_screen || p.hidden) continue;
        off = size(p.x - 120) + size(p.y - 80) / 8;
        if (size(p.x - 120) < 26 && off < best) {
            const rl_s32 dx = rl_offset(way->x, o->x), dy = rl_offset(way->y, o->y);
            const int far = apart(way->x, way->y, o->x, o->y) + 1;
            best = off;
            found = i;
            way->dx = dx / far;
            way->dy = dy / far;
            way->dheight = (middle - way->height) / far;
        }
    }
    return found;
}

static void move_the_rest(int dt)
{
    static const rl_s16 moored[BALLOONS][2] = {
        { CASTLE_X - 90, CASTLE_Y + 60 }, { CASTLE_X + 70, CASTLE_Y - 100 }, { START_X + 60, START_Y + 40 }, { TOWN_X - 50, TOWN_Y - 40 },
        { 760, 960 }, { 960, 930 }, { 600, 660 }, { 230, 480 } };
    static const rl_image *const flame[3] = { &beacon_a, &beacon_b, &beacon_c };
    static const rl_image *const smoke[4] = { &burst_a, &burst_b, &burst_c, &burst_d };

    for (int i = 0; i < FIRES; i++) beacon[i].image = lit[i] ? flame[(ticks / 7 + (unsigned)i) % 3] : &beacon_cold;
    for (int i = 0; i < BALLOONS; i++) {
        const rl_u16 phase = (rl_u16)(ticks * 22 + (unsigned)i * 9000);
        balloons[i].x = RL_FIX(moored[i][0]) + rl_sin(phase) * 60;
        balloons[i].y = RL_FIX(moored[i][1]) + rl_cos(phase) * 60;
        balloons[i].height = RL_FIX(24) + rl_sin((rl_u16)(phase * 3)) * 12;
        if (balloon_gone[i] > 0) balloon_gone[i] -= (rl_s16)dt;
        balloons[i].image = balloon_gone[i] > 0 ? 0 : &balloon;
    }
    for (int i = 0; i < HEARTS; i++) {
        if (heart_age[i] > 0) heart_age[i] -= (rl_s16)dt;
        if (i >= DROPPED && heart_age[i] <= 0) hearts[i].image = &heart;     /* these grow again */
        if (!hearts[i].image) continue;
        hearts[i].height = RL_FIX(2) + rl_sin((rl_u16)(ticks * 900)) * 4;
        if (i < DROPPED && heart_age[i] <= 0) hearts[i].image = 0;
        else if (from_player(&hearts[i]) < 12 && mode == WALK && health < HEALTH) { hearts[i].image = 0; heart_age[i] = 2700; heal(2); }
    }
    for (int i = 0; i < BURSTS; i++) {
        bursts[i].image = burst_age[i] && burst_age[i] < 40 ? smoke[burst_age[i] / 10] : 0;
        burst_age[i] = bursts[i].image ? (rl_s16)(burst_age[i] + dt) : 0;
        /* Close up it would hide everything. */
        if (bursts[i].image && from_player(&bursts[i]) < 36) bursts[i].image = from_player(&bursts[i]) < 14 ? 0 : &burst_a;
    }

    /* Out in the open, pebbles get up now and then: ahead, and never during a fight. */
    if (mode == WALK && fires && fires < FIRES && danger <= 0 && (spawn_wait -= dt) <= 0) {
        const rl_u16 at = (rl_u16)(cam.yaw + chance(12000) - 6000);
        spawn_wait = 1200 + chance(900);
        for (int k = 0; k <= fires / 3; k++)
            wake_pebble(cam.x + rl_sin((rl_u16)(at + k * 3000)) * 270, cam.y - rl_cos((rl_u16)(at + k * 3000)) * 270);
    }

    if (king_clock) {
        const int before = king_clock;
        king_clock += dt;
        if (before < 320 && king_clock >= 320) {
            light(5);
            shake = 90;
            say("THE STONE KING HAS WOKEN", "IN THE CASTLE.", 360);
            sound_play(SFX_ROAR, 200, 128, 900);
        }
        if (king_clock >= 400) {
            rl_object *o = &things[KING];
            king_clock = 0;
            o->x = RL_FIX(CASTLE_X);
            o->y = RL_FIX(CASTLE_Y + 4);
            o->height = 0;
            rl_blast(RL_FIX(CASTLE_X), RL_FIX(CASTLE_Y - 6), rl_height(RL_FIX(CASTLE_X), RL_FIX(CASTLE_Y + 8)) + RL_FIX(16), 16, floor_at(RL_FIX(CASTLE_X), RL_FIX(CASTLE_Y)));
            foe[KING].kind = STONE_KING;
            foe[KING].hp = KING_HP;
            foe[KING].home = 255;
            foe[KING].angry = 700;
            foe[KING].reload = 120;
            foe[KING].swing = 60;
        }
    }
}

/* ----------------------------------------------------------------- the player */

static int approach(int value, int target, int step)
{
    if (value < target - step) return value + step;
    if (value > target + step) return value - step;
    return target;
}

/* Only the beacons stop the player. Water is slow going, but it can be swum. */
static int is_water(rl_s32 x, rl_s32 y) { return rl_height(x, y) <= RL_FIX(SEA) + 0x8000; }

static int may_stand(rl_s32 x, rl_s32 y)
{
    for (int i = 0; i < FIRES; i++) {
        const int far = apart(x, y, beacon[i].x, beacon[i].y);
        if (far < 6 && far <= from_player(&beacon[i])) return 0;
    }
    return 1;
}

static const rl_object *goal(int *hostile);

static void walk(unsigned keys, int dt)
{
    static int stepped;
    const int turn = !!(keys & RIGHT) - !!(keys & LEFT), rise = !!(keys & UP) - !!(keys & DOWN);
    const int sideways = !!(keys & R) - !!(keys & L), ahead = keys & B ? 0 : rise;
    static int veer;                                        /* the side last taken round something */
    rl_s32 vx = 0, vy = 0, here = rl_height(cam.x, cam.y), lip;
    int most = 0;
    const int swims = is_water(cam.x, cam.y);
    const rl_s32 eye = swims ? RL_FIX(6) + rl_sin((rl_u16)(ticks * 500)) * 2 : EYE;

    if (keys & B) {
        look += rise * 2 * dt;
    } else {
        /* Look up or down the slope ahead. */
        const int ahead_up = (rl_height(cam.x + rl_sin(cam.yaw) * 88, cam.y - rl_cos(cam.yaw) * 88) - here) >> 16;
        int want = ahead_up * 3 > 50 ? 50 : ahead_up * 3;
        /* When something to hit is near and ahead, bring it to the middle. */
        int hostile;
        const rl_object *to = goal(&hostile);
        if (from_player(to) < 120 && (hostile || !guards_left[to - beacon])) {
            rl_point p = { 0 };
            rl_project(to->x, to->y, rl_height(to->x, to->y) + (to->image ? to->image->world_height * 140 : 0), &p);
            if (p.scale && size(p.x - 120) < 100) want = cam.pitch + 80 - p.y;
        }
        look = approach(look, want, dt);
    }
    if (look > 76) look = 76;
    if (look < -40) look = -40;
    cam.yaw += (rl_u16)(turn * 230 * dt);
    if (ahead || sideways) {
        /* Try the way that the player wants, then more and more to the sides, and
         * take whichever gets on best. So nobody hangs on rocks, beacons or shores. */
        const rl_u16 want = (rl_u16)(cam.yaw + rl_angle(sideways * 65536, -ahead * 65536));
        static const rl_s16 tries[7] = { 0, 4600, -4600, 9200, -9200, 13800, -13800 };
        int took = 0;
        for (int i = 0; i < 7; i++) {
            const int turned = veer < 0 ? -tries[i] : tries[i];
            const rl_s32 x = rl_sin((rl_u16)(want + turned)) * 4, y = -rl_cos((rl_u16)(want + turned)) * 4;       /* a texel */
            int pace = 160, up;                             /* 160: ten sixteenths of a texel a tick */
            if (!may_stand(cam.x + x * 2, cam.y + y * 2) || !may_stand(cam.x + x * 5, cam.y + y * 5)) continue;
            up = (rl_height(cam.x + x * 3, cam.y + y * 3) - here) >> 16;
            if (up > 2) pace = up > 14 ? 60 : pace * 8 / (6 + up);                /* steep ground is slow going */
            /* Swimming counts for a little more than its speed, so that a shore met at a
             * slant leads along it, and one met head on leads into the water. */
            if (is_water(cam.x + x * 3, cam.y + y * 3)) pace = 130;
            up = pace * (rl_cos((rl_u16)turned) + (1 << 12)) >> 14;               /* how much of it is progress */
            if (pace == 130 || swims) pace = pace > 100 ? 100 : pace;
            if (up > most + 8) { most = up; vx = x * pace / 256; vy = y * pace / 256; took = turned; }
            if (i == 0 && (pace > 120 || swims)) break;
        }
        if (took) veer = took;
    }
    step_x = step_y = 0;
    if (vx && may_stand(cam.x + vx * dt, cam.y)) { cam.x += vx * dt; step_x = vx; }
    if (vy && may_stand(cam.x, cam.y + vy * dt)) { cam.y += vy * dt; step_y = vy; }
    cam.pitch = (rl_s16)look;
    cam.roll = 0;
    here = rl_height(cam.x, cam.y);
    /* Look over the lip of what is right ahead, not into it. */
    lip = rl_height(cam.x + rl_sin(cam.yaw) * 20, cam.y - rl_cos(cam.yaw) * 20) - RL_FIX(4);
    if (lip > here + RL_FIX(8)) lip = here + RL_FIX(8);
    if (lip > here) here = lip;
    cam.height += (here + eye - cam.height) * (dt > 6 ? 6 : dt) / 10;
    if (cam.height < here + RL_FIX(4)) cam.height = here + RL_FIX(4);
    if (step_x || step_y) stepped += dt;
    if (stepped > (swims ? 40 : 21)) {
        stepped = 0;
        if (swims) sound_play(SFX_SPLASH, 45, 110 + chance(36), 1100 + chance(250));
        else sound_play(SFX_STEP, 60, 110 + chance(36), 900 + chance(250));
    }
}

static int warm_air(void)
{
    for (int i = 0; i < FIRES; i++)
        if (lit[i] && from_player(&beacon[i]) < 18) return 1;
    return 0;
}

static void glide(unsigned keys, int dt)
{
    const int turn = !!(keys & RIGHT) - !!(keys & LEFT);
    rl_s32 ground;
    int speed = 22;                                         /* sixteenths of a texel a tick */
    bank = approach(bank, turn * 2600, 100 * dt);
    cam.yaw += (rl_u16)(bank * dt / 13);
    cam.roll = (rl_s16)bank;
    step_x = rl_sin(cam.yaw) * speed / 4;
    step_y = -rl_cos(cam.yaw) * speed / 4;
    cam.x += step_x * dt;
    cam.y += step_y * dt;
    ground = rl_height(cam.x, cam.y);
    if (clock < 110) {                                      /* carried up */
        cam.height += 82000 * dt;
        cam.pitch = (rl_s16)approach(cam.pitch, 8, dt);
    } else {
        cam.height -= (keys & (B | DOWN) ? 40000 : keys & UP ? 7000 : 12000) * dt;
        cam.pitch = (rl_s16)approach(cam.pitch, keys & (B | DOWN) ? -34 : -18, dt);
    }
    if (ground <= RL_FIX(SEA) + 0x8000) {                   /* never come down in the water */
        if (cam.height < ground + RL_FIX(16)) cam.height = ground + RL_FIX(16);
    } else if (cam.height < ground + EYE + RL_FIX(1)) {
        cam.height = ground + EYE;
        mode = WALK;
        cam.roll = 0;
        look = cam.pitch;
        bank = 0;
        shake = 8;
        sound_play(SFX_STEP, 200, 128, 700);
    }
}

static void stand_at_camp(void)
{
    cam.x = camp < 0 ? RL_FIX(START_X) : beacon[camp].x;
    cam.y = camp < 0 ? RL_FIX(START_Y) : beacon[camp].y + RL_FIX(12);
    cam.yaw = 0;
    cam.pitch = cam.roll = 0;
    cam.height = rl_height(cam.x, cam.y) + EYE;
    for (int i = 0; i < SHOTS; i++) shot[i].life = 0;
    for (int i = 0; i < GUARDS; i++) if (foe[i].kind) { const rl_u8 hp = foe[i].hp; place_guard(i); foe[i].hp = hp; }
    for (int i = KING + 1; i < FOES; i++) foe[i].kind = NOTHING;
    if (foe[KING].kind) {
        things[KING].x = RL_FIX(CASTLE_X);
        things[KING].y = RL_FIX(CASTLE_Y + 4);
        foe[KING].hp = (rl_u8)(foe[KING].hp + 4 > KING_HP ? KING_HP : foe[KING].hp + 4);
        foe[KING].reload = 200;
    }
    health = HEALTH;
    safe = 120;
    look = bank = danger = 0;
    mode = WALK;
    clock = 0;
}

static void new_game(void)
{
    rl_restore_ground();
    for (unsigned i = 0; i < sizeof felled; i++) felled[i] = 0;
    for (int i = 0; i < FOES; i++) { foe[i].kind = NOTHING; things[i].image = 0; }
    for (int i = 0; i < GUARDS; i++) { place_guard(i); foe[i].hp = guard_at[i][2] < 2 ? 2 : 3; }
    for (int i = 0; i < FIRES; i++) {
        beacon[i].x = RL_FIX(beacon_at[i][0]);
        beacon[i].y = RL_FIX(beacon_at[i][1]);
        beacon[i].flags = RL_ON_GROUND;
        lit[i] = guards_left[i] = 0;
    }
    for (int i = 0; i < GUARDS; i++) guards_left[guard_at[i][2]]++;
    for (int i = 0; i < BALLOONS; i++) { balloons[i].flags = RL_ON_GROUND; balloon_gone[i] = 0; }
    for (int i = 0; i < HEARTS; i++) { hearts[i].image = 0; hearts[i].flags = RL_ON_GROUND; heart_age[i] = 0; }
    for (int i = 0; i < LYING; i++) { hearts[DROPPED + i].x = RL_FIX(heart_at[i][0]); hearts[DROPPED + i].y = RL_FIX(heart_at[i][1]); }
    for (int i = 0; i < SHOTS; i++) shot[i].life = 0;
    fires = falls = king_clock = played = danger = shake = 0;
    spawn_wait = 600;
    camp = -1;
    health = HEALTH;
}

/* A slow circle round a place, for the title and the ending. */
static void circle(int x, int y, int radius, int up, int dt)
{
    static int angle;
    angle += 26 * dt;
    cam.x = RL_FIX(x) - rl_sin((rl_u16)angle) * 4 * radius;
    cam.y = RL_FIX(y) + rl_cos((rl_u16)angle) * 4 * radius;
    cam.yaw = (rl_u16)(angle + 0x0400);
    cam.pitch = -16;
    cam.roll = 300;
    cam.height = approach(cam.height, RL_FIX(up), 30000 * dt);
    if (cam.height < rl_height(cam.x, cam.y) + RL_FIX(14)) cam.height = rl_height(cam.x, cam.y) + RL_FIX(14);
}

/* ---------------------------------------------------------------- the display */

/* Where to go next: a guardian close by, else the nearest cold beacon, else the King. */
/* Ways on foot to each beacon and to the castle, from every 8x8 texels: which
 * way to set out (256 to the turn), and how far it is (in 16 texels). */
extern const rl_u8 routes[2][FIRES + 1][128][128];

static int route(int what, int to)
{
    return routes[what][to][cam.y >> 19 & 127][cam.x >> 19 & 127];
}

static const rl_object *goal(int *hostile)
{
    const rl_object *best = 0;
    int least = 1 << 20;
    *hostile = 0;
    for (int i = 0; i < FIRES; i++) {
        const int far = route(1, i);
        if (!lit[i] && far < least) { least = far; best = &beacon[i]; }
    }
    if (best && from_player(best) < 130 && guards_left[best - beacon]) {
        const int home = best - beacon;
        least = 1 << 20;
        *hostile = 1;
        for (int i = 0; i < GUARDS; i++)
            if (foe[i].kind && foe[i].home == home && from_player(&things[i]) < least) { least = from_player(&things[i]); best = &things[i]; }
    }
    if (!best) {
        *hostile = 1;
        best = &things[KING];
    }
    return best;
}

/* Which way to go: round the lakes on foot, straight when near or in the air. */
static rl_u16 way_to(const rl_object *to)
{
    const int place = to >= beacon && to < beacon + FIRES ? to - beacon : to == &things[KING] ? FIRES : -1;
    if (mode == WALK && place >= 0 && from_player(to) > 60) return (rl_u16)(route(0, place) << 8);
    return rl_angle(rl_offset(cam.x, to->x), rl_offset(cam.y, to->y));
}

static void show_time(int x, int y, int palette)
{
    const unsigned s = (unsigned)played / 60;
    x = number(x, y, s / 60, 1, palette);
    x = text(x, y, ":", palette);
    number(x, y, s % 60, 2, palette);
}

static void show_display(int locked)
{
    sprites_begin();
    if (mode == WALK || mode == GLIDE || mode == FALLEN) {
        int hostile;
        const rl_object *to = goal(&hostile);
        if (!king_clock && mode != FALLEN)
            arrow(120, 12, (rl_u16)(way_to(to) - cam.yaw), hostile ? DANGER : LOCKED);
        for (int i = 0; i < HEALTH; i++)
            if (health > 1 || i || (ticks >> 4 & 1)) icon(5 + i * 9, 5, i < health ? TILE_HEART : TILE_HEART_EMPTY, ICONS);
        for (int i = 0; i < FIRES; i++) icon(190 + i * 9, 5, i < fires ? TILE_FLAME : TILE_FLAME_OUT, ICONS);
        if (mode != FALLEN) icon(116, 76, TILE_CROSS, locked >= 0 ? locked < FOES ? DANGER : LOCKED : ICONS);
        /* Who is coming from where you cannot see? One mark each, on their side. */
        for (int i = 0, n[2] = { 0, 0 }; i < FOES && mode != FALLEN; i++) {
            const int off = (rl_s16)(rl_u16)(rl_angle(rl_offset(cam.x, things[i].x), rl_offset(cam.y, things[i].y)) - cam.yaw);
            if (!foe[i].kind || (foe[i].kind == GOLEM && !foe[i].hunting) || size(off) < 8400 || from_player(&things[i]) > 150) continue;
            if (n[off > 0] < 3 && ticks & 24) icon(off > 0 ? 230 : 2, 66 + 10 * n[off > 0], off > 0 ? TILE_RIGHT : TILE_LEFT, DANGER);
            n[off > 0]++;
        }
        if (foe[KING].kind) {
            text(80, 141, "STONE KING", DANGER);
            for (int i = 0; i < 10; i++) icon(80 + i * 8, 150, i * KING_HP / 10 < foe[KING].hp ? TILE_BAR : TILE_BAR_EMPTY, ICONS);
        }
        if (line_time <= 0 && mode == WALK && fires < FIRES && warm_air()) text_centred(136, "SELECT: RIDE THE WARM AIR", TEXT);
    }
    if (mode == TITLE) {
        logo(28, 34);
        if (ticks & 32) text_centred(112, "PRESS START", TEXT);
        text_centred(148, "A RIDGELINE GAME", GOLD);
    }
    if (mode == ENDING) {
        if (clock > 900) {
            text_centred(40, "THE END", GOLD);
            text(84, 60, "TIME", TEXT);
            show_time(126, 60, TEXT);
            text(84, 72, "FALLS", TEXT);
            number(126, 72, (unsigned)falls, 1, TEXT);
            if (ticks & 32) text_centred(112, "PRESS START", TEXT);
        }
    }
    if (line_time > 0) {
        if (line1) text_centred(line2 ? 120 : 126, line1, GOLD);
        if (line2) text_centred(132, line2, TEXT);
    }
    sprites_end();
}

static void map_screen(void)
{
    unsigned old = KEYS;
    while (rl_waiting()) {}
    draw_map(&valley);
    for (;;) {
        const unsigned now = ticks, keys = KEYS;
        sprites_begin();
        text(4, 6, "MAP", GOLD);
        text(4, 22, "FIRES", TEXT);
        number(4, 32, (unsigned)fires, 1, GOLD);
        text(204, 6, "TIME", TEXT);
        show_time(204, 16, GOLD);
        text(204, 140, "START", TEXT);
        text(204, 150, "BACK", TEXT);
        arrow(40 + (cam.x >> 16 & 1023) * 5 / 32, (cam.y >> 16 & 1023) * 5 / 32, cam.yaw, ticks & 16 ? LOCKED : ICONS);
        for (int i = 0; i < FIRES; i++)
            icon(36 + beacon_at[i][0] * 5 / 32, beacon_at[i][1] > 26 ? beacon_at[i][1] * 5 / 32 - 4 : 0, lit[i] ? TILE_FLAME : TILE_DOT, lit[i] ? ICONS : LOCKED);
        for (int i = 0; i < LYING; i++)
            if (hearts[DROPPED + i].image) icon(36 + heart_at[i][0] * 5 / 32, heart_at[i][1] * 5 / 32 - 4, TILE_HEART, ICONS);
        if (foe[KING].kind && ticks & 16) icon(36 + CASTLE_X * 5 / 32, CASTLE_Y * 5 / 32 - 4, TILE_DOT, DANGER);
        sprites_end();
        if (keys & ~old & (START | B)) break;
        old = keys;
        while (ticks == now) {}
    }
    rl_set_view(0, 159);                                    /* start both pages afresh */
}

#ifdef BOT
#include "bot.h"
#endif

static void while_waiting(void) { while (rl_waiting()) {} }

/* Time in screen lines, 228 to a VBlank. */
static unsigned lines(void)
{
    unsigned t, v;
    do { t = ticks; v = REG16(0x04000006); } while (t != ticks);
    return t * 228 + (v >= 160 ? v - 160 : v + 68);
}

int main(void)
{
    unsigned last = 0, old = 0;
    int reload = 0;

    rl_init();
    rl_set_map(&valley);
    rl_set_changes(change_memory, sizeof change_memory);
    rl_set_scenery_near(17);
    display_init();
    light_now(0);
    sound_init();
    sound_music(MOD_EXPLORE);
    woods = things_scenery;
    woods.removed = felled;
    new_game();
    mode = TITLE;
    cam.height = RL_FIX(110);

    REG16(0x04000004) = 8;                                  /* VBlank interrupt */
    REG16(0x04000200) = 1;
    REG16(0x04000208) = 1;

    for (;;) {
        static const char *const story[4][2] = {
            { "FIVE FIRES ONCE BURNED", "OVER THIS VALLEY." }, { "ONE BY ONE THEY WENT OUT,", "AND THE OLD STONES WOKE." },
            { "STONES FEAR FIRE.", "YOU CARRY THE LAST OF IT." }, { "FOLLOW THE ARROW. A: THROW FIRE", "START: MAP" } };
        static const char *const after[3][2] = {
            { "THE STONES LIE STILL AGAIN.", 0 }, { "FIVE FIRES BURN", "OVER THE VALLEY." }, { "AND SOMEONE WILL", "KEEP THEM LIT." } };
        const unsigned began = (while_waiting(), lines());
        unsigned now = ticks, passed = now - last, keys = KEYS, hit;
        const int dt = passed > 8 ? 8 : (int)passed;
        int locked = -1;
        rl_camera view;
        last = now;
#ifdef BOT
        keys = bot(dt);
#endif
        hit = keys & ~old;
        old = keys;
        clock += dt;
        if (line_time > 0) line_time -= dt;
        if (safe > 0) safe -= dt;
        reload -= dt;

        const int was = mode;
        switch (mode) {
        case TITLE:
            circle(CASTLE_X, CASTLE_Y, 95, 118, dt);
            if (hit & START) { mode = INTRO; clock = 0; line_time = 0; }
            break;
        case INTRO: {
            const int page = clock / 230;
            circle(CASTLE_X, CASTLE_Y, 95, 118, dt);
            if (page < 3) { if (line1 != story[page][0]) say(story[page][0], story[page][1], 1000); }
            if (hit & (A | START)) clock = (page + 1) * 230;
            if (clock >= 3 * 230) { stand_at_camp(); cam.yaw = rl_angle(rl_offset(cam.x, beacon[0].x), rl_offset(cam.y, beacon[0].y)); say(story[3][0], story[3][1], 420); }
            break; }
        case WALK:
            played += dt;
            walk(keys, dt);
            if (hit & SELECT && warm_air()) {
                mode = GLIDE;
                clock = 0;
                line_time = 0;
                sound_play(SFX_WIND, 255, 128, 1024);
            }
            break;
        case GLIDE:
            played += dt;
            glide(keys, dt);
            break;
        case FALLEN:
            cam.roll = (rl_s16)approach(cam.roll, 5200, 60 * dt);
            cam.height = approach(cam.height, rl_height(cam.x, cam.y) + RL_FIX(4), 6000 * dt);
            if (clock > 190) { stand_at_camp(); say("THE FIRE IN YOU IS NOT OUT.", 0, 180); }
            break;
        case WON:
            if (clock / 22 != (clock - dt) / 22 && clock < 200) {
                const rl_s32 x = things[KING].x + (chance(31) - 15) * 65536, y = things[KING].y + (chance(31) - 15) * 65536;
                burst(x, y, rl_height(x, y) + RL_FIX(chance(28)));
                sound_play_at(SFX_BLAST, x, y, 255, &cam);
                shake = 20;
            }
            if (clock > 330) { mode = ENDING; clock = 0; }
            break;
        case ENDING: {
            const int page = clock / 260;
            circle(CASTLE_X, CASTLE_Y, 130, 130, dt);
            if (page < 3) { if (line1 != after[page][0]) say(after[page][0], after[page][1], 250); }
            if (clock > 900 && hit & START) {
                new_game();
                light(0);
                mode = TITLE;
            }
            break; }
        }

        danger -= dt;
        if (mode != TITLE && mode != INTRO && mode != ENDING) move_foes(dt);
        move_shots(dt);
        move_the_rest(dt);
        light_step(dt);
        sound_music(mode == ENDING || mode == WON ? MOD_HOME : foe[KING].kind ? MOD_KING : danger > 0 && (mode == WALK || mode == GLIDE) ? MOD_BATTLE : MOD_EXPLORE);

        view = cam;
        if (shake > 0) {
            shake -= dt;
            view.pitch += (rl_s16)(chance(9) - 4);
            view.roll += (rl_s16)(chance(700) - 350);
        }
        rl_set_object_detail(detail < 60 ? 5 : detail < 110 ? 6 : 7, detail);
        rl_render(&view);
        rl_add_objects(things, TARGETS + HEARTS + SHOTS + BURSTS);
        rl_add_scenery(&woods);
        rl_show();

        if (mode == WALK || mode == GLIDE) {
            rl_ray way;
            locked = aim(&way);
            if (keys & A && reload <= 0) {
                throw_it(&way, 0, 0, locked >= 0);
                sound_play(SFX_FIRE, 120, 128, 960 + chance(128));
                reload = 20;
            }
        }
        show_display(locked);
        if (hit & START && (was == WALK || was == GLIDE) && (mode == WALK || mode == GLIDE)) {
            map_screen();
            last = ticks;
            old = KEYS;
        } else {
            int spare = (640 - (int)(lines() - began)) * 5 / 8;
            detail += spare < -40 ? -40 : spare > 8 ? 8 : spare;
            if (detail < 30) detail = 30;
            if (detail > 180) detail = 180;
        }
        game_frames++;
        game_mode = (unsigned)mode;
        game_fires = (unsigned)fires;
        game_falls = (unsigned)falls;
        game_seconds = (unsigned)played / 60;
        game_health = (unsigned)health;
    }
}
