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
#define SH_V_TICKS    (*(volatile unsigned int *)(SHARED_BASE + 0x48))
#define SH_V_SWITCHES (*(volatile unsigned int *)(SHARED_BASE + 0x4C))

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
 * SH_V_TCB 原来放在 0x9C，与 SH_RX_SEQ(4)（0x7C + 4*8）同址，vApplicationTickHook
 * 每 tick 写 TCB 会把反向环第 4 槽的序号踩坏（issue #2 N1）。现挪到 0x14C，
 * 即 SCS_POST 之后的空档、FLASH_BUSY 之前，并纳入下面的共享页布局表统一校验。
 */
#define SH_V_TCB           (*(volatile unsigned int *)(SHARED_BASE + 0x14C))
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

/* --- M5: core-1 micro-scheduler --------------------------------------
 * The C' variant puts a scheduler we own on core 1 instead of a second
 * RTOS. These fields let core 0 judge it without any trust: tick counter,
 * dispatch jitter of the 10 ms task, deepest stack word, task runs.
 */
#define SH_SCHED_MIN   (*(volatile unsigned int *)(SHARED_BASE + 0x100))
#define SH_SCHED_MAX   (*(volatile unsigned int *)(SHARED_BASE + 0x104))
#define SH_SCHED_LAST  (*(volatile unsigned int *)(SHARED_BASE + 0x108))
#define SH_STACK_MIN   (*(volatile unsigned int *)(SHARED_BASE + 0x10C))
#define SH_TASK_RUNS   (*(volatile unsigned int *)(SHARED_BASE + 0x110))

/* core1 侧 SCS 快照（core0 读不到另一核的 SysTick，只能由 core1 自己读出来）。
 * pre = vTaskStartScheduler() 之前，post = 第一个任务真正跑起来之后。
 * 顺序: CSR, RVR, CVR, ICSR, SHPR3, PRIMASK, BASEPRI */
#define SH_SCS_PRE(i)  (*(volatile unsigned int *)(SHARED_BASE + 0x114 + ((i) * 4u)))
#define SH_SCS_POST(i) (*(volatile unsigned int *)(SHARED_BASE + 0x130 + ((i) * 4u)))
/* RP2350 TICKS：核 1 的 tick 生成器状态。RUNNING 位为 1 表示参考时钟在跑。
 * 注意：这三字过去放在 0x148..0x150，与 SH_SCS_POST(6)（0x130 + 6*4）同址，
 * 导致 [ticks] 的 proc1_ctrl 被 SCS 快照覆盖恒为 0。现已挪到 SH_P_VAL 之后
 * （0x188 起），并在文件末尾加了编译期防重叠断言。 */
#define SH_TICKS_CTRL  (*(volatile unsigned int *)(SHARED_BASE + 0x188))
#define SH_TICKS_CNT0  (*(volatile unsigned int *)(SHARED_BASE + 0x18C))
#define SH_TICKS_CNT1  (*(volatile unsigned int *)(SHARED_BASE + 0x190))
#define SH_V_FLASH_BUSY (*(volatile unsigned int *)(SHARED_BASE + 0x154))
#define SH_V_FLASH_ACK  (*(volatile unsigned int *)(SHARED_BASE + 0x158))

/* --- M7-b: 参数下发通道 --------------------------------------------
 * Core 1（HMI/Modbus 一侧）以 seqlock 方式写请求：SH_P_SEQ 写奇数 ->
 * 写 SH_P_VAL(0..7) -> SH_P_SEQ 写偶数并 +1。Core 0 在心跳边界轮询，
 * 读到偶数且 != ACK 即快照、校验；合法则应用并存 flash，非法则置 ERR
 * 并保持旧值；处理完把该序号写回 SH_P_ACK。
 */
#define SH_P_SEQ     (*(volatile unsigned int *)(SHARED_BASE + 0x15C))
#define SH_P_ACK     (*(volatile unsigned int *)(SHARED_BASE + 0x160))
#define SH_P_ERR     (*(volatile unsigned int *)(SHARED_BASE + 0x164))
#define SH_P_WORDS   8u
#define SH_P_VAL(i)  (*(volatile int *)(SHARED_BASE + 0x168 + ((i) * 4u)))

