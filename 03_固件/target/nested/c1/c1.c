/*
 * PHM-32A core 1 payload (nested kernel M1).
 *
 * Launched by core 0 through the RP2350 bootrom FIFO handshake. Runs from
 * flash at 0x10100000 with a stack supplied by core 0.
 *
 * M1 adds the outbound half of the IPC: a single-producer / single-consumer
 * command ring in the shared page. Core 0 publishes a loop-load coefficient,
 * core 1 picks it up and changes how long it burns per iteration, so core 0
 * can prove the command took effect by watching the counter rate.
 */
#include <stdint.h>

#define SHARED_BASE 0x20070000u

#define SH_MAGIC    (*(volatile uint32_t *)(SHARED_BASE + 0x00))
#define SH_COUNTER  (*(volatile uint32_t *)(SHARED_BASE + 0x04))
#define SH_HEART    (*(volatile uint32_t *)(SHARED_BASE + 0x08))
#define SH_WHOAMI   (*(volatile uint32_t *)(SHARED_BASE + 0x0C))
#define SH_CMD_HEAD (*(volatile uint32_t *)(SHARED_BASE + 0x10))
#define SH_CMD_TAIL (*(volatile uint32_t *)(SHARED_BASE + 0x14))
#define SH_CMD_SLOT(i) (*(volatile uint32_t *)(SHARED_BASE + 0x18 + ((i) & 3u) * 4u))
#define SH_SPIN     (*(volatile uint32_t *)(SHARED_BASE + 0x28))
#define SH_APPLIED  (*(volatile uint32_t *)(SHARED_BASE + 0x2C))

#define MAGIC_ALIVE 0xC0DE1234u
#define MAGIC_CORE1 0x00000001u
#define SPIN_DEFAULT 20000u

static inline void barrier(void)
{
	__asm volatile("dmb sy" ::: "memory");
}

extern uint32_t __stack_top;

void c1_entry(void)
{
	uint32_t spin = SPIN_DEFAULT;

	SH_WHOAMI = MAGIC_CORE1;
	SH_SPIN = spin;
	SH_APPLIED = 0u;
	SH_MAGIC = MAGIC_ALIVE;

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

		for (volatile uint32_t n = 0; n < spin; n++) {
			/* load coefficient controls how fast the counter advances */
		}
		SH_COUNTER++;
		SH_HEART++;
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
	(void (*)(void))&__stack_top,
	c1_entry,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
	c1_default_handler, c1_default_handler,
};
