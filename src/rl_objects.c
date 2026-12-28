/* SPDX-License-Identifier: MIT */
/* Ridgeline: pictures standing in the world.
 *
 * An object is drawn in the same 2-pixel columns as the terrain. For each
 * column, the terrain renderer has recorded how high the ground reached at the
 * end of every band. From the last band that ends in front of the object, the
 * ray is followed on to the object's own depth, which gives the exact row where
 * nearer ground hides it. */
#include "rl_internal.h"

extern const char rl_object_column[], rl__udiv[];

#define FAST IWRAM_CODE __attribute__((optimize("O3")))
#define MULSHIFT(a, b, n) ((int)(((long long)(a) * (b)) >> (n)))

/* Waiting: in view, not yet looked at closely. Kept in lists by depth, which
 * sorts them for free. */
#define POOL 254
#define KEPT 32                     /* places that scenery may not take */
#define BUCKETS 256
typedef struct {
    rl_u32 ahead_next;              /* depth, 24.8 texels; link in the top byte */
    int side;                       /* sideways distance, 24.8 */
    const void *source;             /* an rl_object, or an rl_prop... */
    const rl_scenery *scenery;      /* ...if it came from here */
} rl_candidate;

/* Chosen: projected, and known to show at least a little. */
typedef struct {
    const rl_image *image;
    int ahead, left, top, wide;     /* the last three in 24.8 pixels */
    int step;                       /* image pixels per screen row, 16.16 */
    int rows;                       /* screen rows per image pixel, 16.16 */
    rl_u8 band, flags;
} rl_chosen;

static rl_candidate g_pool[POOL] EWRAM_BSS;
static rl_chosen g_chosen[RL_MAX_OBJECTS] EWRAM_BSS;
static rl_u8 g_bucket[BUCKETS];             /* 1 + first pool entry, 0 = empty */
static int g_waiting;
static int g_object_bands = 7, g_object_columns = 180, g_scenery_near = 3;
static rl_u16 g_colours[RL_MAX_BANDS][64];  /* fast copy of the map's table */

void rl__objects_set_map(void)
{
    if (rl__map->object_colours)
        for (int i = 0; i < rl__map->band_count * 64; i++)
            g_colours[0][i] = rl__map->object_colours[i];
}

void rl_set_object_detail(int bands, int columns)
{
    g_object_bands = bands < 1 ? 1 : bands;
    g_object_columns = columns;
}

void rl_set_scenery_near(int texels) { g_scenery_near = texels < 3 ? 3 : texels; }

/* ------------------------------------------------------------ gathering */

typedef struct {
    int cam_x, cam_y;               /* 24.8 */
    int sin, cos;                   /* 2.12 */
    int wrap, limit, near, focal, bucket_shift;
} rl_view;
static rl_view g_view;

static int set_up_view(void)
{
    int bands = rl__distance < g_object_bands ? rl__distance : g_object_bands;
    int shift = 0;
    g_view.cam_x = rl__camera.x >> 8;
    g_view.cam_y = rl__camera.y >> 8;
    g_view.sin = rl_sin(rl__camera.yaw) >> 2;
    g_view.cos = rl_cos(rl__camera.yaw) >> 2;
    g_view.wrap = 24 - rl__map->log2_size;
    g_view.limit = rl__depth[bands] << 8;
    g_view.near = g_scenery_near << 8;
    g_view.focal = rl__focal;
    while (g_view.limit >> shift > BUCKETS) shift++;
    g_view.bucket_shift = shift;
    return rl__map->object_colours != 0;
}

/* Keeps an object if it is ahead and within the sides of the view.
 * x, y in 24.8 texels. */
