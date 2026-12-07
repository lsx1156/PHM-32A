/*
 * Core-1 image for the nested-kernel experiment.
 *
 * FLASH 0x10100000 : vector table + code + .data load image (XIP)
 * RAM   0x20076000 : .data, .bss, idle/heap, task stacks
 *
 * The window starts at 0x20076000 to stay clear of the shared page
 * (0x20070000..0x20076000) and of everything Zephyr uses on core 0.
 */
ENTRY(c1_reset_handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x10100000, LENGTH = 192K
    RAM   (rwx) : ORIGIN = 0x20076000, LENGTH = 24K
}

SECTIONS
{
    .vectors : ALIGN(4)
    {
        KEEP(*(.vectors))
    } > FLASH

    .text : ALIGN(4)
    {
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .data : ALIGN(4)
    {
        __data_vma_start = .;
        *(.data*)
        . = ALIGN(4);
        __data_vma_end = .;
    } > RAM AT > FLASH
    __data_lma_start = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(4)
    {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    .stack (NOLOAD) : ALIGN(8)
    {
        . = . + 0x1000; /* 4 KB of MSP for exceptions while scheduling */
        __stack_top = .;
    } > RAM

    ASSERT(__bss_end <= __stack_top - 0x1000, "core1 RAM window overflow")

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) }
}
