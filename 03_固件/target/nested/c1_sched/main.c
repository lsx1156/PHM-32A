#define PHM_CORE1_IMAGE 1
#include "phm_shared.h"
/*
 * PHM-32A core 1 micro-scheduler (nested kernel, C' variant).
 *
 * Why this file exists: the FreeRTOS port needed a Pico SDK start-up
 * environment that a second core cannot have, and two attempts died in the
 * timer task with an illegal EXC_RETURN. Instead of fighting an unknown
 * port, core 1 runs a small time-triggered scheduler we own end to end:
 *
 *   SysTick (1 kHz) sets a flag, the dispatcher runs whatever is due,
 *   idle drops into WFI. No heap, no malloc, no blocking call.
 *
 * Three periodic tasks cover what the interaction domain needs before the
 * real ring traffic arrives: keep the shared counters alive, serve the
 * command ring, publish scheduler jitter so core 0 can read it.
 */
#include <stdint.h>

#define TIMERAWL (*(volatile uint32_t *)(0x400B0000u + 0x28u))
#define SYST_CSR (*(volatile uint32_t *)0xE000E010u)
#define SYST_RVR (*(volatile uint32_t *)0xE000E014u)
#define SYST_CVR (*(volatile uint32_t *)0xE000E018u)
#define SYSTICK_HZ 1000u
#define CPU_HZ 150000000u

#define STAGE_RESET 1u
#define STAGE_RUNNING 5u
#define STAGE_FAULT 0xEEu

extern uint32_t __stack_top;
extern uint32_t __bss_start;
extern uint32_t __bss_end;
extern void (*const c1_vectors[16])(void);

static volatile uint32_t g_ms;      /* SysTick count, milliseconds   */
static volatile uint32_t g_pending; /* a tick is waiting to be served */
static volatile uint32_t g_sp_min;  /* deepest stack word seen        */

__attribute__((noinline)) static uint32_t now_us(void)
{
	__asm volatile("" ::: "memory");
	return TIMERAWL;
}

static inline void barrier(void)
{
	__asm volatile("dmb sy" ::: "memory");
}

/* ---- command ring + feature snapshot, same protocol as M3 ---------- */
static uint32_t g_spin = 20000u;
static uint32_t g_last_snap;
static uint32_t g_rx_seq;

static void serve_ring(void)
{
	for (;;) {
		uint32_t head = SH_CMD_HEAD;
		uint32_t tail = SH_CMD_TAIL;
		uint32_t v;

		if (head == tail) {
			break;
		}
		v = SH_CMD_SLOT(tail);
		barrier();
		if (v >= 1000u) {
			g_spin = v;
			SH_SPIN = v;
		}
		SH_CMD_TAIL = tail + 1u;
		barrier();
		SH_APPLIED++;
	}
}

static void publish_snapshot(void)
{
	uint32_t s1 = SH_SNAP_SEQ;

	if (((s1 & 1u) != 0u) || (s1 == g_last_snap)) {
		return;
	}
	barrier();
	{
		int32_t sum = 0;
		uint32_t s2;

		for (uint32_t k = 0; k < SH_SNAP_WORDS; k++) {
			sum += SH_SNAP(k);
		}
		barrier();
		s2 = SH_SNAP_SEQ;
		if (s1 != s2) {
			SH_V_SNAP_TORN++;
			return;
		}
		g_last_snap = s1;
		SH_V_SNAP_SEEN++;
		{
			uint32_t rh = SH_RX_HEAD;
			uint32_t rt = SH_RX_TAIL;

			if ((rh - rt) >= SH_RX_DEPTH) {
				return;
			}
			SH_RX_SEQ(rh) = s1;
			SH_RX_VAL(rh) = (uint32_t)sum;
			barrier();
			SH_RX_HEAD = rh + 1u;
			g_rx_seq++;
			SH_V_RX_PUSHED = g_rx_seq;
		}
	}
}

/* ---- tasks --------------------------------------------------------- */
static uint32_t g_prev_us;
static uint32_t g_jit_min = 0xFFFFFFFFu;
static uint32_t g_jit_max;

