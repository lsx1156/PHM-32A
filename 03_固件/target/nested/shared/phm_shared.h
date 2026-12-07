/*
 * PHM-32A nested kernel - shared memory layout
 *
 * One header, two images. Core 1 is compiled freestanding against this file
 * and Core 0 includes the same file, so an offset can never drift apart
 * between the two independently linked binaries.
 *
 * Addresses are absolute on purpose: neither image carries a linker symbol
 * the other could resolve, so the contract has to live in text.
 */
#ifndef PHM_SHARED_H
#define PHM_SHARED_H

#define SHARED_BASE 0x20070000u

/* --- identity and liveness (M0) ------------------------------------- */
#define SH_MAGIC     (*(volatile unsigned int *)(SHARED_BASE + 0x00))
#define SH_COUNTER   (*(volatile unsigned int *)(SHARED_BASE + 0x04))
#define SH_HEART     (*(volatile unsigned int *)(SHARED_BASE + 0x08))
#define SH_WHOAMI    (*(volatile unsigned int *)(SHARED_BASE + 0x0C))

/* --- forward command ring, Core 0 -> Core 1 (M1) -------------------- */
#define SH_CMD_DEPTH 4u
#define SH_CMD_HEAD  (*(volatile unsigned int *)(SHARED_BASE + 0x10))
#define SH_CMD_TAIL  (*(volatile unsigned int *)(SHARED_BASE + 0x14))
#define SH_CMD_SLOT(i) (*(volatile unsigned int *)(SHARED_BASE + 0x18 + (((i) & (SH_CMD_DEPTH - 1u)) * 4u)))
#define SH_SPIN      (*(volatile unsigned int *)(SHARED_BASE + 0x28))
#define SH_APPLIED   (*(volatile unsigned int *)(SHARED_BASE + 0x2C))

/* --- M2 measurements ------------------------------------------------ */
#define SH_V_FLASH_US (*(volatile unsigned int *)(SHARED_BASE + 0x30))
#define SH_V_RAM_US   (*(volatile unsigned int *)(SHARED_BASE + 0x34))
#define SH_V_ITERS    (*(volatile unsigned int *)(SHARED_BASE + 0x38))
#define SH_V_RAMCOPY  (*(volatile unsigned int *)(SHARED_BASE + 0x3C))
#define SH_STACK_HWM  (*(volatile unsigned int *)(SHARED_BASE + 0x40))
#define SH_V_DONE     (*(volatile unsigned int *)(SHARED_BASE + 0x44))

/* --- M3 feature snapshot, Core 0 -> Core 1, double buffered ---------
 * Writer: seq = seq + 1 (odd, "writing"), copy payload, seq = seq + 1
 * (even, "stable"). Reader: read seq, copy payload, read seq again; the
 * copy is valid only when both reads are equal and even. This is the
 * seqlock pattern from the design spec, tested here on real memory.
 */
#define SH_SNAP_SEQ   (*(volatile unsigned int *)(SHARED_BASE + 0x50))
#define SH_SNAP_WORDS 8u
#define SH_SNAP(i)    (*(volatile int *)(SHARED_BASE + 0x54 + ((i) * 4u)))

/* --- M3 reverse ring, Core 1 -> Core 0 ------------------------------
 * Every item is {seq, value}; seq counts items produced by Core 1, value
 * is the snapshot seq it consumed. Fixed size, whole item committed.
 */
#define SH_RX_DEPTH  8u
#define SH_RX_HEAD   (*(volatile unsigned int *)(SHARED_BASE + 0x74))
#define SH_RX_TAIL   (*(volatile unsigned int *)(SHARED_BASE + 0x78))
#define SH_RX_SEQ(i)   (*(volatile unsigned int *)(SHARED_BASE + 0x7C + (((i) & (SH_RX_DEPTH - 1u)) * 8u)))
#define SH_RX_VAL(i)   (*(volatile unsigned int *)(SHARED_BASE + 0x80 + (((i) & (SH_RX_DEPTH - 1u)) * 8u)))

/* --- M3 result counters --------------------------------------------- */
#define SH_V_SNAP_WRITTEN (*(volatile unsigned int *)(SHARED_BASE + 0xBC))
#define SH_V_SNAP_SEEN    (*(volatile unsigned int *)(SHARED_BASE + 0xC0))
#define SH_V_SNAP_TORN    (*(volatile unsigned int *)(SHARED_BASE + 0xC4))
#define SH_V_RX_PUSHED    (*(volatile unsigned int *)(SHARED_BASE + 0xC8))

/* --- M4: FreeRTOS-on-core-1 status -----------------------------------
 * 0xD0 upwards was unused by M0..M3; core 0 reads these to prove that a
 * second RTOS is actually scheduling tasks on core 1 rather than spinning.
 */
#define SH_V_WHOAMI_APP    (*(volatile unsigned int *)(SHARED_BASE + 0xD0))
#define SH_V_APP_TICKS     (*(volatile unsigned int *)(SHARED_BASE + 0xD4))
#define SH_V_APP_SEQ       (*(volatile unsigned int *)(SHARED_BASE + 0xD8))
#define SH_V_HEAP_FREE     (*(volatile unsigned int *)(SHARED_BASE + 0xDC))
#define SH_V_STACK_HWM_VIB (*(volatile unsigned int *)(SHARED_BASE + 0xE0))
#define SH_V_ERROR         (*(volatile unsigned int *)(SHARED_BASE + 0xE4))
#define SH_V_STACK_OVF_NAME (*(volatile unsigned int *)(SHARED_BASE + 0xE8))
/* Breadcrumb: how far the core-1 image got before it stopped. Core 0 prints
 * it when the image never signals DONE, so a silent hang still reports where. */
#define SH_V_STAGE         (*(volatile unsigned int *)(SHARED_BASE + 0xEC))
/* Fault triage: a HardFault that only reports "3" is useless. These four
 * fields carry the fault status registers and the exception return value. */
#define SH_V_CFSR          (*(volatile unsigned int *)(SHARED_BASE + 0xF0))
#define SH_V_HFSR          (*(volatile unsigned int *)(SHARED_BASE + 0xF4))
#define SH_V_EXC_RET       (*(volatile unsigned int *)(SHARED_BASE + 0xF8))
#define SH_V_FAULT_PC      (*(volatile unsigned int *)(SHARED_BASE + 0xFC))
#define STAGE_RESET      1u  /* reset handler entered */
#define STAGE_DATA       2u  /* .data copied, .bss zeroed */
#define STAGE_TASKS      3u  /* tasks created */
#define STAGE_SCHED      4u  /* about to start the scheduler */
#define STAGE_RUNNING    5u  /* a task has been scheduled */
#define STAGE_FAULT      0xEEu

#define MAGIC_FREERTOS    0x46524545u  /* "FREE" */

/* --- magic values --------------------------------------------------- */
#define MAGIC_ALIVE   0xC0DE1234u
#define MAGIC_CORE1   0x00000001u

#endif /* PHM_SHARED_H */
