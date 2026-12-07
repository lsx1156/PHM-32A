/* PHM-32A core 1 payload linker script: runs in place from flash. */
ENTRY(c1_entry)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x10100000, LENGTH = 64K
    RAM   (rwx) : ORIGIN = 0x20076000, LENGTH = 8K
}

SECTIONS
{
    .text : {
        KEEP(*(.vectors))
        *(.text*)
        *(.rodata*)
    } > FLASH

    .data : {
        *(.data*)
    } > RAM AT > FLASH

    .bss (NOLOAD) : {
        *(.bss*)
        *(COMMON)
    } > RAM

    __stack_bottom = ORIGIN(RAM) + LENGTH(RAM);
    __stack_top = __stack_bottom;
}
