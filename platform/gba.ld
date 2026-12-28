/* Linker script for the examples. .iwram and .sbss match devkitARM's names. */
OUTPUT_ARCH(arm)
ENTRY(_start)
MEMORY {
    rom   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
    ewram (rwx) : ORIGIN = 0x02000000, LENGTH = 256K
    iwram (rwx) : ORIGIN = 0x03000000, LENGTH = 31K
}
SECTIONS {
    .text : { KEEP(*(.crt0)) *(.text .text.*) *(.rodata .rodata.*) *(.glue*) *(.vfp11_veneer) . = ALIGN(4); } > rom
    .ARM.exidx : { *(.ARM.exidx*) } > rom
    .data : ALIGN(4) { __data_start = .; *(.iwram .iwram.*) . = ALIGN(4); *(.data .data.*) . = ALIGN(4); __data_end = .; } > iwram AT > rom
    __data_lma = LOADADDR(.data);
    .bss (NOLOAD) : ALIGN(4) { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > iwram
    .sbss (NOLOAD) : ALIGN(4) { __sbss_start = .; *(.sbss .sbss.*) . = ALIGN(4); __sbss_end = .; } > ewram
    .maps : ALIGN(4) { *(.maps) } > rom
}