static inline __attribute__((always_inline))
void consider(const rl_view *w, int x, int y, const rl_image *image,
              const void *source, const rl_scenery *scenery)
{
    int dx = (int)((rl_u32)(x - w->cam_x) << w->wrap) >> w->wrap;
    int dy = (int)((rl_u32)(y - w->cam_y) << w->wrap) >> w->wrap;
    int ahead = (dx * w->sin - dy * w->cos) >> 12;
    int side, across;
    rl_u8 *head;
    rl_candidate *o;

    if (ahead < (scenery ? w->near : 3 << 8) || ahead >= w->limit) return;
    side = (dx * w->cos + dy * w->sin) >> 12;
    across = (side < 0 ? -side : side) - (image->world_width >> 1);
    if (across * w->focal > ahead * 120) return;
    if (g_waiting >= (scenery ? POOL - KEPT : POOL)) return;
    o = &g_pool[g_waiting++];
    head = &g_bucket[ahead >> w->bucket_shift];
    o->ahead_next = (rl_u32)ahead | (rl_u32)*head << 24;
    *head = (rl_u8)g_waiting;
    o->side = side;
    o->source = source;
    o->scenery = scenery;
}

static FAST void gather_objects(const rl_object *o, int count)
{
    const rl_view w = g_view;
    for (; count > 0; count--, o++)
        if (o->image)
            consider(&w, o->x >> 8, o->y >> 8, o->image, o, 0);
}

static FAST void gather_cell(const rl_scenery *s, const rl_prop *p, const rl_prop *end)
{
    const rl_view w = g_view;
    if (s->removed) {
        int n = p - s->props;
        for (; p < end; p++, n++)
            if (!(s->removed[n >> 3] >> (n & 7) & 1))
                consider(&w, p->x << 8, p->y << 8, s->images[p->image], p, s);
        return;
    }
    for (; p < end; p++)
        consider(&w, p->x << 8, p->y << 8, s->images[p->image], p, s);
}

void rl_add_objects(const rl_object *o, int count)
{
    if (set_up_view()) gather_objects(o, count);
}

static IWRAM_CODE void gather_scenery(const rl_scenery *s)
{
    int cell, reach, cx, cy, margin, shift, far;
    shift = rl__map->log2_size - 4;                 /* texels per cell, log2 */
    cell = 1 << shift;
    cx = g_view.cam_x >> (8 + shift);
    cy = g_view.cam_y >> (8 + shift);
    margin = (cell * 3 >> 2) << 8;                  /* half a diagonal, rounded up */
    /* The far corners of the view are 1.25 times its depth away at most. */
    far = ((g_view.limit >> 8) * 5 >> 2);
    reach = (far + cell - 1) >> shift;
    if (reach > 8) reach = 8;
    /* Nearest rings of cells first, so a full pool loses only distant things. */
    for (int ring = 0; ring <= reach; ring++)
        for (int j = -ring; j <= ring; j++)
            for (int i = -ring; i <= ring; i += (j == -ring || j == ring) ? 1 : ring * 2) {
                int dx, dy, ahead, side, n;
                if (i == 8 || j == 8) continue;     /* the same cells as -8 */
                dx = (((cx + i) << shift) + (cell >> 1)) * 256 - g_view.cam_x;
                dy = (((cy + j) << shift) + (cell >> 1)) * 256 - g_view.cam_y;
                /* Is any of this cell inside the wedge the camera sees? */
                ahead = (dx * g_view.sin - dy * g_view.cos) >> 12;
                if (ahead < -margin || ahead - margin > g_view.limit) continue;
                side = (dx * g_view.cos + dy * g_view.sin) >> 12;
                if (side < 0) side = -side;
                if ((side - margin * 2) * g_view.focal > ahead * 120) continue;
                n = ((cy + j) & 15) << 4 | ((cx + i) & 15);
                if (s->cells[n] != s->cells[n + 1])
                    gather_cell(s, s->props + s->cells[n], s->props + s->cells[n + 1]);
            }
}

void rl_add_scenery(const rl_scenery *s)
{
    if (set_up_view()) gather_scenery(s);
}

/* ------------------------------------------------------------- drawing */

extern const char rl_march_ground[];
extern const char *const rl_march_code[5];
typedef rl_u32 (*ground_finder)(const void *, rl_u32 at, rl_u32 bottom, int column);

typedef void (*column_drawer)(rl_u32 dst, rl_u32 last, const rl_u8 *texels,
                              rl_u32 v, rl_u32 step, const rl_u16 *colours);

