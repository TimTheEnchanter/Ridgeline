/* SPDX-License-Identifier: MIT */
/* Ridgeline: set-up, camera and queries. */

#include "rl_internal.h"

#define REG16(a) (*(volatile rl_u16 *)(a))
#define REG32(a) (*(volatile rl_u32 *)(a))
#define DISPCNT  REG16(0x04000000)
#define BG2PA    REG16(0x04000020)
#define BG2PB    REG16(0x04000022)
#define BG2PC    REG16(0x04000024)
#define BG2PD    REG16(0x04000026)
#define BG2X     REG32(0x04000028)
#define BG2Y     REG32(0x0400002C)
#define DMA0SAD  REG32(0x040000B0)
#define DMA0DAD  REG32(0x040000B4)
#define DMA0CNT  REG32(0x040000B8)
#define DMA3SAD  REG32(0x040000D4)
#define DMA3DAD  REG32(0x040000D8)
#define DMA3CNT  REG32(0x040000DC)
#define BG_PALETTE ((volatile rl_u16 *)0x05000000)

#define SKY_ROWS 512            /* gradient table; the horizon sits at row 320 */
#define SKY_HORIZON 320

/* Matches the load order in rl_column.s. */
typedef struct {
    const rl_u32 *bands;
    rl_u32 *clip;
    rl_u32 *top;
    rl_u32 u, v;
    rl_s32 du, dv;
    rl_s32 ray, slope, rowinc, steprow;
    rl_u32 dst, limit;
} rl_column_args;

extern void *rl_column(const rl_column_args *) __attribute__((long_call));
extern const char rl_column_done[];
extern const char rl_band_6[], rl_band_7[], rl_band_8[], rl_band_9[], rl_band_10[];
extern const char rl_band_double_6[], rl_band_double_7[], rl_band_double_8[],
                  rl_band_double_9[], rl_band_double_10[];
extern const rl_s16 rl_sine_table[1024];

static const char *const band_code[5]   = { rl_band_6, rl_band_7, rl_band_8, rl_band_9, rl_band_10 };
static const char *const band_double[5] = { rl_band_double_6, rl_band_double_7, rl_band_double_8,
                                            rl_band_double_9, rl_band_double_10 };

const rl_map *rl__map;
static rl_u32 g_frame_bands[2 * (RL_MAX_BANDS + 1)];    /* {code, planes} per band */
rl_s32 rl__depth[RL_MAX_BANDS + 1];            /* where each band begins, texels */
int rl__distance = RL_MAX_BANDS;
int rl__top = 0, rl__bottom = 159, rl__focal = 160;
static rl_s32 g_vertical = 65536;
int rl__vfocal = 160;                          /* rows per unit of height at depth 1 */
int rl__back = 1;                              /* page being drawn */
static volatile int g_flip;                         /* finished page waits for VBlank */
static const rl_u16 *volatile g_sky_next, *volatile g_sky_now;
rl_u32 rl__tops[2][RL_COLUMNS];
int rl__first;
rl_frame rl__frame = { .aspect = 65536, .per_vfocal = (1 << 24) / 160 };
rl_camera rl__camera;
int rl__max_height, rl__touched;
const rl_changes *rl__changes;
int rl__horizon;
rl_s32 rl__tilt;

rl_u32 rl__clip[RL_MAX_BANDS + 1][RL_COLUMNS] EWRAM_BSS;
static rl_u16 g_sky[SKY_ROWS] EWRAM_BSS;

int rl_sin(rl_u16 a) { return rl_sine_table[a >> 6]; }
int rl_cos(rl_u16 a) { return rl_sine_table[(rl_u16)(a + 0x4000) >> 6]; }

static void forget_pages(void)
{
    /* Pretend both pages are full, so the next frames clear their skies. */
    for (int p = 0; p < 2; p++)
        for (int x = 0; x < RL_COLUMNS; x++)
            rl__tops[p][x] = PAGE(p) + (rl__top - 1) * STRIDE + x * 2;
}

