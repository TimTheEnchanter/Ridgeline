/* SPDX-License-Identifier: MIT */
/* Hardware check: run this on a real GBA and compare with the emulator.
 *
 * 1. Reads the whole map from the cartridge, several times and at three speeds,
 *    and checks every pass.
 * 2. Times the renderer from fixed viewpoints.
 * 3. Shows both beside the emulator's figures, with music and effects to try. */
#include "ridgeline.h"
#include "highlands.h"
#include "highlands_sum.h"
#include "objects.h"
#include "sound.h"
#include "sound/soundbank.h"
#include "font.h"
#include "expected.h"

#define REG16(a) (*(volatile rl_u16 *)(a))
#define KEYS     (~REG16(0x04000130) & 0x3FF)
#define WAITCNT  REG16(0x04000204)
#define IWRAM    __attribute__((section(".iwram"), long_call, target("arm"), noinline))
#define VIEWS    24
#define TESTS    4

/* First access / following accesses, in wait states. Games use 3/1. */
static const rl_u16 speeds[3] = { 0x4303, 0x4317, 0x431B };        /* 4/2, 3/1, 2/1 */

volatile unsigned check_times[TESTS * 2], check_fps, check_done;   /* read by tests/hwcheck.py */
static int bad_reads[3];
static unsigned memory[40 * 3840 / 4] __attribute__((section(".sbss")));
static volatile unsigned ticks;
static volatile int sound_on;

void vblank_handler(void)
{
    if (sound_on) sound_vblank();
    rl_vblank();
    ticks++;
    if (sound_on) sound_frame();
}

/* ---------------------------------------------------------------- cartridge */

static IWRAM unsigned add_up(const unsigned *p, unsigned words)
{
    unsigned sum = 0;
    for (; words >= 8; words -= 8, p += 8)
        sum += p[0] + p[1] + p[2] + p[3] + p[4] + p[5] + p[6] + p[7];
    return sum;
}

/* Single bytes from all over, which is how the renderer reads. */
static IWRAM unsigned hop_about(const unsigned char *p, unsigned mask, int count)
{
    unsigned at = 1, sum = 0;
    for (; count; count--) {
        at = at * 1103515245 + 12345;
        sum = (sum << 1 | sum >> 31) + p[(at >> 7) & mask];
    }
    return sum;
}

static void check_reads(void)
{
    const unsigned char *data = highlands.bands[0].planes;
    unsigned hops;
    WAITCNT = speeds[0];
    hops = hop_about(data, 0x1FFFFF, 300000);
    for (int s = 0; s < 3; s++) {
        WAITCNT = speeds[s];
        for (int pass = 0; pass < 4; pass++) {
            bad_reads[s] += add_up((const unsigned *)data, HIGHLANDS_WORDS) != HIGHLANDS_SUM;
            bad_reads[s] += hop_about(data, 0x1FFFFF, 300000) != hops;
        }
    }
    WAITCNT = speeds[1];
}

/* ------------------------------------------------------------------- timing */

static unsigned timed(const rl_camera *c, int forest)
{
    unsigned t = 0;
    for (int go = 0; go < 3; go++) {                /* the first two settle the pages */
        while (rl_waiting()) {}
        while (REG16(0x04000006) != 100) {}
        while (REG16(0x04000006) != 170) {}
        REG16(0x0400010A) = 0; REG16(0x0400010E) = 0;
        REG16(0x04000108) = 0; REG16(0x0400010C) = 0;
        REG16(0x0400010E) = 0x84; REG16(0x0400010A) = 0x80;
        rl_render(c);
        if (forest) rl_add_scenery(&objects_scenery);
        rl_show();
        REG16(0x0400010A) = 0;
        t = REG16(0x04000108) | (unsigned)REG16(0x0400010C) << 16;
    }
    return t;
}

static rl_camera viewpoint(int i, int above)
{
    rl_camera c = { RL_FIX((i * 389) & 1023), RL_FIX((i * 211 + 77) & 1023), 0,
                    (rl_u16)(i * 11003), (rl_s16)((i % 5 - 2) * 800), (rl_s16)(i % 3 * -12) };
    c.height = rl_height(c.x, c.y) + RL_FIX(above);
    return c;
}

static void check_times_now(void)
{
    for (int test = 0; test < TESTS; test++) {
        unsigned total = 0, worst = 0;
        if (test == 3) rl_set_changes(memory, sizeof memory);
        for (int i = 0; i < VIEWS; i++) {
            rl_camera c = viewpoint(i, test == 0 ? 60 : 9);
            unsigned t;
            if (test == 3) {
                rl_restore_ground();
                c = viewpoint(i, 9);
                for (int k = 0; k < 6; k++) {
                    int z = 20 + k * 25, s = (k * 37 % 50 - 25) * z / 50;
                    rl_s32 x = c.x + rl_sin(c.yaw) * 4 * z + rl_cos(c.yaw) * 4 * s;
                    rl_s32 y = c.y - rl_cos(c.yaw) * 4 * z + rl_sin(c.yaw) * 4 * s;
                    rl_blast(x, y, rl_height(x, y), 7, 29);
                }
            }
            t = timed(&c, test >= 2);
            total += t;
            if (t > worst) worst = t;
        }
        check_times[test * 2] = total / VIEWS;
        check_times[test * 2 + 1] = worst;
    }
    rl_restore_ground();
}