static FAST void draw_object(const rl_chosen *o)
{
    const rl_frame *f = &rl__frame;
    const rl_image *image = o->image;
    const column_drawer draw = (column_drawer)rl_object_column;
    const rl_u16 *colours = g_colours[o->band];
    const int tilt = rl__tilt, depth = o->ahead >> 8;
    rl_u32 *tops = f->tops;
    int tw = image->width, th = image->height, level = 0;
    int vstep = o->step, rows = o->rows, ustep;
    int c = (o->left + 256) >> 9;                   /* first column whose centre is inside */
    int end = (o->left + o->wide - 257) >> 9;       /* and the last */
    const rl_u8 *trims, *pixels;
    const rl_u16 *changed = rl__touched >> o->band & 1 ? rl__changes->columns : 0;
    const rl_band *b = &rl__map->bands[o->band];
    /* Ground recorded before and after the object's band. */
    const rl_u32 *before = rl__clip[o->band < f->first ? f->first : o->band];
    const rl_u32 *after = o->band < f->first ? before : before + RL_COLUMNS;
    rl_march m;
    int u;

    while (level < 2 && vstep > 0x18000) {
        level++; tw >>= 1; th >>= 1; vstep >>= 1; rows <<= 1;
    }
    trims = image->levels[level];
    pixels = trims + tw * 2;
    if (c < 0) c = 0;
    if (end > RL_COLUMNS - 1) end = RL_COLUMNS - 1;
    ustep = MULSHIFT(o->step >> level, f->aspect, 15);      /* two pixels per column */
    u = MULSHIFT((c << 9) + 256 - o->left, ustep, 9);

    {
        const int step = b->log2_step;
        rl_s32 du = f->dir_u >> f->shift, dv = f->dir_v >> f->shift;
        rl_s32 ddu = f->ddir_u >> f->shift, ddv = f->ddir_v >> f->shift;
        m.start = rl__depth[o->band];
        m.samples = (depth - m.start - 1) >> step;
        if (o->band < f->first) m.samples = 0;
        m.u = f->cam_u + du * m.start;
        m.v = f->cam_v + dv * m.start;
        m.du = du << step;
        m.dv = dv << step;
        m.slope = f->slope;
        m.u_add = ddu * m.start;
        m.v_add = ddv * m.start;
        m.du_add = ddu << step;
        m.dv_add = ddv << step;
        m.slope_add = f->dslope;
        m.row = f->row;
        m.eye = f->ray;
        m.limit = f->limit;
        m.plane = b->planes;
        m.log2_step = step;
        m.code = rl_march_code[b->log2_size - 6];
        m.band = o->band;
    }

    for (; c <= end; c++, u += ustep) {
        int tx = u >> 16, first, stop, top, r0, r1;
        rl_u32 ground, dst, last, page;
        if (tx >= tw) break;
        if (o->flags & RL_FLIP) tx = tw - 1 - tx;
        first = trims[tx * 2];
        stop = trims[tx * 2 + 1];
        if (stop <= first) continue;
        top = o->top - (((c * 2 - 119) * tilt) >> 6);
        r0 = (top + (first * rows >> 8) + 127) >> 8;
        r1 = (top + (stop * rows >> 8) + 127) >> 8;         /* one past the end */
        if (r0 < rl__top) r0 = rl__top;
        if (r1 > rl__bottom + 1) r1 = rl__bottom + 1;
        if (r0 >= r1) continue;
        page = f->page + c * 2;
        dst = page + r0 * STRIDE;
        ground = before[c];
        if (dst > ground) continue;
        last = page + (r1 - 1) * STRIDE;
        /* Follow the ray on to the object, unless the ground does not rise in
         * this band, or stays below the picture even at the band's end. */
        if (after[c] != ground && last > after[c] && m.samples > 0) {
            const ground_finder march_on = changed && changed[c] >> o->band & 1
                                         ? rl__changes->march : (ground_finder)rl_march_ground;
            ground = march_on(&m, ground, f->bottom + c * 2, c);
            if (dst > ground) continue;
        }
        if (last > ground) last = ground;
        if (dst - STRIDE < tops[c]) tops[c] = dst - STRIDE;     /* erase it next time */
        {
            int v = MULSHIFT(r0 * 256 + 128 - top, vstep, 8);
            if (v < 0) v = 0;
            draw(dst, last, pixels + tx * th, (rl_u32)v, (rl_u32)vstep, colours);
        }
    }
}

