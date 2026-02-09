/*
 * Linker script for FUZIX on QEMU virt RISC-V 32-bit
 *
 * QEMU virt memory map:
 *   0x00001000 - 0x00011FFF : Boot ROM
 *   0x02000000 - 0x0200FFFF : CLINT
 *   0x0C000000 - 0x0FFFFFFF : PLIC
 *   0x10000000 - 0x10000FFF : UART0
 *   0x10001000 - 0x10001FFF : VirtIO
 *   0x80000000 - ...        : RAM
 */

OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
    /* QEMU virt RAM starts at 0x80000000 */
    ram (rwx) : ORIGIN = 0x80000000, LENGTH = 128M
}

SECTIONS
{
    . = ORIGIN(ram);

    .text :
    {
        _text_start = .;
        *(.text.init)       /* Startup code first */
        *(.text .text.*)
        . = ALIGN(16);
        *(.rodata .rodata.*)
        . = ALIGN(4);
        _text_end = .;
    } > ram

    .data :
    {
        . = ALIGN(16);
        _data_start = .;

        /* Global pointer should point here + 0x800 for efficient access */
        PROVIDE(__global_pointer$ = . + 0x800);

        *(.sdata .sdata.*)
        *(.data .data.*)
        *(.got.plt) *(.got)
        . = ALIGN(4);
        _data_end = .;
    } > ram

    .bss :
    {
        . = ALIGN(16);
        __bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
        _end = .;
        __end = .;
    } > ram

    /* Kernel heap and user space start after BSS */
    . = ALIGN(4096);
    _heap_start = .;

    /* Discard sections */
    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }

    /* Debug sections */
    .stab 0 (NOLOAD) : { *(.stab) }
    .stabstr 0 (NOLOAD) : { *(.stabstr) }
    .debug 0 (NOLOAD) : { *(.debug) }
    .debug_info 0 (NOLOAD) : { *(.debug_info) }
    .debug_abbrev 0 (NOLOAD) : { *(.debug_abbrev) }
    .debug_line 0 (NOLOAD) : { *(.debug_line) }
    .debug_frame 0 (NOLOAD) : { *(.debug_frame) }
    .debug_str 0 (NOLOAD) : { *(.debug_str) }
    .debug_loc 0 (NOLOAD) : { *(.debug_loc) }
    .debug_ranges 0 (NOLOAD) : { *(.debug_ranges) }
}
