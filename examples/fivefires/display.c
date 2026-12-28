/* SPDX-License-Identifier: MIT */
#include "display.h"
#include "font.h"

#define FIRST_TILE 512                  /* bitmap modes leave sprites the upper half */

static rl_u16 shadow[128 * 4] EWRAM;
static int used;
static volatile int ready;

void display_init(void)
{
    volatile rl_u32 *tiles = (volatile rl_u32 *)0x06014000;
    for (int i = 0; i < 96; i++) REG16(0x05000200 + i * 2) = sprite_colours[i];
    for (int c = 0; c < 64; c++) {
        rl_u32 above = 0;
        for (int y = 0; y < 8; y++) {               /* letters with a shadow */
            const rl_u32 bits = y < 7 ? font[c][y] : 0;
            rl_u32 row = 0;
            for (int x = 0; x < 8; x++) {
                if (x < 5 && bits >> (4 - x) & 1) row |= 2u << (x * 4);
                else if (x > 0 && x < 6 && above >> (5 - x) & 1) row |= 1u << (x * 4);
            }
            *tiles++ = row;
            above = bits;
        }
    }
    for (int i = 0; i < ICON_WORDS; i++) *tiles++ = icon_tiles[i];
    REG16(0x04000000) |= 0x1040;                    /* sprites on, 1D tiles */
}

void display_vblank(void)
{
    if (!ready) return;
    for (int i = 0; i < 128 * 2; i++) ((volatile rl_u32 *)0x07000000)[i] = ((rl_u32 *)(void *)shadow)[i];
    ready = 0;
}

static void sprite(int a0, int a1, int a2)
{
    if (used == 128) return;
    shadow[used * 4] = (rl_u16)a0;
    shadow[used * 4 + 1] = (rl_u16)a1;
    shadow[used * 4 + 2] = (rl_u16)a2;
    used++;
}

void sprites_begin(void)
{
    while (ready) {}
    used = 0;
}

void sprites_end(void)
{
    for (int i = used; i < 128; i++) shadow[i * 4] = 0x0200;        /* hidden */
    ready = 1;
}

void icon(int x, int y, int tile, int palette)
{
    if (x > -8 && x < 240 && y > -8 && y < 160)
        sprite(y & 255, x & 511, (FIRST_TILE + tile) | palette << 12);
}

void arrow(int x, int y, rl_u16 angle, int palette)
{
    const int s = rl_sin(angle) >> 6, c = rl_cos(angle) >> 6;
    shadow[3] = (rl_u16)c;
    shadow[7] = (rl_u16)s;
    shadow[11] = (rl_u16)-s;
    shadow[15] = (rl_u16)c;
    sprite(((y - 16) & 255) | 0x0300, ((x - 16) & 511) | 0x4000, (FIRST_TILE + TILE_ARROW) | palette << 12);
}

int text(int x, int y, const char *s, int palette)
{
    for (; *s; s++, x += 6)
        if (*s != ' ') icon(x, y, *s - 32, palette);
    return x;
}

void text_centred(int y, const char *s, int palette)
{
    int n = 0;
    while (s[n]) n++;
    text(120 - n * 3, y, s, palette);
}

int number(int x, int y, unsigned n, int digits, int palette)
{
    char s[11];
    int at = 10;
    s[at] = 0;
    do { s[--at] = (char)('0' + n % 10); n /= 10; } while (n || 10 - at < digits);
    return text(x, y, s + at, palette);
}

void logo(int x, int y)
{
    for (int i = 0; i < 3; i++)
        sprite((y & 255) | 0x4000, ((x + i * 64) & 511) | 0xC000, (FIRST_TILE + TILE_LOGO + i * 32) | LOGO << 12);
}

/* --------------------------------------------------------------------- light */

