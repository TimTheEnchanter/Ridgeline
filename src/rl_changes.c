/* SPDX-License-Identifier: MIT */
/* Ridgeline: ground that changes during play.
 *
 * The map is divided into 32x32 blocks. When something changes a block, its part
 * of every plane is copied to RAM and rl__slots says where. The renderer looks
 * at that table only in bands where a changed block is in view. */
#include "rl_internal.h"

#define BLOCKS (1 << RL_BLOCKS_LOG2)

extern const char rl__udiv[];
extern const rl_s16 rl_sine_table[1024];
extern const char *const rl_changed_code[5], *const rl_changed_double[5];

rl_u8 rl__slots[BLOCKS * BLOCKS];                   /* in IWRAM, for speed */
static rl_u16 g_owner[255] EWRAM_BSS;               /* block held by slot n; 0xFFFF free */
static rl_u32 g_bands[RL_MAX_BANDS][2];
static int g_count;

static rl_u16 g_columns[RL_COLUMNS];
static int find(void) IWRAM_CODE;
static rl_u32 march(const void *, rl_u32, rl_u32, int);

static const rl_changes g_changes = {
    rl__slots, g_bands, rl_changed_code, rl_changed_double, g_columns, find, march
};

/* True if band n is the first to use its planes. */
static int is_first(int n)
{
    for (int i = 0; i < n; i++)
        if (rl__map->bands[i].planes == rl__map->bands[n].planes) return 0;
    return 1;
}

int rl_set_changes(void *memory, unsigned bytes)
{
    rl_u32 at = ((rl_u32)memory + 3) & ~3u;
    unsigned block = 0;
    const int n = rl__map->band_count;

    rl__changes = 0;
    rl__touched = 0;
    g_count = 0;
    if (!memory) return 0;
    for (int i = 0; i < n; i++)
        if (is_first(i)) block += 2u << ((rl__map->bands[i].log2_size - RL_BLOCKS_LOG2) * 2);
    g_count = bytes < 4 ? 0 : (int)((bytes - (at - (rl_u32)memory)) / block);
    if (g_count > 254) g_count = 254;
    for (int i = 0; i < n; i++) {
        const unsigned size = 2u << ((rl__map->bands[i].log2_size - RL_BLOCKS_LOG2) * 2);
        g_bands[i][0] = (rl_u32)rl__map->bands[i].planes;
        if (is_first(i)) {
            g_bands[i][1] = at - size;              /* slots count from 1 */
            at += size * (unsigned)g_count;
        } else {
            for (int j = 0; j < i; j++)
                if (g_bands[j][0] == g_bands[i][0]) g_bands[i][1] = g_bands[j][1];
        }
    }
    rl_restore_ground();
    if (g_count) rl__changes = &g_changes;
    return g_count;
}

void rl_restore_ground(void)
{
    for (int i = 0; i < BLOCKS * BLOCKS; i++) rl__slots[i] = 0;
    for (int i = 0; i < 255; i++) g_owner[i] = 0xFFFF;
    rl__max_height = rl__map->max_height;
}

/* A block's centre as seen by the camera, in whole texels. */
static void locate(int block, int *ahead, int *side)
{
    const int in = rl__map->log2_size - RL_BLOCKS_LOG2;
    const rl_s32 x = ((block & (BLOCKS - 1)) << in) + (1 << in >> 1);
    const rl_s32 y = ((block >> RL_BLOCKS_LOG2) << in) + (1 << in >> 1);
    const int dx = rl_offset(rl__camera.x, x << 16) >> 16;
    const int dy = rl_offset(rl__camera.y, y << 16) >> 16;
    const int s = rl_sin(rl__camera.yaw), c = rl_cos(rl__camera.yaw);
    *ahead = (dx * s - dy * c) >> 14;
    *side = (dx * c + dy * s) >> 14;
}

static int in_view(int block)
{
    /* Half a block's diagonal, and room for one coarse sample. */
    const int reach = (3 << (rl__map->log2_size - RL_BLOCKS_LOG2) >> 2) + 8;
    int ahead, side;
    locate(block, &ahead, &side);
    if (side < 0) side = -side;
    return ahead >= -reach && ahead - reach <= rl__depth[rl__distance]
        && (side - reach * 2) * rl__focal <= ahead * 120;
}

