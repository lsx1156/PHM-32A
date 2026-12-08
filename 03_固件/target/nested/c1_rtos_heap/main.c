/*
 * PHM-32A nested kernel, M4: FreeRTOS on core 1 (single core, no MPU).
 *
 * Core 0 runs Zephyr and starts this image with the SIO FIFO handshake:
 *   vector table at 0x10100000, MSP = top of the core-1 RAM window.
 * No reset hardware pulls us in, so the entry point has to do the parts a
 * normal reset handler would: copy .data from flash to RAM, zero .bss.
 */
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "phm_shared.h"

/* ---- memory layout (must match c1_rtos.ld) ---------------------------- */
extern uint32_t __data_lma_start[];
extern uint32_t __data_vma_start[];
extern uint32_t __data_vma_end[];
extern uint32_t __bss_start[];
extern uint32_t __bss_end[];
extern uint32_t __stack_top[];

/* ---- shared page ------------------------------------------------------ */
#define SH ((volatile uint32_t *)SHARED_BASE)

static volatile uint32_t g_ticks_hi;

/* ---- a real task: heartbeat + command pump ---------------------------- */

static void task_vib(void *arg)
{
    (void)arg;
    uint32_t seq = 0;

    for (;;) {
        SH_V_APP_TICKS += 1u;
        SH_V_APP_SEQ = seq++;
        if (seq == 0u) {
            /* First pass through a scheduled task: the scheduler is alive. */
            SH_V_STAGE = STAGE_RUNNING;
            SH_V_DONE = 1u;
        }

        /* Do some deterministic work so the stack high-water mark is real. */
        volatile uint32_t acc = 0;
        for (uint32_t i = 0; i < 64u; i++) {
            acc += i;
        }
        (void)acc;

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void task_stats(void *arg)
{
    (void)arg;
    for (;;) {
        SH_V_HEAP_FREE = (uint32_t)xPortGetFreeHeapSize();
        SH_V_STACK_HWM_VIB =
            (uint32_t)uxTaskGetStackHighWaterMark(NULL);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/* ---- hooks ------------------------------------------------------------ */
void vAssertCalled(const char *file, int line)
{
    (void)file;
    SH_V_ERROR = 0xA55E0000u | ((uint32_t)line & 0xFFFFu);
    SH_V_STAGE = STAGE_FAULT;
    SH_HEART = 0xBAD0BAD0u;
    SH_V_DONE = 1u; /* wake core 0 so it can print the error code */
    for (;;) {
        __asm volatile("nop");
    }
}

void vApplicationMallocFailedHook(void)
{
    SH_V_ERROR = 0xDEAD0001u;
    SH_V_STAGE = STAGE_FAULT;
    SH_V_DONE = 1u;
    for (;;) {
        __asm volatile("nop");
    }
}

void vApplicationStackOverflowHook(TaskHandle_t pxTask, char *pcTaskName)
{
    (void)pxTask;
    SH_V_ERROR = 0xDEAD0002u;
    SH_V_STAGE = STAGE_FAULT;
    SH_V_DONE = 1u;
    SH_V_STACK_OVF_NAME = ((uint32_t)(uintptr_t)pcTaskName);
    for (;;) {
        __asm volatile("nop");
    }
}

/* ---- entry ------------------------------------------------------------ */
static void c1_main(void)
{
    SH_V_WHOAMI_APP = 0x46524545u; /* "FREE" */
    SH_HEART = 1u;
    SH_V_APP_TICKS = 0;
    SH_V_ERROR = 0;

    BaseType_t ok = pdPASS;

    ok &= xTaskCreate(task_vib, "vib", 256, NULL, 2, NULL);
    ok &= xTaskCreate(task_stats, "stats", 256, NULL, 1, NULL);

    SH_V_STAGE = STAGE_TASKS;

    if (ok != pdPASS) {
        SH_V_ERROR = 0xDEAD0003u;
        SH_V_STAGE = STAGE_FAULT;
        SH_V_DONE = 1u;
        for (;;) {
            __asm volatile("nop");
        }
    }

    SH_V_STAGE = STAGE_SCHED;
    vTaskStartScheduler(); /* never returns unless the idle task cannot start */

    SH_V_ERROR = 0xDEAD0004u;
    SH_V_STAGE = STAGE_FAULT;
    SH_V_DONE = 1u;
    for (;;) {
        __asm volatile("nop");
    }
}

/* The RP2350 port exports SDK-style handler names, not the CMSIS ones. */
extern void isr_svcall(void);
extern void isr_pendsv(void);
extern void isr_systick(void);

extern void (*const c1_vectors[16])(void);

void c1_reset_handler(void)
{
    SH_STACK_MIN = 0x4D490001u;   /* build id: M4 + vector fix */
    SH_V_STAGE = STAGE_RESET;

    /* Core 1 arrives here straight from the bootrom handshake, so none of the
     * SDK's runtime_init has run: the FPU is still off and VTOR may point at
     * whatever the launcher left behind. Both have to be right before the
     * kernel touches S0-S15 in PendSV. */
    *(volatile uint32_t *)0xE000ED88u |= (0xFu << 20);   /* CPACR: CP10/CP11 */
    __asm volatile("dsb" ::: "memory");
    __asm volatile("isb" ::: "memory");

    *(volatile uint32_t *)0xE000ED08u = (uint32_t)c1_vectors;  /* VTOR */

    uint32_t *src = __data_lma_start;
    uint32_t *dst = __data_vma_start;

    while (dst < __data_vma_end) {
        *dst++ = *src++;
    }
    for (uint32_t *p = __bss_start; p < __bss_end; p++) {
        *p = 0u;
    }

    SH_V_STAGE = STAGE_DATA;

    /* SysTick is per core on Cortex-M33, so enabling it here does not
     * disturb core 0's scheduler. Interrupt priorities are set by the port. */
    c1_main();
}

/* Handler names come from the ARM_CM33_NTZ port (portasm.h / port.c). */
extern void SVC_Handler(void);
extern void PendSV_Handler(void);
extern void SysTick_Handler(void);

/* A bare "IPSR=3" tells us nothing, so record the fault status registers and
 * the stacked PC. EXC_RETURN bit 2 selects the stack that holds the frame. */
void c1_fault_record(unsigned int exc_ret)
{
    unsigned int psp;
    unsigned int msp;

    __asm volatile("mrs %0, psp" : "=r"(psp));
    __asm volatile("mrs %0, msp" : "=r"(msp));

    volatile unsigned int *frame =
        (exc_ret & 0x4u) ? (volatile unsigned int *)psp : (volatile unsigned int *)msp;

    SH_V_CFSR = *(volatile unsigned int *)0xE000ED28u; /* CFSR  */
    SH_V_HFSR = *(volatile unsigned int *)0xE000ED2Cu; /* HFSR  */
    SH_V_EXC_RET = exc_ret;
    SH_V_FAULT_PC = frame[6];

    SH_V_ERROR = 0xFA000000u | (*(volatile unsigned int *)0xE000ED04u & 0x1FFu);
    SH_V_STAGE = STAGE_FAULT;
    SH_V_DONE = 1u;
    for (;;) {
        __asm volatile("nop");
    }
}

__attribute__((naked)) static void c1_fault_handler(void)
{
    __asm volatile("mov r0, lr\n\t"
                   "bl c1_fault_record\n\t"
                   "b .\n\t");
}

/* ARMv8-M vector table: 16 entries. Slot 1 is the entry point used by the
 * core-0 launcher (it reads [vtor + 4]). */
__attribute__((section(".vectors"), used))
void (*const c1_vectors[16])(void) = {
    (void (*)(void))__stack_top, /* 0  initial MSP */
    c1_reset_handler,            /* 1  reset / launcher entry */
    c1_fault_handler,            /* 2  NMI */
    c1_fault_handler,            /* 3  HardFault */
    c1_fault_handler,            /* 4  MemManage */
    c1_fault_handler,            /* 5  BusFault */
    c1_fault_handler,            /* 6  UsageFault */
    c1_fault_handler,            /* 7  SecureFault */
    c1_fault_handler,            /* 8  reserved */
    c1_fault_handler,            /* 9  reserved */
    c1_fault_handler,            /* 10 reserved */
    isr_svcall,                  /* 11 SVCall */
    c1_fault_handler,            /* 12 DebugMonitor */
    c1_fault_handler,            /* 13 reserved */
    isr_pendsv,                  /* 14 PendSV */
    isr_systick,                 /* 15 SysTick */
};
