/*
 * PHM-32A core 1 payload (nested kernel M0).
 *
 * Runs from flash at 0x10100000, launched by core 0 through the RP2350
 * bootrom FIFO handshake (vector table / stack pointer / entry point).
 *
 * No libc, no globals: all state lives in the shared page at SHARED_BASE so
 * that core 0 (Zephyr) can observe progress without any synchronisation
 * beyond volatile accesses.
 */
#include <stdint.h>

#define SHARED_BASE 0x20070000u

#define SH_MAGIC    (*(volatile uint32_t *)(SHARED_BASE + 0x00))
#define SH_COUNTER  (*(volatile uint32_t *)(SHARED_BASE + 0x04))
#define SH_HEART    (*(volatile uint32_t *)(SHARED_BASE + 0x08))
#define SH_WHOAMI   (*(volatile uint32_t *)(SHARED_BASE + 0x0C))

#define MAGIC_ALIVE 0xC0DE1234u
#define MAGIC_CORE1 0x00000001u

extern uint32_t __stack_top;

void c1_entry(void)
{
	SH_WHOAMI = MAGIC_CORE1;
	SH_MAGIC = MAGIC_ALIVE;

	for (;;) {
		SH_COUNTER++;
		SH_HEART++;
		for (volatile uint32_t spin = 0; spin < 20000u; spin++) {
			/* burn a little time so the counter is human-readable */
		}
	}
}

void c1_default_handler(void)
{
	for (;;) {
		SH_HEART += 0x1000u;
	}
}

/* Minimal vector table: only reset and the default handler are needed. */
__attribute__((section(".vectors"), used))
static void (*const c1_vectors[16])(void) = {
	(void (*)(void))&__stack_top,   /* initial SP (unused, bootrom passes SP) */
	c1_entry,                       /* reset */
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
};
