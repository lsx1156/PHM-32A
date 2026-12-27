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
static TickType_t g_vib_last;
volatile unsigned int g_sw_count;
void * volatile g_cur_tcb;

static void scs_snapshot(volatile unsigned int *dst);

/* ---- 1 MHz 自由运行计数器（TIMER0.TIMELR），用于 µs 级抖动 ---------- */
#define TIMER0_BASE 0x400B0000u
static inline uint32_t now_us(void)
{
    return *(volatile uint32_t *)(TIMER0_BASE + 0x28u); /* TIMELR */
}


#define TICKS_REG(off) (*(volatile uint32_t *)(0x40108000u + (off)))
static void c1_tick_enable(void);

/* ---- a real task: heartbeat + command pump ---------------------------- */


/* 停核函数：整段放 RAM。核 0 擦写片内 flash 期间 XIP 会短暂关闭，
 * 核 1 只要还在取指 flash 就会取到总线错误，因此必须停在这里自旋：
 * 先屏蔽除 NMI/HardFault 外的全部中断，再等 BUSY 清零，全程只读 SRAM。 */
__attribute__((section(".data"), noinline))
void c1_flash_park(void)
{
    uint32_t basepri_save;

    if (SH_V_FLASH_BUSY == 0u) {
        return;
    }
    __asm volatile ("mrs %0, basepri" : "=r" (basepri_save));
    __asm volatile ("msr basepri, %0" :: "r" (0x20u));
    SH_V_FLASH_ACK = 1u;
    while (SH_V_FLASH_BUSY != 0u) {
        __asm volatile ("nop");
    }
    SH_V_FLASH_ACK = 0u;
    __asm volatile ("msr basepri, %0" :: "r" (basepri_save));
}

static void task_vib(void *arg)
{
    (void)arg;
    uint32_t seq = 0;
    uint32_t next = now_us();

    for (;;) {
        /* 10 ms 周期由 vTaskDelayUntil 保证，抖动由 TIMELR 量出来 */
        c1_flash_park();
        uint32_t t0 = now_us();
        int32_t  d  = (int32_t)(t0 - next);
        if (d != 0) {
            uint32_t ad = (uint32_t)(d > 0 ? d : -d);
            if (SH_SCHED_MAX == 0u || ad > SH_SCHED_MAX) { SH_SCHED_MAX = ad; }
            if (SH_SCHED_MIN == 0u || ad < SH_SCHED_MIN) { SH_SCHED_MIN = ad; }
            SH_SCHED_LAST = ad;
        }
        next += 10000u;

        /* 预热 200 拍后清零抖动统计，把启动瞬态挡在外面 */
        if (seq == 20u) { SH_SCHED_MIN = 0u; SH_SCHED_MAX = 0u; }

        SH_V_APP_TICKS += 1u;
        if (seq == 0u) {
            SH_V_STAGE = STAGE_RUNNING;
            SH_V_DONE = 1u;
            scs_snapshot(&SH_SCS_POST(0));
        }
        SH_V_APP_SEQ = seq++;

        /* M7-b 自测：tick 300（约 3 s）发起一次合法下发；tick 900 发起一次非法
         * （告警阈值低于预警），核 0 应 reject 且参数不变。 */
        if (seq == 1501u || seq == 2501u) {
            uint32_t s = (SH_P_SEQ & ~1u) + 2u;
            SH_P_SEQ = s - 1u;
            __asm volatile("dmb sy" ::: "memory");
            if (seq == 1501u) {
                SH_P_VAL(P_TEMP_WARN) = 55; SH_P_VAL(P_TEMP_ALARM) = 85;
                SH_P_VAL(P_VIB_WARN) = 60;  SH_P_VAL(P_VIB_ALARM) = 120;
                SH_P_VAL(P_SCAN_MS) = 10;   SH_P_VAL(P_MB_ADDR) = 2;
                SH_P_VAL(P_RSV0) = 0;       SH_P_VAL(P_RSV1) = 0;
            } else {
                SH_P_VAL(P_TEMP_WARN) = 90; SH_P_VAL(P_TEMP_ALARM) = 70;  /* 非法：报警 < 预警 */
                SH_P_VAL(P_VIB_WARN) = 60;  SH_P_VAL(P_VIB_ALARM) = 120;
                SH_P_VAL(P_SCAN_MS) = 10;   SH_P_VAL(P_MB_ADDR) = 2;
                SH_P_VAL(P_RSV0) = 0;       SH_P_VAL(P_RSV1) = 0;
            }
            __asm volatile("dmb sy" ::: "memory");
            SH_P_SEQ = s;
        }

        /* 读核 0 的双缓冲快照（seqlock），读到撕裂就重试并计数 */
        uint32_t s1, s2;
        int32_t  v0 = 0, v1 = 0;
        do {
            s1 = SH_SNAP_SEQ;
            if (s1 & 1u) { continue; }
            /* issue #2 N6：acquire 屏障——确保先读到 seq 再读 payload，
             * 与核心 0 的写侧“数据后、seq 前”的两条 dmb 配对。 */
            __asm volatile("dmb sy" ::: "memory");
            v0 = SH_SNAP(0);
            v1 = SH_SNAP(1);
            s2 = SH_SNAP_SEQ;
        } while (s1 != s2 || (s2 & 1u));
        SH_V_SNAP_SEEN += 1u;

        /* 反向环：把“我看到的快照序号 + 一个特征值”送回核 0 */
        uint32_t h = SH_RX_HEAD;
        SH_RX_SEQ(h) = seq;
        SH_RX_VAL(h) = (uint32_t)(v0 + v1);
        __asm volatile("dmb sy" ::: "memory");
        SH_RX_HEAD = h + 1u;
        SH_V_RX_PUSHED += 1u;
        SH_TASK_RUNS += 1u;

        vTaskDelayUntil(&g_vib_last, pdMS_TO_TICKS(10));
    }
}

