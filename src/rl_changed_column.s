@ SPDX-License-Identifier: MIT
@ Ridgeline: the band loop for ground that has changed (ARM, IWRAM).
@
@ Works through a band in groups of eight samples. It looks up the blocks of the
@ first and the last sample in rl__slots:
@
@   the same unchanged block     read the map as usual, 14 cycles a step
@   the same changed block       read its copy in RAM, 15 cycles a step
@   two different blocks         look up every sample, 21 cycles a step and more
@
@ A straight line cannot leave a block and come back, so the first two are safe.
@ rl_render uses this only where a column may meet a changed block.

u       .req r0
v       .req r1
du      .req r2
dv      .req r3
ray     .req r4
slope   .req r5
rowinc  .req r6
steprow .req r7
dst     .req r8
limit   .req r9
base    .req r10
t       .req r11
c       .req r12        @ holds rl__slots, except inside a hit

        .set FR_BASE,  12
        .set FR_RAM,   16
        .set FR_COUNT, 20
        .set FR_COPY,  24

        .section .iwram, "ax", %progbits
        .arm
        .align 2

        .macro CHANGED bits
        .set in, \bits - 5              @ log2 of a block's side in this plane
changed_double_\bits:
        add     du, du, du
        add     dv, dv, dv
        add     slope, slope, slope
        add     steprow, steprow, steprow
