#define PHM_CORE1_IMAGE 1
#include "phm_shared.h"
/*
 * PHM-32A core 1 payload (nested kernel M2: verification build).
 *
 * Runs from flash at 0x10100000 with a stack supplied by core 0. Besides the
 * command ring it now measures two things core 0 cannot measure for it:
 *
 *   1. per-iteration cost of the same workload executed from XIP flash and
 *      from SRAM (the ".ramfunc" copy), so the RAM-resident-code mechanism is
 *      proven rather than assumed;
 *   2. the spread of that cost, which is what a PLC scan would inherit.
 *
 * Time base is TIMER0 TIMERAWL (1 MHz, readable from both cores).
 */
#include <stdint.h>

#define SPIN_DEFAULT 20000u

#define TIMERAWL (*(volatile uint32_t *)(0x400B0000u + 0x28u))
#define ITERS 20000u

/* Timestamp reader kept out of line on purpose: inlining lets the compiler
 * move the read across the call and both A/B deltas become meaningless. */
__attribute__((noinline)) static uint32_t now_us(void)
{
	__asm volatile("" ::: "memory");
	return TIMERAWL;
}
#define STACK_FILL 0xA5A5A5A5u
#define STACK_WORDS 1024u

extern uint32_t __stack_top;
extern uint32_t __ramfunc_lma_start;
extern uint32_t __ramfunc_lma_end;
extern uint32_t __ramfunc_vma_start;
extern uint32_t __ramfunc_vma_end;

__attribute__((noinline)) static uint32_t work_flash(uint32_t n)
{
	uint32_t acc = 0u;

	for (uint32_t i = 0; i < n; i++) {
		acc += i ^ (acc >> 3);
		acc = (acc << 1) | (acc >> 31);
	}
	return acc;
}

__attribute__((section(".ramfunc"), noinline))
static uint32_t work_ram(uint32_t n)
{
	uint32_t acc = 0u;

	for (uint32_t i = 0; i < n; i++) {
		acc += i ^ (acc >> 3);
		acc = (acc << 1) | (acc >> 31);
	}
	return acc;
}

static volatile uint32_t g_sink;

static inline void barrier(void)
{
	__asm volatile("dmb sy" ::: "memory");
}

static void copy_ramfunc(void)
{
	volatile uint32_t *dst = &__ramfunc_vma_start;
	const uint32_t *src = &__ramfunc_lma_start;
	uint32_t words = ((uint32_t)(&__ramfunc_vma_end) - (uint32_t)(&__ramfunc_vma_start)) / 4u;

	for (uint32_t i = 0; i < words; i++) {
		dst[i] = src[i];
	}
	barrier();
}

void c1_entry(void)
{
	uint32_t spin = SPIN_DEFAULT;
	uint32_t t0, t1;
	uint32_t hwm = 0u;
	uint32_t paint_words = 0u;
	uint32_t *stack = (uint32_t *)((uint32_t)&__stack_top - STACK_WORDS * 4u);

	SH_WHOAMI = MAGIC_CORE1;
	SH_SPIN = spin;
	SH_APPLIED = 0u;
	SH_V_DONE = 0u;
	SH_MAGIC = MAGIC_ALIVE;

	copy_ramfunc();
	SH_V_RAMCOPY = (uint32_t)(&__ramfunc_vma_start);

	/* Stack high-water mark.
	 * The paint must stop below the current frame: c1_entry has already
	 * pushed {r4-r7,lr} and allocated locals, so painting the whole region
	 * erases its own saved state and every word reads back as fill later.
	 * A 256 byte guard keeps that frame out of the measured band. */
	{
		uint32_t sp_now;
		uint32_t base = (uint32_t)stack;

		__asm volatile("mov %0, sp" : "=r"(sp_now));
		paint_words = (sp_now - 256u - base) / 4u;
		if (paint_words > STACK_WORDS) {
			paint_words = STACK_WORDS;
		}
		for (uint32_t i = 0; i < paint_words; i++) {
			stack[i] = STACK_FILL;
		}
	}

	/* A/B timing: identical workload, one copy in flash, one in SRAM.
	 * The timestamps go through a noinline reader, otherwise the compiler
	 * shuffles the reads past the call and both deltas collapse to ~0. */
	t0 = now_us();
	g_sink = work_flash(ITERS);
	t1 = now_us();
	SH_V_FLASH_US = t1 - t0;

	t0 = now_us();
	g_sink ^= work_ram(ITERS);
	t1 = now_us();
	SH_V_RAM_US = t1 - t0;

	SH_V_ITERS = ITERS + (g_sink & 1u);

	/* scan from the top down: the first word still holding the fill pattern
	 * marks how deep the stack actually went */
	for (uint32_t i = paint_words; i > 0u; i--) {
		if (stack[i - 1u] != STACK_FILL) {
			hwm = (STACK_WORDS - (i - 1u)) * 4u;
			break;
		}
	}
	SH_STACK_HWM = hwm;
	SH_V_DONE = 1u;

	/*
	 * M3: consume the feature snapshot through the seqlock protocol and
	 * report back on the reverse ring. The payload checksum travels with
	 * the item so core 0 can prove the eight words crossed intact.
	 */
	{
		uint32_t last_snap = 0u;
		uint32_t rx_seq = 0u;

		for (;;) {
			uint32_t head = SH_CMD_HEAD;
			uint32_t tail = SH_CMD_TAIL;

			if (head != tail) {
				uint32_t v = SH_CMD_SLOT(tail);

				barrier();
				if (v >= 1000u) {
					spin = v;
					SH_SPIN = v;
				}
				SH_CMD_TAIL = tail + 1u;
				barrier();
				SH_APPLIED++;
			}

			{
				uint32_t s1 = SH_SNAP_SEQ;

				if (((s1 & 1u) == 0u) && (s1 != last_snap)) {
					int32_t sum = 0;
					uint32_t s2;

					barrier();
					for (uint32_t k = 0; k < SH_SNAP_WORDS; k++) {
						sum += SH_SNAP(k);
					}
					barrier();
					s2 = SH_SNAP_SEQ;

					if (s1 == s2) {
						uint32_t rh = SH_RX_HEAD;
						uint32_t rt = SH_RX_TAIL;

						last_snap = s1;
						SH_V_SNAP_SEEN++;
						if ((rh - rt) < SH_RX_DEPTH) {
							SH_RX_SEQ(rh) = s1;
							SH_RX_VAL(rh) = (uint32_t)sum;
							barrier();
							SH_RX_HEAD = rh + 1u;
							SH_V_RX_PUSHED = rx_seq + 1u;
							rx_seq++;
						}
					} else {
						SH_V_SNAP_TORN++;
					}
				}
			}

			for (volatile uint32_t n = 0; n < spin; n++) {
			}
			SH_COUNTER++;
			SH_HEART++;
		}
	}
}

void c1_default_handler(void)
{
	for (;;) {
		SH_HEART += 0x1000u;
	}
}
/*
 * Vector table.
 *
 * Core 0 reads the reset vector straight out of this table (offset 4) rather
 * than hard-coding an address, so the entry follows the image if the linker
 * moves code around. That only works while the table really is the first
 * thing at 0x10100000 -- a refactor once dropped this block and core 0
 * happily jumped into a random "nop; bx lr". Keep it in .vectors, keep it
 * first, and keep the "used" attribute so the linker cannot drop it.
 */
__attribute__((section(".vectors"), used))
void (*const c1_vectors[16])(void) = {
	(void (*)(void))&__stack_top,
	c1_entry,
	c1_default_handler, c1_default_handler, c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler, c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler, c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler
};