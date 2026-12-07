/* PHM-32A core 1 payload linker script: runs in place from flash, with a
 * small RAM-resident section used to compare XIP against SRAM execution.
 */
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
        . = ALIGN(4);
        __ramfunc_lma_start = .;
    } > FLASH

    .ramfunc : {
        __ramfunc_vma_start = .;
        *(.ramfunc*)
        . = ALIGN(4);
        __ramfunc_vma_end = .;
    } > RAM AT > FLASH

    __ramfunc_lma_end = __ramfunc_lma_start + SIZEOF(.ramfunc);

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
