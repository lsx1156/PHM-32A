#ifndef PHM_SDK_SHIM_EXCEPTION_H
#define PHM_SDK_SHIM_EXCEPTION_H

#include <stdint.h>

/* The port calls this to install exclusive handlers. Our image drives
 * exception vectors through its own table (VTOR), so installation is a
 * no-op: the table already points at the port entry points. */
static inline void exception_set_exclusive_handler(uint32_t num, void (*handler)(void)) {
    (void)num;
    (void)handler;
}

/* Exception numbers used by the RP2350 port when it installs its handlers.
 * Values are the ARMv8-M exception numbers (same as the vector table slots). */
enum exception_number {
    NMI_EXCEPTION      = 2,
    HARDFAULT_EXCEPTION = 3,
    MEMMANAGE_EXCEPTION = 4,
    BUSFAULT_EXCEPTION  = 5,
    USAGEFAULT_EXCEPTION = 6,
    SECUREFAULT_EXCEPTION = 7,
    SVCALL_EXCEPTION   = 11,
    DEBUGMON_EXCEPTION = 12,
    PENDSV_EXCEPTION   = 14,
    SYSTICK_EXCEPTION  = 15
};

#endif /* PHM_SDK_SHIM_EXCEPTION_H */