changed_\bits:
        ldmia   base, {t, c}            @ this band's ROM planes and RAM blocks
        mov     base, t
        str     base, [sp, #FR_BASE]
        str     c, [sp, #FR_RAM]
        mov     t, #0
1:      str     t, [sp, #FR_COUNT]
        ldr     c, =rl__slots
        @ Blocks of the first and last of the next eight samples.
        add     lr, v, dv
        mov     lr, lr, lsr #27
        add     t, u, du
        mov     t, t, lsr #27
        add     lr, t, lr, lsl #5
        add     t, v, dv, lsl #3
        mov     t, t, lsr #27
        add     t, c, t, lsl #5
        add     c, u, du, lsl #3
        add     t, t, c, lsr #27
        ldr     c, =rl__slots
        sub     t, t, c
        cmp     t, lr
        bne     mixed_\bits
        ldrb    t, [c, t]
        cmp     t, #0
        bne     inside_\bits
        .rept 8                         @ one unchanged block
        add     u, u, du
        add     v, v, dv
        add     ray, ray, slope
        add     rowinc, rowinc, steprow
        mov     t, v, lsr #(32 - \bits)
        add     t, base, t, lsl #\bits
        ldrb    t, [t, u, lsr #(32 - \bits)]
        cmp     ray, t, lsl #16
        bllt    changed_hit_\bits
        .endr
        b       2f

inside_\bits:                           @ one changed block: base becomes its copy
        ldr     base, [sp, #FR_RAM]
        add     base, base, t, lsl #(2 * in + 1)
        .rept 8
        add     u, u, du
        add     v, v, dv
        add     ray, ray, slope
        add     rowinc, rowinc, steprow
        mov     t, v, lsl #5
        mov     t, t, lsr #(32 - in)
        add     t, base, t, lsl #in
        mov     c, u, lsl #5
        ldrb    t, [t, c, lsr #(32 - in)]
        cmp     ray, t, lsl #16
        bllt    inside_hit_\bits
        .endr
        ldr     base, [sp, #FR_BASE]
        b       2f

mixed_\bits:                            @ look up every sample
        .rept 2
        bl      sample_\bits
        bl      sample_\bits
        bl      sample_\bits
        bl      sample_\bits
        .endr
2:      ldr     t, [sp, #FR_COUNT]
        eors    t, t, #1
        bne     1b
        b       rl__band_end

sample_\bits:
        add     u, u, du
        add     v, v, dv
        add     ray, ray, slope
        add     rowinc, rowinc, steprow
        mov     t, v, lsr #27
        add     t, c, t, lsl #5
        ldrb    t, [t, u, lsr #27]
        cmp     t, #0
        bne     from_ram_\bits
        mov     t, v, lsr #(32 - \bits)
        add     t, base, t, lsl #\bits
        ldrb    t, [t, u, lsr #(32 - \bits)]
        cmp     ray, t, lsl #16
        blt     sample_hit_\bits        @ which returns for us
        bx      lr

from_ram_\bits:                         @ the same, from the copy in slot t
        ldr     c, [sp, #FR_RAM]
        add     t, c, t, lsl #(2 * in + 1)
        mov     c, v, lsl #5
        mov     c, c, lsr #(32 - in)
        add     t, t, c, lsl #in
        mov     c, u, lsl #5
        ldrb    t, [t, c, lsr #(32 - in)]
        ldr     c, =rl__slots
        cmp     ray, t, lsl #16
        bxge    lr

sample_hit_\bits:
        mov     base, v, lsr #27
        add     c, c, base, lsl #5
        ldrb    c, [c, u, lsr #27]
        cmp     c, #0
        beq     3f
        ldr     base, [sp, #FR_RAM]
        add     base, base, c, lsl #(2 * in + 1)
        add     base, base, #(1 << (2 * in))
        mov     c, v, lsl #5
        mov     c, c, lsr #(32 - in)
        add     base, base, c, lsl #in
        mov     c, u, lsl #5
        ldrb    c, [base, c, lsr #(32 - in)]
        ldr     base, [sp, #FR_BASE]
        b       4f
3:      ldr     base, [sp, #FR_BASE]
        mov     c, v, lsr #(32 - \bits)
        add     c, base, c, lsl #\bits
        add     c, c, #(1 << (2 * \bits))
        ldrb    c, [c, u, lsr #(32 - \bits)]
4:      orr     c, c, c, lsl #8
        .rept 2
        strh    c, [dst], #-240
        add     ray, ray, rowinc
        add     slope, slope, steprow
        cmp     ray, t, lsl #16
        cmplt   limit, dst
        bge     6f
        .endr
5:      strh    c, [dst], #-240
        add     ray, ray, rowinc
        add     slope, slope, steprow
        cmp     ray, t, lsl #16
        cmplt   limit, dst
        .rept 2
        strlth  c, [dst], #-240
        addlt   ray, ray, rowinc
        addlt   slope, slope, steprow
        cmplt   ray, t, lsl #16
        cmplt   limit, dst
        .endr
        blt     5b
6:      ldr     c, =rl__slots
        cmp     limit, dst
        bxlt    lr
        b       rl__column_full

changed_hit_\bits:                      @ in unchanged ground
        mov     c, v, lsr #(32 - \bits)
        add     c, base, c, lsl #\bits
        add     c, c, #(1 << (2 * \bits))
        ldrb    c, [c, u, lsr #(32 - \bits)]
        b       4b

inside_hit_\bits:                       @ base is the copy; colours follow heights
        mov     c, v, lsl #5
        mov     c, c, lsr #(32 - in)
        add     c, base, c, lsl #in
        add     c, c, #(1 << (2 * in))
        str     base, [sp, #FR_COPY]
        mov     base, u, lsl #5
        ldrb    c, [c, base, lsr #(32 - in)]
        ldr     base, [sp, #FR_COPY]
        b       4b
        .ltorg
        .endm

        .ifndef RL_PLANES_FROM          @ smallest plane size supported, log2
        .set RL_PLANES_FROM, 6
        .endif
        .macro PLANECHANGED bits
        .if \bits >= RL_PLANES_FROM
        CHANGED \bits
        .else
        .set changed_double_\bits, 0
        .set changed_\bits, 0
        .endif
        .endm

        PLANECHANGED 6
        PLANECHANGED 7
        PLANECHANGED 8
        PLANECHANGED 9
        PLANECHANGED 10

        .section .rodata
        .align 2
        .global rl_changed_code, rl_changed_double
rl_changed_code:
        .word   changed_6, changed_7, changed_8, changed_9, changed_10
rl_changed_double:
        .word   changed_double_6, changed_double_7, changed_double_8, changed_double_9, changed_double_10