/* Projects one waiting object. Returns its width in columns, 0 if none of it
 * can show. */
static FAST int choose(const rl_candidate *w, rl_chosen *o)
{
    rl_u32 (*const udiv)(rl_u32, rl_u32) = (rl_u32 (*)(rl_u32, rl_u32))rl__udiv;
    const rl_frame *f = &rl__frame;
    const int ahead = (int)(w->ahead_next & 0xFFFFFF);
    const int inverse = (int)udiv(1u << 30, (rl_u32)ahead);
    const int across = rl__focal * inverse >> 6;            /* pixels per texel, 16.16 */
    const int down = rl__vfocal * inverse >> 6;
    const rl_image *image;
    const rl_u32 *ground;
    rl_s32 x, y, height;
    int band, base, left, right, wide, tall, lean, c, end, flags;

    if (w->scenery) {
        const rl_prop *p = w->source;
        image = w->scenery->images[p->image];
        x = p->x << 16;
        y = p->y << 16;
        height = 0;
        flags = p->flags | RL_ON_GROUND;
    } else {
        const rl_object *p = w->source;
        image = p->image;
        x = p->x;
        y = p->y;
        height = p->height;
        flags = p->flags;
    }
    tall = MULSHIFT(image->world_height, down, 16);
    if (tall < 2 << 8) return 0;
    for (band = 0; (ahead >> 8) >= rl__depth[band + 1]; band++) {}
    if (flags & RL_ON_GROUND)
        height += rl__height_in(band, x, y);
    ground = rl__clip[band < f->first ? f->first : band];
    base = (rl__horizon << 8) - MULSHIFT((height - rl__camera.height) >> 8, down, 16);
    wide = MULSHIFT(image->world_width, across, 16);
    left = (120 << 8) + MULSHIFT(w->side, across, 16) - (wide >> 1);
    right = left + wide;

    c = (left + 256) >> 9;
    end = (right - 257) >> 9;
    if (c < 0) c = 0;
    if (end > RL_COLUMNS - 1) end = RL_COLUMNS - 1;
    if (c > end) return 0;
    /* Lost above, below, or behind nearer hills at both sides and the middle? */
    lean = ((rl__tilt < 0 ? -rl__tilt : rl__tilt) * (end - c + 1)) >> 6;
    {
        int middle = (c + end) >> 1;
        int row = base - tall - (((middle * 2 - 119) * rl__tilt) >> 6);
        int high = (row - lean) >> 8;
        rl_u32 at;
        if (high > rl__bottom || (row + tall + lean) >> 8 < rl__top) return 0;
        if (high < rl__top) high = rl__top;
        at = f->page + high * STRIDE;
        if (at + c * 2 > ground[c]
            && at + middle * 2 > ground[middle]
            && at + end * 2 > ground[end]) return 0;
    }
    o->image = image;
    o->ahead = ahead;
    o->left = left;
    o->top = base - tall;
    o->wide = wide;
    o->step = MULSHIFT((image->density >> 8) * (ahead >> 2), f->per_vfocal, 22);
    o->rows = MULSHIFT(image->grain, down, 16);
    o->band = (rl_u8)band;
    o->flags = (rl_u8)flags;
    return end - c + 1;
}

void rl_show(void)
{
    int n = 0, b, left = g_object_columns;
    if (g_waiting) {
        for (b = 0; b < BUCKETS; b++)
            for (int i = g_bucket[b]; i; i = g_pool[i - 1].ahead_next >> 24) {
                const rl_candidate *w = &g_pool[i - 1];
                int columns;
                /* Scenery stops when the budget is spent; objects never do. */
                if (w->scenery ? left <= 0 || n >= RL_MAX_OBJECTS - KEPT : n >= RL_MAX_OBJECTS)
                    continue;
                columns = choose(w, &g_chosen[n]);
                left -= columns;
                n += columns > 0;
            }
        while (n > 0)
            draw_object(&g_chosen[--n]);
        for (b = 0; b < BUCKETS; b++) g_bucket[b] = 0;
        g_waiting = 0;
    }
    rl__queue_flip();
}
