@ SPDX-License-Identifier: MIT
@ Ridgeline: draws one column of an object, top to bottom (ARM, IWRAM).
@
@ void rl_object_column(dst, last, texels, v, step, colours)
@   dst, last   addresses of the first and last pixel, 240 bytes per row
@   texels      one byte per texel, 0 = transparent
@   v, step     position in the column and texels per row, 16.16
@   colours     64 halfwords, each colour doubled

        .section .iwram, "ax", %progbits
        .arm
        .align 2
        .global rl_object_column
        .type rl_object_column, %function
rl_object_column:
        stmfd   sp!, {r4-r5}
        ldr     r4, [sp, #8]                @ step
        ldr     r5, [sp, #12]               @ colours
        cmp     r4, #0x8000
        bls     5f
1:      .rept 4
        ldrb    r12, [r2, r3, lsr #16]
        add     r3, r3, r4
        movs    r12, r12, lsl #1
        ldrneh  r12, [r5, r12]
        strneh  r12, [r0]
        add     r0, r0, #240
        cmp     r0, r1
        bhi     2f
        .endr
        b       1b
2:      ldmfd   sp!, {r4-r5}
        bx      lr

        @ Close up, each texel covers at least two rows, so draw rows in pairs.
3:      add     r0, r0, #480                @ a transparent pair
        cmp     r0, r1
        bhi     2b
5:      ldrb    r12, [r2, r3, lsr #16]
        add     r3, r3, r4, lsl #1
        movs    r12, r12, lsl #1
        beq     3b
        ldrh    r12, [r5, r12]
        strh    r12, [r0], #240
        cmp     r0, r1
        strlsh  r12, [r0], #240
        cmpls   r0, r1
        bls     5b
        ldmfd   sp!, {r4-r5}
        bx      lr

@ unsigned rl__udiv(unsigned n, unsigned d): n / d, about 3 cycles per bit.
        .global rl__udiv
        .type rl__udiv, %function
rl__udiv:
        mov     r2, r0
        mov     r0, #0
        .set    bit, 31
        .rept   32
        rsbs    r3, r1, r2, lsr #bit        @ carry set if d fits
        subcs   r2, r2, r1, lsl #bit
        adc     r0, r0, r0
        .set    bit, bit - 1
        .endr
        bx      lr

@ unsigned rl_march_ground(const rl_march *m, unsigned at, unsigned bottom, int column)
@ Follows a ray through the first m->samples samples of a band, like the terrain
@ renderer but without drawing, and returns the first pixel above the ground.
@ `at` is that pixel at the start of the band. The registers match rl_column.s.
        .macro MARCH bits
march_\bits:
        .rept 4
        add     r0, r0, r2                  @ 9 instructions a sample
        add     r1, r1, r3
        add     r4, r4, r5
        add     r6, r6, r7
        mov     r11, r1, lsr #(32 - \bits)
        add     r11, r10, r11, lsl #\bits
        ldrb    r11, [r11, r0, lsr #(32 - \bits)]
        cmp     r4, r11, lsl #16
        bllt    march_hit
        .endr
        subs    r12, r12, #1
        bpl     march_\bits
        b       march_done
        .endm

        .global rl_march_ground
        .type rl_march_ground, %function
rl_march_ground:
        stmfd   sp!, {r4-r11, lr}
        mov     r8, r1                      @ at
        sub     r12, r2, r1                 @ rows up from the bottom...
        ldr     r1, =0x8889
        mul     r2, r12, r1
        mov     r12, r2, lsr #23            @ ...divided exactly by 240
        mov     lr, r3                      @ column
        ldmia   r0!, {r1-r7, r9-r11}        @ u v du dv slope, and what each adds
        mla     r5, lr, r11, r5             @ slope of the bottom row
        mla     r4, lr, r10, r4             @ dv
        mla     r3, lr, r9, r3              @ du
        mla     r9, lr, r7, r2              @ v
        mla     r7, lr, r6, r1              @ u
        mov     r2, r3
        mov     r3, r4
        stmfd   sp!, {r7, r9}
        ldr     r7, [r0], #4                @ row
        mla     r5, r12, r7, r5             @ this row's slope per texel
        ldmia   r0, {r4, r6, r9, r10, r11, r12, lr}
        @ r4 eye, r6 start, r9 limit, r10 plane, r11 log2_step, r12 samples, lr code
        mla     r4, r6, r5, r4              @ ray at the start of the band
        mul     r6, r7, r6                  @ height per row there
        mov     r5, r5, lsl r11
        mov     r7, r7, lsl r11
        ldmfd   sp!, {r0, r1}
        @ Enter part-way through a group of four so the count comes out right.
        rsb     r11, r12, #0
        and     r11, r11, #3
        add     r11, r11, r11, lsl #3       @ samples to skip * 36 bytes
        add     lr, lr, r11, lsl #2
        sub     r12, r12, #1
        mov     r12, r12, lsr #2            @ further groups after the first
        bx      lr

march_hit:
        add     r4, r4, r6
        add     r5, r5, r7
        sub     r8, r8, #240
        cmp     r4, r11, lsl #16
        cmplt   r9, r8
        blt     march_hit
        cmp     r9, r8
        bxlt    lr
march_done:
        mov     r0, r8
        ldmfd   sp!, {r4-r11, lr}
        bx      lr
        .pool

        .ifndef RL_PLANES_FROM          @ smallest plane size supported, log2
        .set RL_PLANES_FROM, 6
        .endif
        .macro PLANEMARCH bits
        .if \bits >= RL_PLANES_FROM
        MARCH \bits
        .else
        .set march_\bits, 0
        .endif
        .endm

        PLANEMARCH 6
        PLANEMARCH 7
        PLANEMARCH 8
        PLANEMARCH 9
        PLANEMARCH 10

        .section .rodata
        .align 2
        .global rl_march_code
rl_march_code:
        .word   march_6, march_7, march_8, march_9, march_10
