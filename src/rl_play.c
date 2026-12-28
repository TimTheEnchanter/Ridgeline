/* SPDX-License-Identifier: MIT */
/* Ridgeline: helpers for game play. */
#include "rl_internal.h"

rl_s32 rl_offset(rl_s32 a, rl_s32 b)
{
    const int wrap = 16 - rl__map->log2_size;
    return (rl_s32)((rl_u32)(b - a) << wrap) >> wrap;
}

rl_u16 rl_angle(rl_s32 dx, rl_s32 dy)
{
    rl_u32 x = dx < 0 ? -(rl_u32)dx : (rl_u32)dx, y = dy < 0 ? -(rl_u32)dy : (rl_u32)dy;
    rl_u32 big = x > y ? x : y, small = x > y ? y : x;
    int t, a;
    if (!big) return 0;
    while (big >= 1u << 17) { big >>= 1; small >>= 1; }
    t = (int)((small << 14) / big);                 /* 0..16384 */
    a = (t * (8192 + (2847 * (16384 - t) >> 14))) >> 14;    /* arc tangent, 0..8192 */
    if (x > y) a = 16384 - a;                       /* from north towards east */
    if (dy > 0) a = 32768 - a;
    return (rl_u16)(dx < 0 ? -a : a);
}

int rl_facing(rl_s32 x, rl_s32 y, rl_u16 yaw, int sides)
{
    const rl_u16 to_camera = rl_angle(rl_offset(x, rl__camera.x), rl_offset(y, rl__camera.y));
    const rl_u32 turn = (rl_u16)(to_camera - yaw);
    return (int)((turn * (rl_u32)sides + 32768) >> 16) % sides;
}

/* First step at which a line is under the ground, or 0. */
static IWRAM_CODE __attribute__((optimize("O3")))
int walk(rl_s32 x, rl_s32 y, rl_s32 h, rl_s32 dx, rl_s32 dy, rl_s32 dh, int steps)
{
    const int bits = rl__map->log2_size, mask = (1 << bits) - 1;
    for (int i = 1; i <= steps; i++) {
        x += dx; y += dy; h += dh;
        if (rl__texel(0, (x >> 16) & mask, (y >> 16) & mask) << 16 > h) return i;
    }
    return 0;
}

int rl_can_see(rl_s32 x1, rl_s32 y1, rl_s32 h1, rl_s32 x2, rl_s32 y2, rl_s32 h2)
{
    const rl_s32 dx = rl_offset(x1, x2), dy = rl_offset(y1, y2);
    const int ax = (dx < 0 ? -dx : dx) >> 16, ay = (dy < 0 ? -dy : dy) >> 16;
    int steps = (ax > ay ? ax : ay) + 1;
    if (steps > 128) steps = steps / 2;             /* every other texel is enough */
    return !walk(x1, y1, h1, dx / steps, dy / steps, (h2 - h1) / steps, steps - 1);
}

void rl_aim(int sx, int sy, rl_ray *out)
{
    const int px = sx - 120, tilt = rl__tilt;
    const int across = px * 65536 / rl__focal;
    const int s = rl_sin(rl__camera.yaw), c = rl_cos(rl__camera.yaw);
    out->x = rl__camera.x;
    out->y = rl__camera.y;
    out->height = rl__camera.height;
    out->dx = s * 4 + (int)(((long long)across * c) >> 14);
    out->dy = -c * 4 + (int)(((long long)across * s) >> 14);
    out->dheight = ((rl__horizon - sy) * 65536 - px * tilt * 4) / rl__vfocal;
}

static int root(rl_u32 n)
{
    rl_u32 r = 0;
    for (rl_u32 bit = 1u << 15; bit; bit >>= 1)
        if ((r + bit) * (r + bit) <= n) r += bit;
    return (int)r;
}

/* Where a ray enters an upright cylinder, in 24.8 steps, or -1. */
typedef struct { int dx, dy, dh, length, square; } rl_way;  /* 20.12 each */

static int enters(const rl_way *w, const rl_ray *ray, rl_s32 x, rl_s32 y, rl_s32 height,
                  const rl_image *image, int on_ground, int nearest)
{
    const int cx = rl_offset(ray->x, x) >> 8, cy = rl_offset(ray->y, y) >> 8;   /* 24.8 */
    const int radius = image->world_width * 3 >> 3;
    const int along = (cx * w->dx + cy * w->dy) >> 12, off = (cx * w->dy - cy * w->dx) >> 12;
    int half, in, out, low, high, base;
    /* along and off are still scaled by the length of a step */
    const int limit = radius * w->length >> 12;
    if (along < 0 || off > limit || off < -limit) return -1;
    if (cx * cx + cy * cy < radius * radius) return -1;     /* starts inside */
    half = root((rl_u32)(limit * limit - off * off));
    in = (along - half) * 256 / (w->square >> 4);           /* square >> 4 is 24.8 */
    out = (along + half) * 256 / (w->square >> 4);
    if (in < 0) in = 0;
    if (in >= nearest) return -1;
    if (on_ground) height += rl_height(x, y);
    base = height >> 8;
    low = (ray->height >> 8) + (in * w->dh >> 12);
    high = (ray->height >> 8) + (out * w->dh >> 12);
    if (low > high) { int swap = low; low = high; high = swap; }
    if (high < base || low > base + image->world_height) return -1;
    return in;
}

