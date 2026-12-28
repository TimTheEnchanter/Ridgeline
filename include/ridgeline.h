/* SPDX-License-Identifier: MIT */
/* Ridgeline: a height-map ("voxel") terrain engine for the Game Boy Advance.
 *
 * Draws in video mode 4 (240x160, 256 colours, two pages) as 120 columns of
 * double-width pixels. See docs/DESIGN.md for how it works.
 *
 * Units
 *   ground   x runs east, y runs south, in map texels, 16.16 fixed point.
 *            Maps wrap at their edges.
 *   height   0..255 in the map, 16.16 fixed point in the API.
 *   angles   0..65535 is a full turn. Yaw 0 faces north, 0x4000 faces east.
 */
#ifndef RIDGELINE_H
#define RIDGELINE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned char  rl_u8;
typedef unsigned short rl_u16;
typedef short          rl_s16;
typedef unsigned int   rl_u32;
typedef int            rl_s32;

#define RL_VERSION   0x010000       /* 1.0.0 */

#define RL_COLUMNS   120
#define RL_MAX_BANDS 10
#define RL_BAND_STEPS 16
#define RL_FIX(n)    ((rl_s32)((n) * 65536))
#define RL_RGB(r, g, b) ((rl_u16)((r) | (g) << 5 | (b) << 10))   /* 0..31 each */

/* One slice of the view, 16 samples deep. Written by tools/mkmap.py. */
typedef struct {
    const rl_u8 *planes;    /* heights, followed directly by colours */
    rl_u8 log2_size;        /* planes are (1 << log2_size) square, 6..10 */
    rl_u8 log2_step;        /* distance between samples, in texels */
    rl_u16 pad;
} rl_band;

typedef struct {
    rl_u8 log2_size;        /* full-detail map size, 8..10 */
    rl_u8 band_count;
    rl_u8 max_height;       /* highest point in the map */
    rl_u8 pad;
    const rl_u16 *palette;  /* 256 entries; entry 0 is the sky */
    rl_band bands[RL_MAX_BANDS];
    const rl_u16 *object_colours;   /* 64 per band, hazed to match; or 0 */
    const rl_u8 *tints;             /* 256 each: colours scorched, then as hazed in each band */
} rl_map;

typedef struct {
    rl_s32 x, y;            /* ground position */
    rl_s32 height;          /* eye height */
    rl_u16 yaw;
    rl_s16 roll;            /* positive banks right; keep within +-0x1800 */
    rl_s16 pitch;           /* screen rows the horizon moves; positive looks up */
} rl_camera;

typedef struct {
    rl_s16 x, y;            /* screen position in pixels */
    rl_s32 depth;           /* distance ahead of the camera, texels, 16.16 */
    rl_s32 scale;           /* pixels per texel at that depth, 16.16 */
    rl_u8 on_screen;        /* in front of the camera, in range, inside the view */
    rl_u8 hidden;           /* behind nearer terrain (tested per band) */
} rl_point;

/* A picture that stands in the world and always faces the camera.
 * Written by tools/mkobjects.py. */
typedef struct {
    rl_u8 width, height;            /* pixels, multiples of 4 */
    rl_u16 world_width, world_height;   /* texels, 8.8 */
    rl_u16 pad;
    rl_u32 density;                 /* pixels per texel, 16.16 */
    rl_u32 grain;                   /* texels per pixel, 16.16 */
    const rl_u8 *levels[3];         /* full, half and quarter size */
} rl_image;

enum {
    RL_ON_GROUND = 1,               /* height is measured from the ground */
    RL_FLIP = 2                     /* mirrored */
};

typedef struct {
    rl_s32 x, y, height;            /* bottom centre of the picture */
    const rl_image *image;          /* 0 leaves the object out */
    rl_u16 flags;
} rl_object;

/* Fixed scenery, such as a forest. Sorted into a 16x16 grid over the map, so
 * only the parts in view cost time. Written by tools/mkobjects.py. */
typedef struct { rl_u16 x, y; rl_u8 image, flags; } rl_prop;    /* texels */
typedef struct {
    const rl_image *const *images;
    const rl_prop *props;
    const rl_u16 *cells;            /* 257 entries: where each cell's props start */
    rl_u8 *removed;                 /* one bit per prop, 1 = gone; or 0. To use it, copy
                                     * the rl_scenery into a variable and set this to
                                     * RL_REMOVED_BYTES of zeroed memory. */
} rl_scenery;
#define RL_REMOVED_BYTES(scenery) (((scenery).cells[256] + 7) / 8)

/* Most pictures that one frame can draw, not counting those hidden by hills.
 * When there are more, the farthest are left out. 32 places are kept free of
 * scenery. */
#define RL_MAX_OBJECTS 96

/* Sets mode 4 and clears both pages. Keeps the sprite bits of DISPCNT. */
void rl_init(void);

/* Call from your VBlank interrupt handler. Shows a finished page and restarts
 * the sky gradient, which uses DMA channel 0. */
void rl_vblank(void);

/* Loads the palette and prepares the map's bands. */
void rl_set_map(const rl_map *map);

/* Vertical gradient that follows the horizon. */
void rl_set_sky(rl_u16 zenith, rl_u16 horizon);

/* First and last screen rows to draw. Rows outside are left alone, so a game
 * can draw a cockpit or status bar there (on both pages). */
void rl_set_view(int top, int bottom);

/* Lens: focal length in pixels (default 160, about 74 degrees across; use 128
 * or more) and vertical exaggeration (16.16, default 1.0). */
void rl_set_lens(int focal, rl_s32 vertical);

/* How many bands to draw, 1..map->band_count. Fewer is faster and nearer. */
void rl_set_distance(int bands);

