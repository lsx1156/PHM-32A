/**
 * @file    hello_stdio.c
 * @brief   对照组：不使用任何 RTOS，只验证 USB CDC 打印链路。
 *
 * 若本目标能从串口读到输出，而 phm_smp_selftest 读不到，
 * 则问题在 FreeRTOS 与 pico_stdio_usb 的配合，而不在 SDK 或硬件。
 */
#include <stdio.h>

#include "pico/stdlib.h"

int main(void)
{
    stdio_init_all();
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    sleep_ms(1500);

    uint32_t n = 0;
    for (;;) {
        (void)printf("HELLO %u  t=%u ms\n", (unsigned)n++,
                     (unsigned)to_ms_since_boot(get_absolute_time()));
        sleep_ms(500);
    }
}