void rl_init(void)
{
    static const rl_u32 zero = 0;
    for (int p = 0; p < 2; p++) {
        DMA3SAD = (rl_u32)&zero;
        DMA3DAD = PAGE(p);
        DMA3CNT = 0x85000000u | (STRIDE * 160 / 4);
    }
    BG2PA = 0x100; BG2PB = 0; BG2PC = 0; BG2PD = 0x100;
    BG2X = 0; BG2Y = 0;
    rl__back = 1;
    g_flip = 0;
    forget_pages();
    DISPCNT = (DISPCNT & 0xF040) | 0x0404;          /* mode 4, BG2, page 0 */
}

void rl_vblank(void)
{
    if (g_flip) {
        DISPCNT = (DISPCNT & ~0x10) | (rl__back ? 0x10 : 0);
        g_sky_now = g_sky_next;
        rl__back ^= 1;
        g_flip = 0;
    }
    const rl_u16 *sky = g_sky_now;
    if (sky) {
        DMA0CNT = 0;
        BG_PALETTE[0] = sky[0];
        DMA0SAD = (rl_u32)(sky + 1);
        DMA0DAD = (rl_u32)BG_PALETTE;
        DMA0CNT = 0xA2400001u;                      /* one halfword every HBlank */
    }
}

void rl_set_map(const rl_map *map)
{
    rl_s32 depth = 0;
    int i;
    rl__map = map;
    rl__max_height = map->max_height;
    rl__changes = 0;
    rl__touched = 0;
    for (i = 1; i < 256; i++)
        BG_PALETTE[i] = map->palette[i];
    for (i = 0; i < map->band_count; i++) {
        rl__depth[i] = depth;
        depth += RL_BAND_STEPS << map->bands[i].log2_step;
    }
    rl__depth[i] = depth;
    if (rl__distance > map->band_count)
        rl__distance = map->band_count;
    rl__objects_set_map();
}

void rl_set_sky(rl_u16 zenith, rl_u16 horizon)
{
    for (int i = 0; i < SKY_ROWS; i++) {
        int d = SKY_HORIZON - i, k;                 /* rows above the horizon */
        rl_u16 out = 0;
        if (d < 0) d = 0;
        if (d > 128) d = 128;
        k = d * (256 - d);                          /* eases out, 0..16384 */
        for (int s = 0; s < 15; s += 5) {
            int a = horizon >> s & 31, b = zenith >> s & 31;
            int dither = (i & 1) ? 6144 : 10240;
            out |= (rl_u16)(((a << 14) + (b - a) * k + dither) >> 14) << s;
        }
        g_sky[i] = out;
    }
    if (!g_sky_now)
        g_sky_now = g_sky_next = g_sky + SKY_HORIZON - 80;
}

void rl_set_view(int top, int bottom)
{
    while (g_flip) {}
    rl__top = top;
    rl__bottom = bottom;
    forget_pages();
}

void rl_set_lens(int focal, rl_s32 vertical)
{
    rl__focal = focal;
    g_vertical = vertical;
    rl__vfocal = (int)(((long long)focal << 16) / vertical);
    rl__frame.aspect = (rl__vfocal << 16) / focal;
    rl__frame.per_vfocal = (1 << 24) / rl__vfocal;
}

void rl_set_distance(int bands)
{
    if (bands < 1) bands = 1;
    if (rl__map && bands > rl__map->band_count) bands = rl__map->band_count;
    rl__distance = bands;
}

static inline __attribute__((always_inline)) int doubles(int band, int first)
{
    return band > first && rl__map->bands[band].log2_step > rl__map->bands[band - 1].log2_step;
}

static const char *code_for(int band, int first)
{
    return (doubles(band, first) ? band_double : band_code)[rl__map->bands[band].log2_size - 6];
}

/* Switches the bands that need it to or from the code for changed ground. */
static IWRAM_CODE void switch_bands(const rl_frame *f, rl_u32 differ, rl_u32 need)
{
    for (int i = f->first; differ >> i; i++) {
        const int size = rl__map->bands[i].log2_size - 6, twice = doubles(i, f->first);
        if (!(differ >> i & 1)) continue;
        if (need >> i & 1) {
            g_frame_bands[i * 2] = (rl_u32)(twice ? rl__changes->code_double : rl__changes->code)[size];
            g_frame_bands[i * 2 + 1] = (rl_u32)rl__changes->bands[i];
        } else {
            g_frame_bands[i * 2] = (rl_u32)(twice ? band_double : band_code)[size];
            g_frame_bands[i * 2 + 1] = (rl_u32)rl__map->bands[i].planes;
        }
    }
}

