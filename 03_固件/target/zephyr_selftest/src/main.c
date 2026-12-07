/*
 * PHM-32A Zephyr 最小自检
 *
 * 目的：在 RP2350 上验证 Zephyr 能编译、能启动、能出串口；
 *       本项目最终若选 Zephyr 路线，将以单核运行并在说明书如实说明。
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/version.h>

int main(void)
{
    uint32_t n = 0U;

    printk("\nPHM-32A Zephyr self-test\n");
    printk("zephyr=%s\n", KERNEL_VERSION_STRING);
    printk("board=%s\n", CONFIG_BOARD_TARGET);
    printk("cores=%d\n", CONFIG_MP_MAX_NUM_CPUS);

    while (1) {
        printk("tick=%u uptime=%u ms\n", (unsigned)k_uptime_get_32(), (unsigned)n++);
        k_msleep(500);
    }
    return 0;
}
