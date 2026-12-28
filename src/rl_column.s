@ SPDX-License-Identifier: MIT
@ Ridgeline: the terrain column renderer (ARM, runs from IWRAM).
@
@ One call draws one 2-pixel-wide column, bottom to top, front to back.
@ A view ray starts at the bottom row. Each step moves it one sample further
@ over the map; when the ground there is higher than the ray, pixels are drawn
@ and the ray tilts up a row at a time until it clears the ground again.
@ No multiplies or divides are needed. A step that draws nothing takes 14
@ cycles with the map in ROM at 3/1 wait states.

u       .req r0     @ map position; the full 32 bits span the map, so it wraps
v       .req r1
du      .req r2     @ movement per step
dv      .req r3
ray     .req r4     @ ray height at this step, 16.16
slope   .req r5     @ ray height change per step
rowinc  .req r6     @ height covered by one screen row at this depth
steprow .req r7     @ change of rowinc per step = change of slope per row
dst     .req r8     @ next pixel to draw
limit   .req r9     @ one byte below the top row's address
base    .req r10    @ this band's height plane
t       .req r11    @ sampled height
c       .req r12    @ colour

        .set FR_BANDS, 0    @ stack frame: next band entry
        .set FR_CLIP,  4    @              where to record the column top
        .set FR_TOP,   8    @              this column's top in this page
        @ 12 to 24 are for rl_changed_column.s

        .section .iwram, "ax", %progbits
        .arm
        .align 2

@ ---------------------------------------------------------------- one band
@ One copy per plane size, because the size is built into the shifts.
        .macro BAND bits
        .global rl_band_double_\bits
        .global rl_band_\bits
rl_band_double_\bits:                   @ entry when the step length doubles
        add     du, du, du
        add     dv, dv, dv
        add     slope, slope, slope
        add     steprow, steprow, steprow
rl_band_\bits:
        .rept 16
        add     u, u, du
        add     v, v, dv
        add     ray, ray, slope
        add     rowinc, rowinc, steprow
        mov     t, v, lsr #(32 - \bits)
        add     t, base, t, lsl #\bits
        ldrb    t, [t, u, lsr #(32 - \bits)]
        cmp     ray, t, lsl #16
        bllt    hit_\bits
        .endr
        b       band_end

hit_\bits:
        mov     c, v, lsr #(32 - \bits)
        add     c, base, c, lsl #\bits
        add     c, c, #(1 << (2 * \bits))   @ colours follow the heights
        ldrb    c, [c, u, lsr #(32 - \bits)]
        orr     c, c, c, lsl #8
        @ Most hits are one or two rows tall, so those leave early.
        .rept 2
        strh    c, [dst], #-240
        add     ray, ray, rowinc
        add     slope, slope, steprow
        cmp     ray, t, lsl #16             @ still under the ground...
        cmplt   limit, dst                  @ ...and still on screen?
        bge     2f
        .endr
1:      strh    c, [dst], #-240
        add     ray, ray, rowinc
        add     slope, slope, steprow
        cmp     ray, t, lsl #16
        cmplt   limit, dst
        .rept 3
        strlth  c, [dst], #-240
        addlt   ray, ray, rowinc
        addlt   slope, slope, steprow
        cmplt   ray, t, lsl #16
        cmplt   limit, dst
        .endr
        blt     1b
2:      cmp     limit, dst
        bxlt    lr
        b       column_full
        .endm

@ ---------------------------------------------------------------- column
@ void *rl_column(const rl_column_args *args)
@ Returns the clip pointer, which tells the caller how many bands ran.
        .global rl_column
        .type rl_column, %function
rl_column:
        stmfd   sp!, {r4-r11, lr}
        ldmia   r0!, {r1-r3}                @ bands, clip, top
        sub     sp, sp, #16
        stmfd   sp!, {r1-r3}
        ldmia   r0, {r0-r9}
        b       next_band

        .global rl__band_end
rl__band_end:
band_end:
        ldr     c, [sp, #FR_CLIP]
        str     dst, [c], #(4 * 120)
        str     c, [sp, #FR_CLIP]
        cmp     slope, #0                   @ rising, and above every summit:
        cmpge   ray, #0x01000000            @ nothing further can show
        bge     column_done
next_band:
        ldr     t, [sp, #FR_BANDS]
        ldmia   t!, {c}
        ldmia   t!, {base}
        str     t, [sp, #FR_BANDS]
        bx      c

        .global rl__column_full
rl__column_full:
column_full:
        ldr     c, [sp, #FR_CLIP]
        str     dst, [c], #(4 * 120)
        str     c, [sp, #FR_CLIP]

        .global rl_column_done
rl_column_done:                             @ also the end-of-list band entry
column_done:
        @ Erase only what the older frame in this page drew above our top.
        ldr     t, [sp, #FR_TOP]
        ldr     c, [t]
        str     dst, [t]
        mov     t, #0
2:      cmp     dst, c
        .rept 7
        strhih  t, [dst], #-240
        cmphi   dst, c
        .endr
        strhih  t, [dst], #-240
        bhi     2b

        ldr     r0, [sp, #FR_CLIP]
        add     sp, sp, #28
        ldmfd   sp!, {r4-r11, lr}
        bx      lr

        .ifndef RL_PLANES_FROM          @ smallest plane size supported, log2
        .set RL_PLANES_FROM, 6
        .endif
        .macro PLANEBAND bits
        .if \bits >= RL_PLANES_FROM
        BAND \bits
        .else
        .global rl_band_double_\bits
        .set rl_band_double_\bits, 0
        .global rl_band_\bits
        .set rl_band_\bits, 0
        .endif
        .endm

        PLANEBAND 6
        PLANEBAND 7
        PLANEBAND 8
        PLANEBAND 9
        PLANEBAND 10
