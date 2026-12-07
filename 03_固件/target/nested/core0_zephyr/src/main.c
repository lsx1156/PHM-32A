/*
 * PHM-32A nested-kernel M0: Zephyr on core 0, bare payload on core 1.
 *
 * Core 0 brings core 1 out of the bootrom wait loop with the RP2350 FIFO
 * handshake, then watches a shared page that core 1 keeps updating. The
 * handshake is a request/response state machine: every command must be echoed
 * back by core 1 before the next one is sent.
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/version.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

#define SHARED_BASE 0x20070000u
#define SH_MAGIC    (*(volatile unsigned int *)(SHARED_BASE + 0x00))
#define SH_COUNTER  (*(volatile unsigned int *)(SHARED_BASE + 0x04))
#define SH_HEART    (*(volatile unsigned int *)(SHARED_BASE + 0x08))
#define SH_WHOAMI   (*(volatile unsigned int *)(SHARED_BASE + 0x0C))

#define MAGIC_ALIVE 0xC0DE1234u

#define C1_VTOR 0x10100000u
/* Reset vector of core 1: read it from the payload's own vector table so the
 * entry point (and its thumb bit) always matches the linked image.
 */
#define C1_ENTRY (*(volatile unsigned int *)(C1_VTOR + 4))

/* SIO: single-cycle IO block. FIFO_ST/RD/WR live at 0x50/0x54/0x58. */
#define SIO_BASE 0xD0000000u
#define SIO_FIFO_WR (*(volatile unsigned int *)(SIO_BASE + 0x54))
#define SIO_FIFO_RD (*(volatile unsigned int *)(SIO_BASE + 0x58))
#define SIO_FIFO_ST (*(volatile unsigned int *)(SIO_BASE + 0x50))
#define FIFO_ST_RDY (1u << 1)
#define FIFO_ST_VLD (1u << 0)

/* Stack for core 1, allocated in core 0's .bss and passed via the handshake. */
static unsigned int c1_stack[1024] __attribute__((aligned(8)));

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

static void fifo_drain(void)
{
	while (SIO_FIFO_ST & FIFO_ST_VLD) {
		(void)SIO_FIFO_RD;
	}
}

static void fifo_push(unsigned int v)
{
	while (!(SIO_FIFO_ST & FIFO_ST_RDY)) {
	}
	SIO_FIFO_WR = v;
	__asm volatile("sev" ::: "memory");
}

static unsigned int fifo_pop(void)
{
	while (!(SIO_FIFO_ST & FIFO_ST_VLD)) {
		__asm volatile("sev" ::: "memory");
	}
	return SIO_FIFO_RD;
}

static void launch_core1(unsigned int vtor, unsigned int sp, unsigned int entry)
{
	unsigned int cmds[6] = { 0u, 0u, 1u, vtor, sp, entry };
	unsigned int seq = 0u;

	while (seq < 6u) {
		unsigned int cmd = cmds[seq];
		unsigned int rsp;

		if (cmd == 0u) {
			fifo_drain();
			__asm volatile("sev" ::: "memory");
		}
		fifo_push(cmd);
		rsp = fifo_pop();
		seq = (rsp == cmd) ? (seq + 1u) : 0u;
	}
}

int main(void)
{
	bool led_ok = false;
	unsigned int last = 0u;
	unsigned int stable = 0u;
	unsigned int entry;

	if (gpio_is_ready_dt(&led)) {
		led_ok = (gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) == 0);
	}

	SH_MAGIC = 0u;
	SH_COUNTER = 0u;
	SH_HEART = 0u;
	SH_WHOAMI = 0u;

	entry = C1_ENTRY;

	printk("\nPHM-32A nested kernel M0\n");
	printk("zephyr=%s\n", KERNEL_VERSION_STRING);
	printk("board=%s\n", CONFIG_BOARD_TARGET);
	printk("c0_cores=%d led=%d\n", CONFIG_MP_MAX_NUM_CPUS, led_ok ? 1 : 0);

	launch_core1(C1_VTOR, (unsigned int)&c1_stack[1024], entry);
	printk("core1 launched: vtor=0x%08x sp=0x%08x entry=0x%08x\n",
	       C1_VTOR, (unsigned int)&c1_stack[1024], entry);

	for (int i = 0; i < 24; i++) {
		k_msleep(250);
		printk("magic=0x%08x whoami=%u counter=%u heart=%u\n",
		       SH_MAGIC, SH_WHOAMI, SH_COUNTER, SH_HEART);
		if (SH_COUNTER != last) {
			last = SH_COUNTER;
			stable++;
		}
		if (led_ok) {
			gpio_pin_toggle_dt(&led);
		}
	}

	printk("=== m0 summary ===\n");
	printk("alive=%d\n", (SH_MAGIC == MAGIC_ALIVE) ? 1 : 0);
	printk("whoami=%u\n", SH_WHOAMI);
	printk("counter=%u\n", SH_COUNTER);
	printk("progress_samples=%u\n", stable);
	printk("m0 %s\n", (SH_MAGIC == MAGIC_ALIVE && stable > 10u) ? "PASS" : "FAIL");

	for (;;) {
		k_msleep(1000);
	}
	return 0;
}
