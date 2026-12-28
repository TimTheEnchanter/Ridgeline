@ SPDX-License-Identifier: MIT
@ Minimal start-up for the examples: ROM header, stacks, section copies and an
@ interrupt dispatcher that calls `void vblank_handler(void)`.
@ Games using devkitARM, Butano or another toolchain should use its own.
        .section .crt0, "ax", %progbits
        .arm
        .global _start
_start: b       start
        .fill   156, 1, 0               @ header fields, filled in by gbafix
        .ascii  "RIDGELINE\0\0\0"
        .ascii  "RDGE"
        .ascii  "00"
        .byte   0x96, 0, 0
        .fill   7, 1, 0
        .byte   0, 0
        .byte   0, 0
        .fill   28, 1, 0                @ multiboot fields, unused
start:
        mov     r0, #0x12
        msr     cpsr_c, r0
        ldr     sp, =0x03007FA0
        mov     r0, #0x1F
        msr     cpsr_c, r0
        ldr     sp, =0x03007F00
        ldr     r0, =0x04000204         @ wait states 3/1, prefetch on
        ldr     r1, =0x4317
        strh    r1, [r0]
        ldr     r0, =__data_lma
        ldr     r1, =__data_start
        ldr     r2, =__data_end
1:      cmp     r1, r2
        ldrlo   r3, [r0], #4
        strlo   r3, [r1], #4
        blo     1b
        mov     r3, #0
        ldr     r1, =__bss_start
        ldr     r2, =__bss_end
2:      cmp     r1, r2
        strlo   r3, [r1], #4
        blo     2b
        ldr     r1, =__sbss_start
        ldr     r2, =__sbss_end
3:      cmp     r1, r2
        strlo   r3, [r1], #4
        blo     3b
        ldr     r0, =0x03007FFC
        ldr     r1, =irq
        str     r1, [r0]
        ldr     r0, =main
        mov     lr, pc
        bx      r0
4:      b       4b
        .pool

        .section .iwram, "ax", %progbits
        .arm
irq:    mov     r0, #0x04000000         @ BIOS has saved r0-r3, r12, lr
        ldr     r1, [r0, #0x200]!
        and     r1, r1, r1, lsr #16
        strh    r1, [r0, #2]
        ldr     r2, =0x03007FF8
        ldrh    r3, [r2]
        orr     r3, r3, r1
        strh    r3, [r2]
        tst     r1, #1
        bxeq    lr
        @ Run the handler on the main stack, since it may do real work such as
        @ mixing sound and the interrupt stack is tiny. Interrupts stay off.
        stmfd   sp!, {r4, lr}
        msr     cpsr_c, #0x9F
        mov     r4, sp
        bic     sp, sp, #7
        stmfd   sp!, {r4, lr}
        ldr     r0, =vblank_handler
        mov     lr, pc
        bx      r0
        ldmfd   sp!, {r4, lr}
        mov     sp, r4
        msr     cpsr_c, #0x92
        ldmfd   sp!, {r4, lr}
        bx      lr
        .pool
