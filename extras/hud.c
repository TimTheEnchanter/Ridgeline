/* SPDX-License-Identifier: MIT */
#include "hud.h"
#include "font.h"

#define REG16(a) (*(volatile rl_u16 *)(a))
#define FIRST_TILE 512                  /* bitmap modes leave sprites the upper half */

static rl_u16 shadow[128 * 4] __attribute__((section(".sbss"), aligned(4)));    /* EWRAM */
static int used;
static volatile int ready;

void hud_init(void)
{
    static const rl_u16 colours[4] = { RL_RGB(31, 31, 30), RL_RGB(31, 26, 10), RL_RGB(31, 11, 9), RL_RGB(16, 30, 14) };
    volatile rl_u32 *tiles = (volatile rl_u32 *)0x06014000;
    for (int i = 0; i < 4; i++) {
        REG16(0x05000200 + i * 32 + 2) = RL_RGB(2, 2, 4);
        REG16(0x05000200 + i * 32 + 4) = colours[i];
    }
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
    hud_begin();
    hud_end();
    hud_vblank();
    REG16(0x04000000) |= 0x1040;                    /* sprites on, tiles in one row */
}

void hud_vblank(void)
{
    if (!ready) return;
    for (int i = 0; i < 128 * 4; i++) REG16(0x07000000 + i * 2) = shadow[i];
    ready = 0;
}

void hud_begin(void)
{
    while (ready) {}                                /* the last ones are not shown yet */
    used = 0;
}

void hud_end(void)
{
    for (int i = used; i < 128; i++) shadow[i * 4] = 0x0200;        /* hidden */
    ready = 1;
}

void hud_sprite(int a0, int a1, int a2)
{
    if (used == 128) return;
    shadow[used * 4] = (rl_u16)a0;
    shadow[used * 4 + 1] = (rl_u16)a1;
    shadow[used * 4 + 2] = (rl_u16)a2;
    used++;
}

int hud_text(int x, int y, const char *s, int colour)
{
    for (; *s; s++, x += 6) {
        const int c = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
        if (c > 32 && c < 96 && x > -8 && x < 240 && y > -8 && y < 160)
            hud_sprite(y & 255, x & 511, (FIRST_TILE + c - 32) | colour << 12);
    }
    return x;
}

void hud_centred(int y, const char *s, int colour)
{
    int n = 0;
    while (s[n]) n++;
    hud_text(120 - n * 3, y, s, colour);
}

int hud_number(int x, int y, unsigned n, int digits, int colour)
{
    char s[11];
    int at = 10;
    s[at] = 0;
    do { s[--at] = (char)('0' + n % 10); n /= 10; } while (at && (n || 10 - at < digits));
    return hud_text(x, y, s + at, colour);
}