/* A flight with music playing: frames per second, times ten. */
static void check_flight(void)
{
    rl_camera c = viewpoint(3, 60);
    unsigned frames = 0, began;
    sound_music(MOD_EXPLORE);
    began = ticks;
    while (ticks - began < 600) {
        rl_s32 ground;
        c.yaw += 90;
        c.roll = 900;
        c.pitch = -14;
        c.x += rl_sin(c.yaw) * 5;                   /* by frames, so that every run is alike */
        c.y -= rl_cos(c.yaw) * 5;
        ground = rl_height(c.x, c.y) + RL_FIX(50);
        c.height += (ground - c.height) / 16;
        rl_render(&c);
        rl_add_scenery(&objects_scenery);
        rl_show();
        frames++;
    }
    check_fps = (frames * 600 + 300) / 600;
}

/* ------------------------------------------------------------------ results */

static void rows(int y0, int y1, rl_u16 colour)
{
    for (int i = y0 * 240; i < y1 * 240; i++) REG16(0x06000000 + i * 2) = colour;
}

static int text(int x, int y, const char *s, rl_u16 colour)
{
    for (; *s; s++, x += 6)
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (font[(*s - 32) & 63][j] >> (4 - i) & 1)
                    REG16(0x06000000 + ((y + j) * 240 + x + i) * 2) = colour;
    return x;
}

/* Right-aligned, ending at x. point puts a decimal point before the last digit. */
static void number(int x, int y, int n, int point, const char *after, rl_u16 colour)
{
    char s[14];
    int at = 13, minus = n < 0;
    s[at] = 0;
    if (minus) n = -n;
    do {
        s[--at] = (char)('0' + n % 10);
        n /= 10;
        if (point && at == 12) s[--at] = '.';
    } while (n || s[at] == '.');
    if (minus) s[--at] = '-';
    text(text(x - (13 - at) * 6, y, s + at, colour), y, after, colour);
}

static const rl_u16 WHITE = RL_RGB(31, 31, 31), GREY = RL_RGB(17, 19, 23), GREEN = RL_RGB(12, 29, 12),
                    RED = RL_RGB(31, 11, 9), GOLD = RL_RGB(31, 25, 10), BLUE = RL_RGB(3, 5, 10);

static void show_results(void)
{
    static const char *const names[TESTS] = { "FLYING", "WALKING", "FOREST", "CRATERS" };
    static const char *const ways[3] = { "SLOW 4/2", "NORMAL 3/1", "FAST 2/1" };

    while (rl_waiting()) {}
    REG16(0x04000208) = 0;
    REG16(0x040000BA) = 0;                          /* no more sky */
    REG16(0x05000000) = 0;
    rows(0, 160, BLUE);
    REG16(0x04000000) = 0x0403;                     /* mode 3: a plain picture */
    REG16(0x04000208) = 1;

    text(6, 5, "RIDGELINE HARDWARE CHECK", GOLD);
    text(6, 19, "READING THE CARTRIDGE", GREY);
    for (int i = 0; i < 3; i++) {
        text(12, 30 + i * 10, ways[i], WHITE);
        if (bad_reads[i]) number(102, 30 + i * 10, bad_reads[i], 0, " OF 8 BAD", i == 2 ? GOLD : RED);
        else text(84, 30 + i * 10, "OK", GREEN);
    }
    text(6, 64, "THOUSAND CYCLES", GREY);
    text(108, 64, "THIS GBA", GREY);
    text(162, 64, "EMU", GREY);
    text(192, 64, "DIFF", GREY);
    for (int i = 0; i < TESTS; i++) {
        const int here = (int)check_times[i * 2], there = (int)expected[i * 2];
        const int y = 75 + i * 10, off = there ? (here - there) / (there / 1000) : 0;
        text(12, y, names[i], WHITE);
        number(150, y, here / 1000, 0, "", WHITE);
        number(180, y, there / 1000, 0, "", GREY);
        number(216, y, off, 1, "%", off > 50 ? RED : off < -50 ? GOLD : GREEN);
    }
    text(12, 118, "FPS WITH MUSIC", WHITE);
    number(150, 118, (int)check_fps, 1, "", WHITE);
    number(180, 118, (int)expected_fps, 1, "", GREY);
    text(6, 134, "PLEASE PHOTOGRAPH THIS SCREEN", GOLD);
    text(6, 147, "A,B,L,R: SOUNDS   START: MUSIC", GREY);
}

int main(void)
{
    static const rl_u8 effects[8] = { SFX_FIRE, SFX_BLAST, SFX_CRUMBLE, SFX_THROW, SFX_SPLASH, SFX_POP, SFX_STEP, SFX_GROWL };
    int tune = MOD_EXPLORE, next = 0;
    unsigned old = 0;

    REG16(0x05000000) = BLUE;
    rows(0, 160, BLUE);
    REG16(0x04000000) = 0x0403;
    text(6, 60, "READING THE CARTRIDGE...", WHITE);
    text(6, 74, "THEN UNDER A MINUTE OF TIMING.", GREY);
    text(6, 88, "THE PICTURE WILL JUMP ABOUT.", GREY);
    check_reads();

    rl_init();
    rl_set_map(&highlands);
    rl_set_sky(RL_RGB(7, 13, 25), RL_RGB(23, 25, 28));
    REG16(0x04000004) = 8; REG16(0x04000200) = 1; REG16(0x04000208) = 1;
    check_times_now();
    REG16(0x04000208) = 0;
    sound_init();
    sound_on = 1;
    REG16(0x04000208) = 1;
    check_flight();
    show_results();
    check_done = 1;

    for (;;) {
        unsigned now = ticks, keys = KEYS, hit = keys & ~old;
        old = keys;
        if (hit & 0x303) sound_play(effects[next++ & 7], 255, hit & 0x200 ? 30 : hit & 0x100 ? 225 : 128, 1024);
        if (hit & 8) sound_music(tune = tune == MOD_EXPLORE ? MOD_BATTLE : MOD_EXPLORE);
        while (ticks == now) {}
    }
}