/* A frame is made in three steps:
 *   rl_render       draws the terrain into the hidden page. Waits first if the
 *                   previous frame has not been shown yet.
 *   rl_add_...      picks out the objects in view; call any number of times.
 *                   Leave the lists in place until rl_show returns.
 *   rl_show         draws those objects, far to near, and queues the page to
 *                   appear at the next VBlank. Always needed. */
void rl_render(const rl_camera *camera);
void rl_add_objects(const rl_object *objects, int count);
void rl_add_scenery(const rl_scenery *scenery);
void rl_show(void);

/* Is the last frame still waiting to appear? rl_render would wait for that, so a
 * game can use the time, or measure how much of it there is. */
int rl_waiting(void);

/* How much time scenery and objects may take. `bands` is the farthest band they
 * appear in. `columns` is a budget for the total width drawn, in 2-pixel columns,
 * spent from near to far. Once it is gone, farther scenery is left out, but
 * objects from rl_add_objects are still drawn. Default: 7 bands, 180 columns. */
void rl_set_object_detail(int bands, int columns);

/* Scenery nearer than this many texels is not drawn, so that a tree in the player's
 * face does not hide everything. Default and least: 3. */
void rl_set_scenery_near(int texels);

/* Interpolated ground height. */
rl_s32 rl_height(rl_s32 x, rl_s32 y);

/* Where a world point lands in the most recently rendered frame. For markers,
 * aiming and hardware sprites; objects do not need it. */
void rl_project(rl_s32 x, rl_s32 y, rl_s32 height, rl_point *out);

/* ---------------------------------------------------------- changing the ground
 *
 * The map stays in ROM. Blocks of it that change are copied to memory that you
 * provide, 1/32 of the map across each. A block takes 3840 bytes with the
 * default plan and a 1024 map. */

/* Call after rl_set_map. Returns how many blocks fit (at most 254).
 * EWRAM is the place for the memory. Pass 0, 0 to turn changes off. */
int rl_set_changes(void *memory, unsigned bytes);

/* Blows a round hole into the ground, centred on a point. Whatever stood above
 * the hole falls in, and the ground turns the colour of burnt earth. Nothing goes below `lowest`
 * (0..255), such as the level of the sea. Radius is 1..24 texels.
 *
 * This and rl_shape return 0 and change nothing if there is no block left. When
 * memory is full, changed blocks out of sight are given up first, farthest
 * first, and return to how they were. */
int rl_blast(rl_s32 x, rl_s32 y, rl_s32 height, int radius, int lowest);

/* Runs your function on every texel of a square, `radius` texels each way. */
typedef struct { rl_u8 height, colour; } rl_texel;      /* colour: palette entry */
typedef void (*rl_shaper)(rl_texel *texel, int dx, int dy, void *data);
int rl_shape(rl_s32 x, rl_s32 y, int radius, rl_shaper shaper, void *data);

/* Puts all the ground back as it was. */
void rl_restore_ground(void);

/* The map colour nearest to one made with RL_RGB. Slow; call it once and keep
 * the answer. */
int rl_find_colour(rl_u16 rgb);

/* ------------------------------------------------------------------- game play
 *
 * These use the current map and any changes to it, and measure the shortest way
 * round the wrapping edges. */

/* From a to b along one axis, the short way round. */
rl_s32 rl_offset(rl_s32 a, rl_s32 b);

/* The yaw that points along (dx, dy). Accurate to about a quarter of a degree. */
rl_u16 rl_angle(rl_s32 dx, rl_s32 dy);

/* Which of `sides` pictures to use for something at x, y that faces `yaw`, as
 * seen in the current frame's camera (or the last one's, before rl_render).
 * 0 is its front, and they go clockwise as seen from above. With 4 sides: 0
 * front, 1 its right side (it faces right on screen), 2 back, 3 its left side.
 * RL_FLIP turns picture 1 into picture 3. */
int rl_facing(rl_s32 x, rl_s32 y, rl_u16 yaw, int sides);

/* Is the straight line between two points clear of the ground? */
int rl_can_see(rl_s32 x1, rl_s32 y1, rl_s32 height1, rl_s32 x2, rl_s32 y2, rl_s32 height2);

/* A line through the world: a start, and how far each step moves (16.16). Steps
 * should be about a texel long. */
typedef struct {
    rl_s32 x, y, height;
    rl_s32 dx, dy, dheight;
} rl_ray;

/* The ray from the camera through a screen position. */
void rl_aim(int screen_x, int screen_y, rl_ray *out);

enum { RL_HIT_NOTHING, RL_HIT_GROUND, RL_HIT_OBJECT, RL_HIT_SCENERY };
typedef struct {
    int kind;
    int index;                      /* which object or prop */
    rl_s32 distance;                /* in steps, 16.16 */
    rl_s32 x, y, height;
} rl_hit;

/* Finds the first thing on a ray within `steps`: ground, objects, or scenery.
 * Leave out either of the last two with 0. Things count as upright cylinders,
 * three quarters as wide as their picture. Those that the ray starts inside are
 * ignored, so a thrower does not hit itself. The ground is tested once a step, so
 * a ray can slip past the very corner of a texel. Returns hit->kind. */
int rl_trace(const rl_ray *ray, int steps, const rl_object *objects, int count,
             const rl_scenery *scenery, rl_hit *hit);

/* Marks props within `radius` texels as removed. Returns how many. */
int rl_remove_scenery(const rl_scenery *scenery, rl_s32 x, rl_s32 y, int radius);

/* Sine and cosine, 1.0 = 16384. */
int rl_sin(rl_u16 angle);
int rl_cos(rl_u16 angle);

#ifdef __cplusplus
}
#endif
#endif