static void task_cmd(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t t = SH_CMD_TAIL;
        if (t != SH_CMD_HEAD) {
            uint32_t cmd = SH_CMD_SLOT(t);
            SH_CMD_TAIL = t + 1u;
            SH_APPLIED += 1u;
            SH_SPIN += (cmd & 0xFFu);
        }
        vTaskDelay(pdMS_TO_TICKS(2));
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
void vApplicationTickHook(void)
{
    SH_V_TICKS += 1u;
    SH_V_SWITCHES = g_sw_count;
    SH_V_TCB = (unsigned int)g_cur_tcb;
}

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



/* ---- RP2350 TICKS: 打开核 1 的 tick 生成器 ---------------------------- */
static void c1_tick_enable(void)
{
    /* PROC1_CYCLES: clk_sys(150 MHz) / 150 = 1 MHz 参考 */
    TICKS_REG(0x10u) = 149u;
    /* PROC1_CTRL: bit0 ENABLE，bit1 RUNNING 为只读 */
    TICKS_REG(0x0Cu) = TICKS_REG(0x0Cu) | 1u;

    SH_TICKS_CTRL = TICKS_REG(0x0Cu);
    SH_TICKS_CNT0 = TICKS_REG(0x14u);
}

/* ---- SCS probe -------------------------------------------------------- */
static void scs_snapshot(volatile unsigned int *dst)
{
    uint32_t csr, rvr, cvr, icsr, shpr3, primask, basepri;

    __asm volatile("mrs %0, primask" : "=r"(primask));
    __asm volatile("mrs %0, basepri" : "=r"(basepri));
    csr   = *(volatile uint32_t *)0xE000E010u; /* SYST_CSR  */
    rvr   = *(volatile uint32_t *)0xE000E014u; /* SYST_RVR  */
    cvr   = *(volatile uint32_t *)0xE000E018u; /* SYST_CVR  */
    icsr  = *(volatile uint32_t *)0xE000ED04u; /* ICSR      */
    shpr3 = *(volatile uint32_t *)0xE000ED20u; /* SHPR3     */

    dst[0] = csr;
    dst[1] = rvr;
    dst[2] = cvr;
    dst[3] = icsr;
    dst[4] = shpr3;
    dst[5] = primask;
    dst[6] = basepri;
}

/* ---- entry ------------------------------------------------------------ */
static void c1_main(void)
{
    SH_V_WHOAMI_APP = 0x46524545u; /* "FREE" */
    SH_HEART = 1u;
    SH_V_APP_TICKS = 0;
    SH_V_ERROR = 0;

    scs_snapshot(&SH_SCS_PRE(0));
    c1_tick_enable();

    BaseType_t ok = pdPASS;

    ok &= xTaskCreate(task_vib, "vib", 256, NULL, 2, NULL);
    ok &= xTaskCreate(task_cmd, "cmd", 256, NULL, 3, NULL);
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
    SVC_Handler,                 /* 11 SVCall */
    c1_fault_handler,            /* 12 DebugMonitor */
    c1_fault_handler,            /* 13 reserved */
    PendSV_Handler,              /* 14 PendSV */
    SysTick_Handler,             /* 15 SysTick */
};