static IWRAM_CODE void draw_columns(const rl_frame *f)
{
    rl_column_args a;
    rl_s32 dir_u = f->dir_u, dir_v = f->dir_v, slope = f->slope;
    const rl_s32 depth = f->start;

    a.rowinc = f->row * depth;
    a.steprow = f->row << f->step;
    a.limit = f->limit;
    const rl_u32 shown = (1u << rl__distance) - 1;
    rl_u32 state = 0;
    for (int x = 0; x < RL_COLUMNS; x++) {
        rl_s32 du = dir_u >> f->shift, dv = dir_v >> f->shift;
        rl_u32 *clip = rl__clip[f->first] + x, *done;
        if (rl__touched) {
            const rl_u32 need = rl__changes->columns[x] & shown;
            if (need != state) switch_bands(f, need ^ state, need);
            state = need;
        }
        a.bands = f->bands;
        a.clip = clip + RL_COLUMNS;
        a.top = f->tops + x;
        a.u = f->cam_u + du * depth;
        a.v = f->cam_v + dv * depth;
        a.du = du << f->step;
        a.dv = dv << f->step;
        a.ray = f->ray + slope * depth;
        a.slope = slope << f->step;
        a.dst = f->bottom + x * 2;
        *clip = a.dst;
        /* A finished column's ground stays where it is for the farther bands. */
        for (done = rl_column(&a); done < f->clip_end; done += RL_COLUMNS)
            *done = f->tops[x];
        dir_u += f->ddir_u;
        dir_v += f->ddir_v;
        slope += f->dslope;
    }
}

void rl_render(const rl_camera *cam)
{
    rl_frame *f = &rl__frame;
    const rl_map *map = rl__map;
    const int bits = map->log2_size, focal = rl__focal;
    const int bands = rl__distance;
    int first = 0, i;

    while (g_flip) {}

    /* Ray directions. The leftmost column sits 119 pixels left of centre. */
    {
        rl_s32 s = rl_sin(cam->yaw), c = rl_cos(cam->yaw);
        rl_s32 ru = (c << 14) / focal, rv = (s << 14) / focal;
        f->dir_u = (s << 14) - ru * 119;
        f->dir_v = (-c << 14) - rv * 119;
        f->ddir_u = ru * 2;
        f->ddir_v = rv * 2;
        f->shift = bits - 4;
        f->cam_u = (rl_u32)cam->x << (16 - bits);
        f->cam_v = (rl_u32)cam->y << (16 - bits);
    }

    /* Vertical: a roll tilts the horizon by moving it a little per column. */
    {
        int horizon = ((rl__top + rl__bottom + 1) >> 1) + cam->pitch;
        int cosr = rl_cos((rl_u16)cam->roll);
        rl_s32 tilt = (rl_sin((rl_u16)cam->roll) << 14) / cosr;     /* rows per pixel, 2.14 */
        rl_s32 row = (g_vertical + focal / 2) / focal;
        rl_s32 left = ((horizon - rl__bottom) << 8) + ((tilt * 119) >> 6);
        rl_s32 step = -((tilt * 2) >> 6);
        rl_s32 lowest;

        f->row = row;
        f->slope = (left * row) >> 8;
        f->dslope = (step * row) >> 8;
        f->ray = cam->height;
        rl__horizon = horizon;
        rl__tilt = tilt;

        /* Skip bands that even the bottom row passes over. */
        lowest = f->slope + (f->dslope < 0 ? f->dslope * (RL_COLUMNS - 1) : 0);
        if (lowest < 0) {
            rl_s32 clear = cam->height - ((rl_s32)rl__max_height << 16);
            while (first < bands - 1 && clear + lowest * rl__depth[first + 1] > 0)
                first++;
        }
    }

    rl__camera = *cam;
    rl__touched = rl__changes ? rl__changes->find() : 0;
    for (i = first; i < bands; i++) {
        g_frame_bands[i * 2] = (rl_u32)code_for(i, first);
        g_frame_bands[i * 2 + 1] = (rl_u32)map->bands[i].planes;
    }
    g_frame_bands[bands * 2] = (rl_u32)rl_column_done;
    f->bands = g_frame_bands + first * 2;
    f->first = rl__first = first;
    f->step = map->bands[first].log2_step;
    f->start = rl__depth[first];

    f->page = PAGE(rl__back);
    f->bottom = f->page + rl__bottom * STRIDE;
    f->limit = f->page + rl__top * STRIDE - 1;
    f->tops = rl__tops[rl__back];
    f->clip_end = rl__clip[bands + 1];

    draw_columns(f);

    i = SKY_HORIZON - rl__horizon;
    if (i < 0) i = 0;
    if (i > SKY_ROWS - 161) i = SKY_ROWS - 161;
    g_sky_next = g_sky + i;
}