/* 参数表（下标即 SH_P_VAL 下标） */
#define P_TEMP_WARN  0   /* 温度预警 °C，默认 60 */
#define P_TEMP_ALARM 1   /* 温度报警 °C，默认 80 */
#define P_VIB_WARN   2   /* 振动预警 mg，默认 50  (0.050 g) */
#define P_VIB_ALARM  3   /* 振动报警 mg，默认 100 (0.100 g) */
#define P_SCAN_MS    4   /* 扫描周期 ms，默认 10 */
#define P_MB_ADDR    5   /* Modbus 站号，默认 1 */
#define P_RSV0       6
#define P_RSV1       7

#define MAGIC_SCHED    0x53434844u  /* "SCHD" */

#define MAGIC_FREERTOS    0x46524545u  /* "FREE" */

/* --- magic values --------------------------------------------------- */
#define MAGIC_ALIVE   0xC0DE1234u
#define MAGIC_CORE1   0x00000001u

/* --- 共享页布局表与编译期全页校验（issue #2 N1）---------------------
 * 上面每一个 SH_* 偏移都必须落在下表的某个区段内，区段按起始地址升序、
 * 互不重叠。新增/挪动字段时先改这张表；枚举与静态断言都由表派生，所以
 * “漏查一段”不再可能：只要相邻两段 assert 全过，且首段从 0 起、末段到
 * 0x6000 止，整页就被证明无重叠覆盖。 */
#define SH_REGION_TABLE(X) \
    X(IDENT,   0x000u, 0x010u) /* magic/counter/heart/whoami               */ \
    X(CMD,     0x010u, 0x030u) /* 正向命令环 head/tail/slot0..3/spin/applied */ \
    X(M2,      0x030u, 0x050u) /* M2 测量 V_FLASH_US..V_SWITCHES            */ \
    X(SNAP,    0x050u, 0x074u) /* M3 seqlock 快照 seq + 8 个 32 位槽        */ \
    X(RX,      0x074u, 0x0BCu) /* 反向环 head/tail + 8×(seq,val)           */ \
    X(RES,     0x0BCu, 0x0D0u) /* M3 结果计数 REQ/DONE/RD/WR               */ \
    X(M4,      0x0D0u, 0x100u) /* M4 FreeRTOS 状态与故障寄存器打包         */ \
    X(M5,      0x100u, 0x114u) /* M5 微调度实验 mini/jitter/ticks/runs     */ \
    X(SCSPRE,  0x114u, 0x130u) /* SCS 快照（进异常前）0..6                  */ \
    X(SCSPOST, 0x130u, 0x14Cu) /* SCS 快照（出异常后）0..6                  */ \
    X(TCB,     0x14Cu, 0x154u) /* 0x14C TCB 指针 + 4 B 空档（留作对齐）     */ \
    X(FLBUSY,  0x154u, 0x15Cu) /* flash park 握手 busy/ack                 */ \
    X(PARAM,   0x15Cu, 0x188u) /* M7-b 参数通道 seq/ack/err/8×val           */ \
    X(TICKS,   0x188u, 0x194u) /* TICKS 每核 tick 生成器 ctrl/cnt0/cnt1     */ \
    X(TAIL,    0x194u, 0x6000u) /* 未用尾部预留                              */

#define SH_R_ENUM(n, s, e) SH_R_##n##_START = (s), SH_R_##n##_END = (e),
enum { SH_REGION_TABLE(SH_R_ENUM) };

#define SH_R_NONEMPTY(n, s, e) \
    _Static_assert((e) > (s), "SH region " #n " is empty");
SH_REGION_TABLE(SH_R_NONEMPTY)

#define SH_R_ADJ(a, b) \
    _Static_assert(SH_R_##a##_END <= SH_R_##b##_START, \
                   "SH region " #a " overlaps " #b)
SH_R_ADJ(IDENT, CMD);
SH_R_ADJ(CMD, M2);
SH_R_ADJ(M2, SNAP);
SH_R_ADJ(SNAP, RX);
SH_R_ADJ(RX, RES);
SH_R_ADJ(RES, M4);
SH_R_ADJ(M4, M5);
SH_R_ADJ(M5, SCSPRE);
SH_R_ADJ(SCSPRE, SCSPOST);
SH_R_ADJ(SCSPOST, TCB);
SH_R_ADJ(TCB, FLBUSY);
SH_R_ADJ(FLBUSY, PARAM);
SH_R_ADJ(PARAM, TICKS);
SH_R_ADJ(TICKS, TAIL);
_Static_assert(SH_R_IDENT_START == 0x000u, "shared page must start at IDENT");
_Static_assert(SH_R_TAIL_END == 0x6000u, "shared page is 24 KiB (0x6000)");

#endif /* PHM_SHARED_H */