/* How much of each colour reaches the eye, in 32nds, and the top of the sky. */
static const struct { rl_u8 r, g, b, zr, zg, zb; } mood[7] = {
    { 15, 17, 26,  2,  3, 10 }, { 18, 19, 27,  3,  4, 12 }, { 21, 21, 28,  4,  6, 15 }, { 25, 24, 29,  5,  8, 18 },
    { 29, 28, 29,  6, 11, 22 }, { 30, 19, 17, 10,  3,  5 }, { 34, 32, 29,  8, 14, 27 } };
static struct { int r, g, b, zr, zg, zb; } now;         /* in 256ths of those */
static int wanted, hurt, wait;
static rl_u16 plain[256] EWRAM;                         /* the map's own colours */
static int have;

static int top(int v) { return v > 31 ? 31 : v; }

static void apply(void)
{
    int r = now.r, g = now.g, b = now.b;
    if (!have) {
        for (int i = 1; i < 256; i++) plain[i] = REG16(0x05000000 + i * 2);
        have = 1;
    }
    if (hurt > 0) { r = r * 5 / 4 + 512; g = g / 2; b = b / 2; }
    for (int i = 1; i < 256; i++) {
        const int c = plain[i], cr = c & 31, cg = c >> 5 & 31, cb = c >> 10 & 31;
        if (cr >= 28 && cr - cb >= 17) continue;        /* fire gives its own light */
        REG16(0x05000000 + i * 2) = (rl_u16)(top(cr * r >> 13) | top(cg * g >> 13) << 5 | top(cb * b >> 13) << 10);
    }
}

static void sky(void)
{
    /* The horizon is the map's haze, 190,206,230, in the same light. */
    rl_set_sky((rl_u16)(top(now.zr >> 8) | top(now.zg >> 8) << 5 | top(now.zb >> 8) << 10),
               (rl_u16)(top(23 * now.r >> 13) | top(25 * now.g >> 13) << 5 | top(28 * now.b >> 13) << 10));
}

void light(int level) { wanted = level; }

void light_now(int level)
{
    wanted = level;
    now.r = mood[level].r << 8; now.g = mood[level].g << 8; now.b = mood[level].b << 8;
    now.zr = mood[level].zr << 8; now.zg = mood[level].zg << 8; now.zb = mood[level].zb << 8;
    apply();
    sky();
}

static int nearer(int *v, int to)
{
    const int gap = to * 256 - *v;
    if (!gap) return 0;
    *v += gap > 96 ? 96 : gap < -96 ? -96 : gap;
    return 1;
}

void light_step(int dt)
{
    const int was = hurt;
    int moved;
    if (hurt > 0) hurt -= dt;
    wait += dt;
    if (wait >= 9) {
        wait = 0;
        moved = nearer(&now.r, mood[wanted].r) + nearer(&now.g, mood[wanted].g) + nearer(&now.b, mood[wanted].b)
              + nearer(&now.zr, mood[wanted].zr) + nearer(&now.zg, mood[wanted].zg) + nearer(&now.zb, mood[wanted].zb);
        if (moved) { apply(); sky(); return; }
    }
    if (was > 0 && hurt <= 0) apply();
}

void light_hurt(void)
{
    hurt = 12;
    apply();
}

/* ----------------------------------------------------------------------- map */

void draw_map(const rl_map *map)
{
    /* The half-size colours, from the first band that has them. */
    const rl_band *b = map->bands;
    const rl_u32 page = 0x06000000 + (REG16(0x04000000) & 0x10 ? 0xA000 : 0);
    const rl_u8 *colours;
    while (b->log2_size != 9) b++;
    colours = b->planes + (1 << 18);
    for (int y = 0; y < 160; y++)
        for (int x = 0; x < 240; x += 2) {
            const int row = (y * 512 / 160) << 9;
            rl_u16 c = 0;
            if (x >= 40 && x < 200)
                c = (rl_u16)(colours[row + (x - 40) * 16 / 5] | colours[row + (x - 39) * 16 / 5] << 8);
            REG16(page + y * 240 + x) = c;
        }
}
