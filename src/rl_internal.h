/* SPDX-License-Identifier: MIT */
/* State shared between the engine's own files. Not part of the API. */
#ifndef RL_INTERNAL_H
#define RL_INTERNAL_H
#include "ridgeline.h"

#define IWRAM_CODE __attribute__((section(".iwram"), long_call, target("arm"), noinline))
#define EWRAM_BSS  __attribute__((section(".sbss")))
#define PAGE(n)  (0x06000000u + (n) * 0xA000u)
#define STRIDE   240

/* Everything the column loop needs, worked out once per frame. */
typedef struct {
    rl_u32 cam_u, cam_v;
    rl_s32 dir_u, dir_v, ddir_u, ddir_v;    /* ray direction, 4.28, and change per column */
    rl_s32 slope, dslope;                   /* bottom row's slope per texel, change per column */
    rl_s32 ray, row;                        /* eye height; height per row per texel */
    rl_u32 page, bottom, limit;
    rl_u32 *bands;
    rl_u32 *tops;
    rl_u32 *clip_end;
    rl_s32 start;                           /* depth at which the first band begins */
    int shift, step, first;                 /* first band drawn */
    int aspect;                             /* vertical focal / horizontal, 16.16 */
    int per_vfocal;                         /* 1 / vertical focal, 0.24 */
} rl_frame;

extern const rl_map *rl__map;
extern rl_s32 rl__depth[RL_MAX_BANDS + 1];          /* where each band begins, texels */
extern int rl__distance, rl__top, rl__bottom, rl__focal, rl__vfocal;
extern int rl__back, rl__first, rl__horizon;
extern rl_s32 rl__tilt;
extern rl_u32 rl__tops[2][RL_COLUMNS];              /* first undrawn pixel, per page */
/* clip[b][x] is the address of the first pixel above all ground that column x
 * shows in bands nearer than b. Valid from the first band drawn, to one past
 * the last. */
extern rl_u32 rl__clip[RL_MAX_BANDS + 1][RL_COLUMNS];
extern rl_frame rl__frame;
extern rl_camera rl__camera;

extern int rl__max_height;                  /* highest point, changes included */

/* Changed ground. Null until rl_set_changes, so a game that never calls it does
 * not link any of that code. */
#define RL_BLOCKS_LOG2 5                    /* blocks across a map */
typedef struct {
    const rl_u8 *slots;                     /* 32x32: 0 unchanged, else the block's slot */
    rl_u32 (*bands)[2];                     /* per band: ROM planes, RAM blocks less one */
    const char *const *code, *const *code_double;   /* by plane size */
    const rl_u16 *columns;                  /* per column, a bit for each band that needs it */
    int (*find)(void);                      /* works that out; returns all the bits used */
    rl_u32 (*march)(const void *, rl_u32, rl_u32, int);
} rl_changes;
extern const rl_changes *rl__changes;
extern int rl__touched;

/* One height from a band's plane; xi, yi already wrapped to it. */
static inline __attribute__((always_inline)) int rl__texel(int band, int xi, int yi)
{
    const rl_band *b = &rl__map->bands[band];
    const int bits = b->log2_size, in = bits - RL_BLOCKS_LOG2;
    if (rl__changes) {
        int slot = rl__changes->slots[(yi >> in) << RL_BLOCKS_LOG2 | xi >> in];
        if (slot) {
            const int mask = (1 << in) - 1;
            return ((const rl_u8 *)rl__changes->bands[band][1])
                   [(slot << (in * 2 + 1)) + ((yi & mask) << in) + (xi & mask)];
        }
    }
    return b->planes[yi << bits | xi];
}

/* The ray at the start of an object's band: its value in one column, and the
 * change per column. Order matters to rl_object_column.s. */
typedef struct {
    rl_u32 u, v;
    rl_s32 du, dv;                  /* per sample */
    rl_s32 slope;                   /* of the bottom row, per texel */
    rl_s32 u_add, v_add, du_add, dv_add, slope_add;
    rl_s32 row;                     /* height per row per texel */
    rl_s32 eye, start;              /* eye height; depth of the band's start */
    rl_u32 limit;
    const rl_u8 *plane;
    int log2_step, samples;
    const char *code;
    int band;
} rl_march;

/* Interpolated height from any band's plane. */
rl_s32 rl__height_in(int band, rl_s32 x, rl_s32 y) IWRAM_CODE;
void rl__queue_flip(void);
/* Sets up object colours; called by rl_set_map. */
void rl__objects_set_map(void);
#endif