int rl_trace(const rl_ray *ray, int steps, const rl_object *objects, int count,
             const rl_scenery *scenery, rl_hit *hit)
{
    int nearest = steps << 8, i;                    /* 24.8 */
    rl_way w;

    hit->kind = RL_HIT_NOTHING;
    hit->index = 0;
    i = walk(ray->x, ray->y, ray->height, ray->dx, ray->dy, ray->dheight, steps);
    if (i) {
        /* Close in on the surface between the last two steps. */
        int low = (i - 1) << 8, high = i << 8;
        while (high - low > 16) {
            const int mid = (low + high) >> 1;
            const rl_s32 x = ray->x + (int)(((long long)ray->dx * mid) >> 8);
            const rl_s32 y = ray->y + (int)(((long long)ray->dy * mid) >> 8);
            const int mask = (1 << rl__map->log2_size) - 1;
            const rl_s32 h = ray->height + (int)(((long long)ray->dheight * mid) >> 8);
            if (rl__texel(0, (x >> 16) & mask, (y >> 16) & mask) << 16 > h) high = mid; else low = mid;
        }
        nearest = high;
        hit->kind = RL_HIT_GROUND;
    }

    w.dx = ray->dx >> 4;
    w.dy = ray->dy >> 4;
    w.dh = ray->dheight >> 4;
    w.square = (w.dx * w.dx + w.dy * w.dy) >> 12;
    w.length = root((rl_u32)w.square << 12);
    if (w.square >= 16) {                           /* not straight up or down */
        for (i = 0; objects && i < count; i++) {
            const rl_object *o = &objects[i];
            int at;
            if (!o->image) continue;
            at = enters(&w, ray, o->x, o->y, o->height, o->image, o->flags & RL_ON_GROUND, nearest);
            if (at >= 0) { nearest = at; hit->kind = RL_HIT_OBJECT; hit->index = i; }
        }
        if (scenery) {
            /* Walk the grid. Half a cell at a time, with a margin for width. */
            const int shift = rl__map->log2_size - 4 + 16, margin = 8;
            const int pace = ((1 << (shift - 17)) << 12) / w.length + 1;   /* steps per half cell */
            int seen[4] = { -1, -1, -1, -1 }, turn = 0;
            for (int s = 0; s << 8 <= nearest + (pace << 8); s += pace) {
                const rl_s32 x = ray->x + ray->dx * s, y = ray->y + ray->dy * s;
                for (int k = 0; k < 4; k++) {
                    const int cx = ((x + (k & 1 ? margin : -margin) * 65536) >> shift) & 15;
                    const int cy = ((y + (k & 2 ? margin : -margin) * 65536) >> shift) & 15;
                    const int cell = cy << 4 | cx;
                    if (cell == seen[0] || cell == seen[1] || cell == seen[2] || cell == seen[3]) continue;
                    seen[turn++ & 3] = cell;
                    for (i = scenery->cells[cell]; i < scenery->cells[cell + 1]; i++) {
                        const rl_prop *p = &scenery->props[i];
                        int at;
                        if (scenery->removed && scenery->removed[i >> 3] >> (i & 7) & 1) continue;
                        at = enters(&w, ray, p->x << 16, p->y << 16, 0, scenery->images[p->image], 1, nearest);
                        if (at >= 0) { nearest = at; hit->kind = RL_HIT_SCENERY; hit->index = i; }
                    }
                }
            }
        }
    }
    hit->distance = nearest << 8;
    hit->x = ray->x + (int)(((long long)ray->dx * nearest) >> 8);
    hit->y = ray->y + (int)(((long long)ray->dy * nearest) >> 8);
    hit->height = ray->height + (int)(((long long)ray->dheight * nearest) >> 8);
    return hit->kind;
}

int rl_remove_scenery(const rl_scenery *scenery, rl_s32 x, rl_s32 y, int radius)
{
    const int shift = rl__map->log2_size - 4 + 16;
    const int x0 = (x - radius * 65536) >> shift, x1 = (x + radius * 65536) >> shift;
    const int y0 = (y - radius * 65536) >> shift, y1 = (y + radius * 65536) >> shift;
    int gone = 0;
    if (!scenery->removed) return 0;
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++) {
            const int cell = (cy & 15) << 4 | (cx & 15);
            for (int i = scenery->cells[cell]; i < scenery->cells[cell + 1]; i++) {
                const int dx = rl_offset(x, scenery->props[i].x << 16) >> 12;       /* 28.4 */
                const int dy = rl_offset(y, scenery->props[i].y << 16) >> 12;
                if (dx * dx + dy * dy > radius * radius * 256 || scenery->removed[i >> 3] >> (i & 7) & 1) continue;
                scenery->removed[i >> 3] |= (rl_u8)(1 << (i & 7));
                gone++;
            }
        }
    return gone;
}
