/* PHM-32A core 1 micro-scheduler image: core 0 loads it at 0x10100000 and
 * reads the reset vector out of the vector table, so .vectors must come
 * first and the stack top lives at the end of the reserved RAM block.
 *
 * Note on the location counter: a symbol assigned between two output
 * sections keeps whatever region the previous section used. Assigning
 * __bss_start right after ".text > FLASH" therefore yields a FLASH address,
 * and the C side's "zero the bss" loop then writes into the XIP window and
 * bus-faults before it can report anything. Both bss bounds must be defined
 * inside the .bss block, i.e. inside RAM.
 */
ENTRY(c1_entry)

MEMORY
{
	FLASH (rx)  : ORIGIN = 0x10100000, LENGTH = 192K
	RAM   (rwx) : ORIGIN = 0x20076000, LENGTH = 24K
}

SECTIONS
{
	.vectors : {
		KEEP(*(.vectors))
	} > FLASH

	.text : {
		*(.text*)
		*(.rodata*)
	} > FLASH

	.bss (NOLOAD) : {
		__bss_start = .;
		*(.bss*)
		*(COMMON)
		. = ALIGN(4);
		__bss_end = .;
	} > RAM

	.stack (NOLOAD) : {
		. = . + 4096;
		__stack_top = .;
	} > RAM

	ASSERT(__bss_start >= ORIGIN(RAM), "bss must live in RAM, not in flash")
	ASSERT(__bss_end <= __stack_top - 4096, "core1 RAM overflows the reserved block")
}
