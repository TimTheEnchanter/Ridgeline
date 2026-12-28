/* SPDX-License-Identifier: MIT */
/* Plays Five Fires through the same buttons as a person. It follows the arrow,
 * turns to what it wants to hit, fires, side-steps rocks, and walks along the
 * shore when water is in the way. bot_style: 0 careful, 1 clumsy (never dodges),
 * 2 a beginner (changes buttons twice a second, turns too far, seldom fires, sees
 * only what is on the screen), 3 only holds forward from bot_x, bot_y (for walk.py). */
volatile unsigned bot_style, bot_hits, bot_crowd[5];    /* ticks with 0, 1, 2, 3, 4 or more foes after the player */
volatile unsigned bot_x, bot_y, bot_yaw, bot_go, bot_at_x, bot_at_y;

static unsigned beginner(int dt)
{
    static int wait;
    static unsigned keys;
    const rl_object *to;
    int hostile, far, off;
    if ((wait -= dt) > 0) return keys;
    wait = 22 + chance(16);
    to = goal(&hostile);
    if (!hostile && fires < FIRES && !guards_left[to - beacon]) hostile = 2;
    if (hostile == 1 && size((rl_s16)(rl_u16)(way_to(to) - cam.yaw)) > 8000 && chance(2)) { keys = chance(2) ? RIGHT : LEFT; return keys; }
    for (int i = KING + 1; i < FOES; i++)
        if (foe[i].kind && from_player(&things[i]) < 80 && size((rl_s16)(rl_u16)(way_to(&things[i]) - cam.yaw)) < 6000) { to = &things[i]; hostile = 1; }
    if (health < 5)
        for (int i = 0; i < HEARTS; i++)
            if (hearts[i].image && from_player(&hearts[i]) < 110 && size((rl_s16)(rl_u16)(way_to(&hearts[i]) - cam.yaw)) < 7000) { to = &hearts[i]; hostile = 0; }
    far = from_player(to);
    off = (rl_s16)(rl_u16)(way_to(to) - cam.yaw);
    keys = 0;
    if (off > 2500) keys |= RIGHT; else if (off < -2500) keys |= LEFT;
    if (size(off) < 5000 || chance(3) == 0) { if (hostile != 1 || far > 45) keys |= UP; }
    if (hostile && far < 150 && size(off) < 5000 && chance(3)) keys |= A;
    if (hostile == 1 && far < 30 && chance(2)) keys |= DOWN;
    return keys;
}

static unsigned bot(int dt)
{
    static int waited, before, hold, shore, side = 1, still, flip;
    static rl_s32 was_x, was_y;
    static int was_health;
    const rl_object *to;
    unsigned keys = 0;
    int hostile, far, off, seen;

    if (health < was_health) bot_hits += (unsigned)(was_health - health);
    was_health = health;
    hold = (hold + 1) & 15;
    if (mode == TITLE || mode == INTRO || mode == ENDING) return hold == 0 ? START : 0;
    if (mode != WALK && mode != GLIDE) return 0;

    {
        int after = 0;
        for (int i = 0; i < FOES; i++) after += foe[i].kind && foe[i].angry > 0 && (foe[i].kind != GOLEM || foe[i].hunting) && from_player(&things[i]) < 170;
        bot_crowd[after > 4 ? 4 : after] += (unsigned)dt;
    }
    if (bot_style == 3) {
        for (int i = 0; i < FOES; i++) foe[i].kind = NOTHING;
        spawn_wait = 1000;
        if (bot_go) { bot_go = 0; cam.x = RL_FIX(bot_x); cam.y = RL_FIX(bot_y); cam.yaw = (rl_u16)bot_yaw; cam.height = rl_height(cam.x, cam.y) + EYE; }
        bot_at_x = (unsigned)cam.x >> 12;
        bot_at_y = (unsigned)cam.y >> 12;
        return UP;
    }
    if (bot_style == 2 && mode == WALK && !king_clock) return beginner(dt);

    to = goal(&hostile);
    if (!hostile && fires < FIRES && guards_left[to - beacon] == 0) hostile = 2;    /* light it */
    if (king_clock) return 0;
    /* Pebbles first. */
    for (int i = KING + 1; i < FOES; i++)
        if (foe[i].kind && from_player(&things[i]) < 90) { to = &things[i]; hostile = 1; }
    /* Fetch a heart when low. */
    if (health < 4 && mode == WALK)
        for (int i = 0; i < HEARTS; i++)
            if (hearts[i].image && from_player(&hearts[i]) < 130) { to = &hearts[i]; hostile = 0; }

    far = from_player(to);
    off = (rl_s16)(rl_u16)(way_to(to) - cam.yaw);
    if (mode == GLIDE) {
        if (off > 1500) keys |= RIGHT; else if (off < -1500) keys |= LEFT;
        if (far < 90) keys |= B;
        return keys;
    }
    /* Stuck against water? Follow the shore for a while. */
    still += dt;
    if (still > 40) {
        if (!shore && far > 60 && apart(cam.x, cam.y, was_x, was_y) < 8) { shore = 260 + chance(200); if (chance(3) == 0) side = -side; }
        was_x = cam.x; was_y = cam.y; still = 0;
    }
    if (shore > 0) {
        /* Aim beside the goal, turning away until the way ahead is dry. */
        rl_u16 try = (rl_u16)(cam.yaw + off);
        shore -= dt;
        for (int k = 0; k < 14; k++, try += (rl_u16)(side * 3600)) {
            int dry = 1;
            for (int s = 4; s <= 24; s += 4) dry &= rl_height(cam.x + rl_sin(try) * 4 * s, cam.y - rl_cos(try) * 4 * s) > RL_FIX(SEA + 1);
            if (dry) break;
        }
        off = (rl_s16)(rl_u16)(try - cam.yaw);
        hostile = 0;
        far = 1000;
        if (shore < 0) shore = 0;
    }
    if (off > 700) keys |= RIGHT; else if (off < -700) keys |= LEFT;
    seen = rl_can_see(cam.x, cam.y, cam.height, to->x, to->y, rl_height(to->x, to->y) + RL_FIX(12));
    if (hostile && far < 165 && size(off) < 2600 && (seen || hold < 3)) keys |= A;
    if (size(off) < 9000 && far > (!hostile ? 3 : !seen ? 7 : hostile == 1 ? 60 : 70)) keys |= UP;
    if ((hostile == 1 && seen && far < 40) || (hostile == 2 && seen && far < 12)) keys |= DOWN;
    /* Shooting for six seconds without any effect? Walk on for two. */
    {
        int now = fires;
        for (int i = 0; i < FOES; i++) now += foe[i].hp;
        waited = now != before || !hostile || waited > 480 ? 0 : waited + dt;
        before = now;
        if (waited > 360) keys = (keys & ~(unsigned)DOWN) | UP;
    }
    if (hostile == 1 && !bot_style) {
        flip -= dt;
        if (flip <= 0) { side = -side; flip = 70 + chance(90); }
        keys |= side > 0 ? R : L;
    }
    if (!hostile && warm_air() && fires < FIRES && far > 200 && hold == 3) keys |= SELECT;
    return keys;
}
