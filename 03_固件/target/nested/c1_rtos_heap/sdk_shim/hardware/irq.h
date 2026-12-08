#ifndef PHM_SDK_SHIM_IRQ_H
#define PHM_SDK_SHIM_IRQ_H

#include <stdint.h>

/* Core 1 owns no SDK-managed interrupts: every exception it takes is
 * delivered through its own vector table. These are the only two calls the
 * port makes into hardware/irq.h. */
static inline void irq_set_enabled(uint32_t num, int enabled) {
    (void)num;
    (void)enabled;
}

static inline void irq_set_priority(uint32_t num, uint8_t prio) {
    volatile uint8_t *ipr = (volatile uint8_t *)0xE000E400u;
    ipr[num] = prio;
}

#endif /* PHM_SDK_SHIM_IRQ_H */
