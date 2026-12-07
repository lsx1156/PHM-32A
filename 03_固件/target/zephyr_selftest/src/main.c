/*
 * PHM-32A Zephyr kernel self-test.
 *
 * Purpose: prove that Zephyr 4.1 can be built, booted and logged on RP2350.
 * Evidence to capture: kernel version, board target, number of CPUs in the
 * build (expected 1 - Zephyr does not run code on the second core yet),
 * plus a visible LED heartbeat so the board can be identified even when the
 * USB console is unavailable.
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/version.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

int main(void)
{
	uint32_t n = 0U;
	bool led_ok = false;

	if (gpio_is_ready_dt(&led)) {
		led_ok = (gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) == 0);
	}

	printk("\nPHM-32A Zephyr self-test\n");
	printk("zephyr=%s\n", KERNEL_VERSION_STRING);
	printk("board=%s\n", CONFIG_BOARD_TARGET);
	printk("cores=%d\n", CONFIG_MP_MAX_NUM_CPUS);
	printk("led=%d\n", led_ok ? 1 : 0);

	while (1) {
		printk("uptime=%u ms loop=%u\n", (unsigned int)k_uptime_get_32(),
		       (unsigned int)n++);
		if (led_ok) {
			gpio_pin_toggle_dt(&led);
		}
		k_msleep(500);
	}

	return 0;
}

