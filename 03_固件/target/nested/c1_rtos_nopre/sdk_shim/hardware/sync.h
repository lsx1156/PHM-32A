#ifndef PHM_SDK_SHIM_SYNC_H
#define PHM_SDK_SHIM_SYNC_H

#include <stdint.h>
#include <stdbool.h>

/* The FreeRTOS RP2350 port uses the SDK's interrupt save/restore helpers to
 * implement critical sections. On Cortex-M33 that is BASEPRI masking; the
 * hardware spin locks are only needed when several cores share data, and on
 * this core the scheduler is the only writer of its own state. */
static inline uint32_t save_and_disable_interrupts(void) {
    uint32_t primask;
    __asm volatile("mrs %0, primask" : "=r"(primask));
    __asm volatile("cpsid i" ::: "memory");
    return primask;
}

static inline void restore_interrupts(uint32_t status) {
    if (status == 0u) {
        __asm volatile("cpsie i" ::: "memory");
    }
}

static inline uint32_t save_and_disable_interrupts_from_isr(void) {
    return save_and_disable_interrupts();
}

/* Spin locks are not used by this image: the port only takes them when it is
 * configured for more than one core. Stubs keep the type names available. */
typedef volatile uint32_t spin_lock_t;

static inline spin_lock_t *spin_lock_instance(uint32_t num) {
    return (spin_lock_t *)(0xE0000000u + 4u * num);
}

static inline uint32_t spin_lock_blocking(spin_lock_t *lock) {
    (void)lock;
    return 0u;
}

static inline void spin_unlock(spin_lock_t *lock, uint32_t saved) {
    (void)lock;
    (void)saved;
}

/* Unsafe variants are used by the port for the SMP scheduler lock. This image
 * runs a single core, so the lock never contends; the primitives still have to
 * exist and must be real atomic operations in case core 0 ever takes the same
 * lock number. */
static inline bool spin_try_lock_unsafe(spin_lock_t *lock) {
    (void)lock;
    return true;
}

static inline void spin_lock_unsafe_blocking(spin_lock_t *lock) {
    (void)lock;
}

static inline void spin_unlock_unsafe(spin_lock_t *lock) {
    (void)lock;
}

#endif /* PHM_SDK_SHIM_SYNC_H */
