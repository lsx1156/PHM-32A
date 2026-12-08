#ifndef PHM_SDK_SHIM_ADDRESS_MAPPED_H
#define PHM_SDK_SHIM_ADDRESS_MAPPED_H

#include <stdint.h>

/* Register access helpers from the SDK. They are plain volatile accesses;
 * the compiler is not allowed to reorder them across each other because the
 * pointer types are volatile-qualified. */
#define __iom volatile
typedef volatile uint32_t io_rw_32;
typedef const volatile uint32_t io_ro_32;
typedef volatile uint32_t io_wo_32;

static inline void hw_set_bits(io_rw_32 *addr, uint32_t mask) {
    *addr = *addr | mask;
}

static inline void hw_clear_bits(io_rw_32 *addr, uint32_t mask) {
    *addr = *addr & ~mask;
}

static inline void hw_write_masked(io_rw_32 *addr, uint32_t value, uint32_t mask) {
    *addr = (*addr & ~mask) | (value & mask);
}

static inline void hw_put_aligned(io_rw_32 *addr, uint32_t value) {
    *addr = value;
}

static inline uint32_t hw_get_aligned(io_ro_32 *addr) {
    return *addr;
}

#endif /* PHM_SDK_SHIM_ADDRESS_MAPPED_H */