void rl__queue_flip(void) { g_flip = 1; }

int rl_waiting(void) { return g_flip; }

rl_s32 rl_height(rl_s32 x, rl_s32 y) { return rl__height_in(0, x, y); }

IWRAM_CODE rl_s32 rl__height_in(int band, rl_s32 x, rl_s32 y)
{
    const int bits = rl__map->bands[band].log2_size, mask = (1 << bits) - 1;
    const int half = rl__map->log2_size - bits;
    if (half) {                                     /* halved planes sit between texels */
        x = (x >> half) - 0x8000 + (0x8000 >> half);
        y = (y >> half) - 0x8000 + (0x8000 >> half);
    }
    int xi = (x >> 16) & mask, yi = (y >> 16) & mask;
    int xj = (xi + 1) & mask, yj = (yi + 1) & mask;
    int fx = (x >> 8) & 255, fy = (y >> 8) & 255;
    int a = rl__texel(band, xi, yi), b = rl__texel(band, xj, yi);
    int c = rl__texel(band, xi, yj), d = rl__texel(band, xj, yj);
    int top = (a << 8) + (b - a) * fx, bot = (c << 8) + (d - c) * fx;
    return (top << 8) + (bot - top) * fy;
}

void rl_project(rl_s32 x, rl_s32 y, rl_s32 height, rl_point *out)
{
    const int wrap = 16 - rl__map->log2_size;
    /* Shortest way round the wrapping map, then to 24.8. */
    int dx = ((rl_s32)((rl_u32)(x - rl__camera.x) << wrap) >> wrap) >> 8;
    int dy = ((rl_s32)((rl_u32)(y - rl__camera.y) << wrap) >> wrap) >> 8;
    int s = rl_sin(rl__camera.yaw) >> 2, c = rl_cos(rl__camera.yaw) >> 2;
    int ahead = (dx * s - dy * c) >> 12;            /* 24.8 */
    int side = (dx * c + dy * s) >> 12;
    int sx, sy, band;

    out->on_screen = out->hidden = 0;
    out->depth = ahead << 8;
    if (ahead < 256 || (ahead >> 8) >= rl__depth[rl__distance])
        return;
    out->scale = (rl_s32)(((rl_u32)rl__focal << 24) / (rl_u32)ahead);
    sx = (side * rl__focal * 2 / ahead + 1) >> 1;   /* rounded */
    if (sx < -400 || sx > 400)
        return;
    {
        int up = (height - rl__camera.height) >> 8;   /* 24.8 */
        sy = rl__horizon - ((up * rl__vfocal * 2 / ahead + 1) >> 1) - ((sx * rl__tilt + 8192) >> 14);
    }
    sx += 120;
    if (sy < -400 || sy > 560)
        return;
    out->x = (rl_s16)sx;
    out->y = (rl_s16)sy;
    if (sx < 0 || sx >= 240 || sy < rl__top || sy > rl__bottom)
        return;
    out->on_screen = 1;

    /* Compare with the ground drawn by all bands nearer than the point's. */
    for (band = 0; (ahead >> 8) >= rl__depth[band + 1]; band++) {}
    if (band < rl__first) band = rl__first;
    out->hidden = rl__frame.page + sy * STRIDE + (sx >> 1) * 2 > rl__clip[band][sx >> 1];
}