/* For every column, which bands might sample a changed block? A block turned to
 * the camera's axes fits in a box; the box's edges give the columns. */
static __attribute__((optimize("Os"))) int find(void)
{
    rl_u32 (*const udiv)(rl_u32, rl_u32) = (rl_u32 (*)(rl_u32, rl_u32))rl__udiv;
    const int in = rl__map->log2_size - RL_BLOCKS_LOG2, wrap = 32 - rl__map->log2_size;
    const int s = rl_sine_table[rl__camera.yaw >> 6], c = rl_sine_table[(rl_u16)(rl__camera.yaw + 0x4000) >> 6];
    const int reach = (((1 << in >> 1) * ((s < 0 ? -s : s) + (c < 0 ? -c : c))) >> 14) + 3;
    const int cam_x = rl__camera.x >> 16, cam_y = rl__camera.y >> 16, focal = rl__focal;
    int all = 0;

    for (int x = 0; x < RL_COLUMNS; x++) g_columns[x] = 0;
    for (int i = 1; i <= g_count; i++) {
        const int block = g_owner[i];
        int dx, dy, ahead, side, low, high;
        if (block == 0xFFFF) continue;
        dx = (((block & (BLOCKS - 1)) << in) + (1 << in >> 1) - cam_x) << wrap >> wrap;
        dy = (((block >> RL_BLOCKS_LOG2) << in) + (1 << in >> 1) - cam_y) << wrap >> wrap;
        ahead = (dx * s - dy * c) >> 14;
        side = (dx * c + dy * s) >> 14;
        low = side - reach;
        high = side + reach;
        if (ahead + reach < 0) continue;
        for (int b = 0; b < rl__distance; b++) {
            int near = ahead - reach, far = ahead + reach, first, last, z;
            if (far < rl__depth[b]) break;
            if (near > rl__depth[b + 1]) continue;
            if (near < rl__depth[b] + 1) near = rl__depth[b] + 1;
            if (far > rl__depth[b + 1]) far = rl__depth[b + 1];
            if (far < near) far = near;
            /* Pixel offsets from the centre: side * focal / depth, at its widest. */
            z = low < 0 ? near : far;
            first = low < 0 ? -(int)udiv((rl_u32)(-low * focal), (rl_u32)z) - 1 : (int)udiv((rl_u32)(low * focal), (rl_u32)z);
            z = high < 0 ? far : near;
            last = high < 0 ? -(int)udiv((rl_u32)(-high * focal), (rl_u32)z) : (int)udiv((rl_u32)(high * focal), (rl_u32)z) + 1;
            first = (first + 118) >> 1;
            last = (last + 120) >> 1;
            if (first < 0) first = 0;
            if (last > RL_COLUMNS - 1) last = RL_COLUMNS - 1;
            if (first > last) continue;
            all |= 1 << b;
            for (; first <= last; first++) g_columns[first] |= (rl_u16)(1 << b);
        }
    }
    return all;
}

/* Follows a ray like rl_march_ground, through changed ground. */
static IWRAM_CODE __attribute__((optimize("O2")))
rl_u32 march(const void *what, rl_u32 at, rl_u32 bottom, int column)
{
    const rl_march *m = what;
    const int bits = rl__map->bands[m->band].log2_size, in = bits - RL_BLOCKS_LOG2;
    const int down = 32 - bits, mask = (1 << in) - 1;
    const rl_u8 *ram = (const rl_u8 *)g_bands[m->band][1];
    const rl_u8 *plane = m->plane;
    const int row = (int)((bottom - at) * 0x8889u >> 23);
    const rl_s32 du = m->du + m->du_add * column, dv = m->dv + m->dv_add * column;
    rl_u32 u = m->u + (rl_u32)(m->u_add * column), v = m->v + (rl_u32)(m->v_add * column);
    rl_s32 slope = m->slope + m->slope_add * column + row * m->row;
    rl_s32 ray = m->eye + slope * m->start, rowinc = m->row * m->start;
    const rl_s32 steprow = m->row << m->log2_step;

    slope <<= m->log2_step;
    for (int n = m->samples; n > 0; n--) {
        int slot, xi, yi, ground;
        u += du; v += dv; ray += slope; rowinc += steprow;
        slot = rl__slots[(v >> 27) << 5 | u >> 27];
        xi = (int)(u >> down);
        yi = (int)(v >> down);
        ground = slot ? ram[(slot << (in * 2 + 1)) + ((yi & mask) << in) + (xi & mask)]
                      : plane[yi << bits | xi];
        ground <<= 16;
        while (ray < ground && at > m->limit) {
            ray += rowinc;
            slope += steprow;
            at -= STRIDE;
        }
        if (at <= m->limit) break;
    }
    return at;
}

