/*
 * PHM-32A nested-kernel M1: Zephyr on core 0, bare payload on core 1,
 * one command ring in each direction.
 *
 * Milestone M1 proves the control path: core 0 publishes a loop-load
 * coefficient through the request ring, core 1 applies it, and core 0 sees the
 * effect as a change in the rate at which core 1's counter advances.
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
#define SH_CMD_HEAD (*(volatile unsigned int *)(SHARED_BASE + 0x10))
#define SH_CMD_TAIL (*(volatile unsigned int *)(SHARED_BASE + 0x14))
#define SH_CMD_SLOT(i) (*(volatile unsigned int *)(SHARED_BASE + 0x18 + (((i) & 3u) * 4u)))
#define SH_SPIN     (*(volatile unsigned int *)(SHARED_BASE + 0x28))
#define SH_APPLIED  (*(volatile unsigned int *)(SHARED_BASE + 0x2C))

#define MAGIC_ALIVE 0xC0DE1234u

#define C1_VTOR 0x10100000u
#define C1_ENTRY (*(volatile unsigned int *)(C1_VTOR + 4))

#define SIO_BASE 0xD0000000u
#define SIO_FIFO_WR (*(volatile unsigned int *)(SIO_BASE + 0x54))
#define SIO_FIFO_RD (*(volatile unsigned int *)(SIO_BASE + 0x58))
#define SIO_FIFO_ST (*(volatile unsigned int *)(SIO_BASE + 0x50))
#define FIFO_ST_RDY (1u << 1)
#define FIFO_ST_VLD (1u << 0)

static unsigned int c1_stack[1024] __attribute__((aligned(8)));

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

static inline void barrier(void)
{
	__asm volatile("dmb sy" ::: "memory");
}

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

/* Publish one command word into the request ring (core 0 is the producer). */
static bool send_cmd(unsigned int v)
{
	unsigned int head = SH_CMD_HEAD;
	unsigned int tail = SH_CMD_TAIL;

	if ((head - tail) >= 4u) {
		return false;
	}
	SH_CMD_SLOT(head) = v;
	barrier();
	SH_CMD_HEAD = head + 1u;
	barrier();
	return true;
}

int main(void)
{
	bool led_ok = false;
	unsigned int last = 0u;
	unsigned int stable = 0u;
	unsigned int entry;
	unsigned int rate = 0u;
	unsigned int rate_fast = 0u;
	unsigned int rate_slow = 0u;

	if (gpio_is_ready_dt(&led)) {
		led_ok = (gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) == 0);
	}

	SH_MAGIC = 0u;
	SH_COUNTER = 0u;
	SH_HEART = 0u;
	SH_WHOAMI = 0u;
	SH_CMD_HEAD = 0u;
	SH_CMD_TAIL = 0u;
	SH_SPIN = 0u;
	SH_APPLIED = 0u;

	entry = C1_ENTRY;

	printk("\nPHM-32A nested kernel M1\n");
	printk("zephyr=%s\n", KERNEL_VERSION_STRING);
	printk("board=%s\n", CONFIG_BOARD_TARGET);
	printk("c0_cores=%d led=%d\n", CONFIG_MP_MAX_NUM_CPUS, led_ok ? 1 : 0);

	launch_core1(C1_VTOR, (unsigned int)&c1_stack[1024], entry);
	printk("core1 launched: vtor=0x%08x sp=0x%08x entry=0x%08x\n",
	       C1_VTOR, (unsigned int)&c1_stack[1024], entry);

	for (int i = 0; i < 32; i++) {
		unsigned int now;

		k_msleep(250);
		now = SH_COUNTER;
		rate = (now - last) * 4u;   /* samples per second */
		last = now;

		if (SH_COUNTER != 0u) {
			stable++;
		}
		printk("magic=0x%08x whoami=%u counter=%u rate=%u/s spin=%u applied=%u\n",
		       SH_MAGIC, SH_WHOAMI, now, rate, SH_SPIN, SH_APPLIED);

		/* t = 2 s: slow core 1 down; t = 5 s: speed it back up */
		if (i == 7) {
			rate_fast = rate;
			printk("cmd -> spin 200000\n");
			(void)send_cmd(200000u);
		}
		if (i == 20) {
			rate_slow = rate;
			printk("cmd -> spin 20000\n");
			(void)send_cmd(20000u);
		}
		if (led_ok) {
			gpio_pin_toggle_dt(&led);
		}
	}

	printk("=== m1 summary ===\n");
	printk("alive=%d\n", (SH_MAGIC == MAGIC_ALIVE) ? 1 : 0);
	printk("whoami=%u\n", SH_WHOAMI);
	printk("applied=%u\n", SH_APPLIED);
	printk("rate_fast=%u/s\n", rate_fast);
	printk("rate_slow=%u/s\n", rate_slow);
	printk("usable=%d\n", (SH_MAGIC == MAGIC_ALIVE && SH_APPLIED >= 2u &&
			       rate_fast > (rate_slow * 2u)) ? 1 : 0);
	printk("m1 %s\n", (SH_MAGIC == MAGIC_ALIVE && SH_APPLIED >= 2u &&
			   rate_fast > (rate_slow * 2u)) ? "PASS" : "FAIL");

	for (;;) {
		k_msleep(1000);
	}
	return 0;
}
