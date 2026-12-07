/*
 * Minimal Pico SDK shims for the RP2350 FreeRTOS port.
 *
 * The port expects a handful of SDK helpers (clock frequency, exception
 * handler installation, irq enable). Pulling the whole SDK into a core-1
 * payload image is not worth it, and it would also drag in the SDK's own
 * startup, which must not run on the second core. The three functions below
 * are all the port actually calls; everything else is provided by our own
 * startup code and vector table.
 */
#ifndef PHM_SDK_SHIM_CLOCKS_H
#define PHM_SDK_SHIM_CLOCKS_H

#include <stdint.h>

typedef enum {
    clk_gpout0 = 0,
    clk_gpout1,
    clk_gpout2,
    clk_gpout3,
    clk_ref,
    clk_sys,
    clk_peri,
    clk_usb,
    clk_adc,
    clk_rtc,
    CLK_COUNT
} clock_num_t;

/* Core 0 leaves the system clock at its boot default; core 1 must not change
 * it, it only needs the number to compute the SysTick reload value. */
#ifndef PHM_CLK_SYS_HZ
#define PHM_CLK_SYS_HZ 150000000u
#endif

static inline uint32_t clock_get_hz(clock_num_t clk) {
    (void)clk;
    return PHM_CLK_SYS_HZ;
}

static inline void clocks_init(void) {}

#endif /* PHM_SDK_SHIM_CLOCKS_H */