/* ------------------------------------------------------------- changing */

static IWRAM_CODE __attribute__((optimize("Os"))) void copy_block(int slot, int block)
{
    for (int i = 0; i < rl__map->band_count; i++) {
        const int bits = rl__map->bands[i].log2_size, in = bits - RL_BLOCKS_LOG2;
        const int side = 1 << in;
        const rl_u8 *from = rl__map->bands[i].planes
                          + ((block >> RL_BLOCKS_LOG2) << (in + bits)) + ((block & (BLOCKS - 1)) << in);
        rl_u8 *to = (rl_u8 *)g_bands[i][1] + (slot << (in * 2 + 1));
        int again = 0;
        for (int j = 0; j < i; j++) again |= g_bands[j][0] == g_bands[i][0];
        if (again) continue;
        for (int half = 0; half < 2; half++, from += (1 << bits * 2) - (side << bits))
            for (int y = 0; y < side; y++, from += 1 << bits, to += side) {
                if (in >= 2)
                    for (int x = 0; x < side; x += 4) *(rl_u32 *)(to + x) = *(const rl_u32 *)(from + x);
                else
                    for (int x = 0; x < side; x++) to[x] = from[x];
            }
    }
}

/* The blocks that the change in progress covers. */
static struct { int x, y, across, down; } g_wanted;

static int is_wanted(int block)
{
    return (((block & (BLOCKS - 1)) - g_wanted.x) & (BLOCKS - 1)) < g_wanted.across
        && (((block >> RL_BLOCKS_LOG2) - g_wanted.y) & (BLOCKS - 1)) < g_wanted.down;
}

/* Makes sure a block has a copy in RAM. */
static int claim(int block)
{
    int slot = rl__slots[block], far = -1;
    if (slot) return 1;
    for (slot = 1; slot <= g_count && g_owner[slot] != 0xFFFF; slot++) {}
    if (slot > g_count) {                           /* full: give up the farthest unseen */
        slot = 0;
        for (int i = 1; i <= g_count; i++) {
            int ahead, side, d;
            if (is_wanted(g_owner[i]) || in_view(g_owner[i])) continue;
            locate(g_owner[i], &ahead, &side);
            d = ahead * ahead + side * side;
            if (d > far) { far = d; slot = i; }
        }
        if (!slot) return 0;
        rl__slots[g_owner[slot]] = 0;
    }
    copy_block(slot, block);
    g_owner[slot] = (rl_u16)block;
    rl__slots[block] = (rl_u8)slot;
    return 1;
}

/* Where a texel of a changed block lives. Colours follow heights. */
static inline rl_u8 *spot(int band, int xi, int yi)
{
    const int in = rl__map->bands[band].log2_size - RL_BLOCKS_LOG2, mask = (1 << in) - 1;
    const int slot = rl__slots[(yi >> in) << RL_BLOCKS_LOG2 | xi >> in];
    return (rl_u8 *)g_bands[band][1] + (slot << (in * 2 + 1)) + ((yi & mask) << in) + (xi & mask);
}