static void task_10ms(void)
{
	uint32_t t = now_us();
	uint32_t d = t - g_prev_us;

	g_prev_us = t;
	if (d < g_jit_min) {
		g_jit_min = d;
	}
	if (d > g_jit_max) {
		g_jit_max = d;
	}
	serve_ring();
	publish_snapshot();
	SH_COUNTER++;
	SH_HEART++;
}

static void task_100ms(void)
{
	SH_V_APP_TICKS = g_ms;
	SH_V_APP_SEQ++;
	SH_SCHED_MIN = g_jit_min;
	SH_SCHED_MAX = g_jit_max;
	SH_SCHED_LAST = now_us();
	SH_STACK_MIN = g_sp_min;
	SH_TASK_RUNS = SH_COUNTER;
}

struct task {
	uint32_t period;
	uint32_t next;
	void (*fn)(void);
};

static struct task g_tasks[2];

static void dispatch(void)
{
	for (uint32_t i = 0; i < 2u; i++) {
		if ((int32_t)(g_ms - g_tasks[i].next) >= 0) {
			uint32_t late = g_ms - g_tasks[i].next;
			g_tasks[i].next += g_tasks[i].period;
			/* 长阻塞（>2 s）后不连拍追补：重对齐到下一拍，避免积压任务突发执行 */
			if (late > 2000u) {
				g_tasks[i].next = g_ms + g_tasks[i].period;
			}
			g_tasks[i].fn();
		}
	}
}

void c1_entry(void)
{
	uint32_t *p = &__bss_start;

	while (p < &__bss_end) {
		*p++ = 0u;
	}

	SH_V_STAGE = STAGE_RESET;
	SH_WHOAMI = MAGIC_CORE1;
	SH_MAGIC = MAGIC_ALIVE;
	SH_SPIN = g_spin;
	SH_APPLIED = 0u;
	SH_V_DONE = 0u;

	/* FPU: the interrupt frame may save S0-S15, so CP10/CP11 must be on */
	*(volatile uint32_t *)0xE000ED88u |= (0xFu << 20);
	__asm volatile("dsb\n\tisb" ::: "memory");

	/* own vector table, own SysTick */
	*(volatile uint32_t *)0xE000ED08u = (uint32_t)c1_vectors;
	SYST_RVR = (CPU_HZ / SYSTICK_HZ) - 1u;
	SYST_CVR = 0u;
	SYST_CSR = 7u; /* enable | tickint | core clock */

	g_tasks[0].period = 10u;
	g_tasks[0].next = 10u;
	g_tasks[0].fn = task_10ms;
	g_tasks[1].period = 100u;
	g_tasks[1].next = 100u;
	g_tasks[1].fn = task_100ms;

	g_prev_us = now_us();
	g_sp_min = 0xFFFFFFFFu;

	SH_V_WHOAMI_APP = 0x53434844u; /* "SCHD" */
	SH_V_STAGE = STAGE_RUNNING;
	SH_V_DONE = 1u;

	for (;;) {
		if (g_pending != 0u) {
			g_pending = 0u;
			dispatch();
		}
		__asm volatile("wfi");
	}
}

/* ---- interrupt handlers -------------------------------------------- */
void c1_systick(void)
{
	uint32_t sp;

	__asm volatile("mov %0, sp" : "=r"(sp));
	if (sp < g_sp_min) {
		g_sp_min = sp;
	}
	g_ms++;
	g_pending = 1u;
}

void c1_fault(void)
{
	SH_V_CFSR = *(volatile uint32_t *)0xE000ED28u;
	SH_V_HFSR = *(volatile uint32_t *)0xE000ED2Cu;
	SH_V_EXC_RET = 0xDEADBEEFu;
	SH_V_STAGE = STAGE_FAULT;
	SH_V_DONE = 1u;
	for (;;) {
	}
}

void c1_default_handler(void)
{
	for (;;) {
		SH_HEART += 0x1000u;
	}
}

/*
 * Vector table. Core 0 reads the reset vector out of offset 4, so this block
 * must stay first in the image and keep the "used" attribute.
 */
__attribute__((section(".vectors"), used))
void (*const c1_vectors[16])(void) = {
	(void (*)(void))&__stack_top,
	c1_entry,
	c1_default_handler, c1_default_handler, c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler, c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler, c1_fault, c1_default_handler,
	c1_default_handler, c1_systick
};
