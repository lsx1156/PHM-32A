#ifndef PHM_SDK_SHIM_PICO_H
#define PHM_SDK_SHIM_PICO_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* The FreeRTOS RP2350 port includes <pico.h> for a handful of section
 * attributes and bool types. Our image has a single .text section in XIP
 * flash plus the .data/.bss window, so the placement attributes degenerate
 * to plain functions. */
#define __not_in_flash(group)
#define __not_in_flash_func(f) f
#define __time_critical_func(f) f
#define __no_inline_not_in_flash_func(f) f
#define __in_flash(group)
#define __in_ram(group)
#define __scratch_x(group)
#define __scratch_y(group)

#define PICO_ON_DEVICE 1
#define LIB_PICO_STDIO 0

/* SIO CPUID tells which core is executing this code. */
#define SIO_BASE_ADDR 0xD0000000u
#ifndef SIO_BASE
#define SIO_BASE 0xD0000000u
#endif
static inline uint32_t get_core_num(void) {
    return *(volatile uint32_t *)SIO_BASE_ADDR;
}

#endif /* PHM_SDK_SHIM_PICO_H */