static IWRAM_CODE void shape(int cx, int cy, int radius, rl_shaper shaper, void *data)
{
    const int bits = rl__map->log2_size, mask = (1 << bits) - 1;
    const int colours = 1 << (bits - RL_BLOCKS_LOG2) * 2;

    for (int dy = -radius; dy <= radius; dy++)
        for (int dx = -radius; dx <= radius; dx++) {
            rl_u8 *at = spot(0, (cx + dx) & mask, (cy + dy) & mask);
            rl_texel t = { at[0], at[colours] };
            shaper(&t, dx, dy, data);
            at[0] = t.height;
            at[colours] = t.colour;
            if (t.height > rl__max_height) rl__max_height = t.height;
        }

    /* Bring the smaller planes into line, level by level. */
    for (int level = 1; level < 5; level++) {
        const int span = 1 << level, small = bits - level;
        int used = 0;
        for (int i = 0; i < rl__map->band_count; i++) used |= rl__map->bands[i].log2_size == small;
        if (!used) continue;
        for (int y = (cy - radius) >> level; y <= (cy + radius) >> level; y++)
            for (int x = (cx - radius) >> level; x <= (cx + radius) >> level; x++) {
                const int fx = (x << level) & mask, fy = (y << level) & mask;
                const int m = (1 << small) - 1, in = small - RL_BLOCKS_LOG2;
                const int colour = spot(0, fx + span / 2, fy + span / 2)[colours];
                int sum = 0;
                for (int j = 0; j < span; j++) {
                    const rl_u8 *row = spot(0, fx, fy + j);     /* never crosses a block */
                    for (int i = 0; i < span; i++) sum += row[i];
                }
                sum = (sum + (1 << level * 2 >> 1)) >> level * 2;
                for (int i = 0; i < rl__map->band_count; i++)
                    if (rl__map->bands[i].log2_size == small) {
                        rl_u8 *at = spot(i, x & m, y & m);
                        at[0] = (rl_u8)sum;
                        at[1 << in * 2] = rl__map->tints[(i + 1) * 256 + colour];
                    }
            }
    }
}

int rl_shape(rl_s32 x, rl_s32 y, int radius, rl_shaper shaper, void *data)
{
    const int in = rl__map->log2_size - RL_BLOCKS_LOG2;
    const int cx = x >> 16, cy = y >> 16;
    if (!rl__changes) return 0;
    g_wanted.x = (cx - radius) >> in;
    g_wanted.y = (cy - radius) >> in;
    g_wanted.across = ((cx + radius) >> in) - g_wanted.x + 1;
    g_wanted.down = ((cy + radius) >> in) - g_wanted.y + 1;
    for (int j = 0; j < g_wanted.down; j++)
        for (int i = 0; i < g_wanted.across; i++)
            if (!claim(((g_wanted.y + j) & (BLOCKS - 1)) << RL_BLOCKS_LOG2 | ((g_wanted.x + i) & (BLOCKS - 1))))
                return 0;
    shape(cx, cy, radius, shaper, data);
    return 1;
}

typedef struct { int height, square, scorch, lowest; const rl_u8 *burnt; } rl_hole;

static IWRAM_CODE void hollow(rl_texel *t, int dx, int dy, void *data)
{
    const rl_hole *hole = data;
    const int d = dx * dx + dy * dy;
    if (d < hole->square) {
        int left = (hole->square - d) << 4, root = 0;   /* depth of the ball here, 28.4 */
        for (int bit = 1 << 9; bit; bit >>= 1)
            if ((root + bit) * (root + bit) <= left << 4) root += bit;
        root = (hole->height - root * 16) >> 8;
        if (root < hole->lowest) root = hole->lowest;
        if (t->height > root) {
            t->height = (rl_u8)root;
            t->colour = hole->burnt[t->colour];
            if (d * 2 < hole->square && ((dx * 5) ^ (dy * 3)) & 3) t->colour = hole->burnt[t->colour];
        }
    } else if (d < hole->scorch && t->height > hole->lowest && ((dx * 7) ^ (dy * 13)) & 2) {
        t->colour = hole->burnt[t->colour];
    }
}

int rl_blast(rl_s32 x, rl_s32 y, rl_s32 height, int radius, int lowest)
{
    rl_hole hole;
    if (radius < 1) radius = 1;
    if (radius > 24) radius = 24;
    hole.height = height >> 8;
    hole.square = radius * radius;
    hole.scorch = (radius + 2) * (radius + 2);
    hole.lowest = lowest;
    hole.burnt = rl__map->tints;
    return rl_shape(x, y, radius + 2, hollow, &hole);
}

int rl_find_colour(rl_u16 rgb)
{
    int best = 1, least = 1 << 30;
    for (int i = 1; i < 256; i++) {
        const int c = rl__map->palette[i];
        const int r = (c & 31) - (rgb & 31), g = (c >> 5 & 31) - (rgb >> 5 & 31), b = (c >> 10 & 31) - (rgb >> 10 & 31);
        const int d = r * r * 3 + g * g * 4 + b * b * 2;
        if (d < least) { least = d; best = i; }
    }
    return best;
}
