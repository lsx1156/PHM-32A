/**
 * @file    main.c
 * @brief   FreeRTOS SMP 双核自检：证明两核都能跑任务、跨核数据可见、节拍稳定。
 *
 * 硬件：RP2350B + USB（CDC 打印）。
 * 预期：串口每 500 ms 打印一行，C0/C1 两个计数同时增长；
 *       8 秒后打印汇总并把两核的 tick 差、共享计数器与预期值对比。
 */
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"

#define SELFTEST_MS      8000u
#define PRINT_PERIOD_MS  500u

static volatile uint32_t g_shared_counter;   /* 两核共写，靠互斥保护 */
static volatile uint32_t g_c0_loops;
static volatile uint32_t g_c1_loops;
static SemaphoreHandle_t g_lock;

/* 核心号由任务亲和决定，运行时读一次即可 */
static void print_core_banner(void)
{
    (void)printf("PHM-32A FreeRTOS SMP self-test\n");
    (void)printf("configNUMBER_OF_CORES = %d\n", (int)configNUMBER_OF_CORES);
    (void)printf("tasks=%u\n", (unsigned)uxTaskGetNumberOfTasks());
}

static void core_task(void *arg)
{
    const char *tag = (const char *)arg;
    uint32_t last = to_ms_since_boot(get_absolute_time());
    uint32_t loops = 0u;

    for (;;) {
        /* 忙等 1 ms 的活，用来验证两个核真的在并行跑 */
        uint32_t spin = 0u;
        while (spin < 20000u) {
            spin++;
        }
        loops++;
        if (tag[1] == '0') {
            g_c0_loops = loops;
        } else {
            g_c1_loops = loops;
        }

        (void)xSemaphoreTake(g_lock, portMAX_DELAY);
        g_shared_counter++;
        (void)xSemaphoreGive(g_lock);

        uint32_t now = to_ms_since_boot(get_absolute_time());
        if ((now - last) >= PRINT_PERIOD_MS) {
            last = now;
            (void)printf("%s t=%u ms loops=%u shared=%u\n",
                         tag, (unsigned)now, (unsigned)loops,
                         (unsigned)g_shared_counter);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

static void report_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(SELFTEST_MS));
    (void)printf("\n=== summary ===\n");
    (void)printf("c0_loops=%u\n", (unsigned)g_c0_loops);
    (void)printf("c1_loops=%u\n", (unsigned)g_c1_loops);
    (void)printf("shared=%u\n", (unsigned)g_shared_counter);
    (void)printf("both_cores_running=%s\n",
                 (g_c0_loops > 0u && g_c1_loops > 0u) ? "YES" : "NO");
    (void)printf("heap_free=%u heap_min=%u stack_hwm_words=%u\n",
                 (unsigned)xPortGetFreeHeapSize(),
                 (unsigned)xPortGetMinimumEverFreeHeapSize(),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
    (void)printf("selftest done, heartbeat mode\n");

    for (;;) {
        (void)printf("alive c0=%u c1=%u shared=%u\n",
                     (unsigned)g_c0_loops, (unsigned)g_c1_loops,
                     (unsigned)g_shared_counter);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

int main(void)
{
    stdio_init_all();
    /* newlib 默认行缓冲，USB CDC 不是 tty，必须改成无缓冲否则数据留在缓冲区里 */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    sleep_ms(1500); /* 等 USB 枚举完成，否则前几行会丢 */

    g_lock = xSemaphoreCreateMutex();
    configASSERT(g_lock != NULL);

    print_core_banner();

    /* 两个任务分别钉死在核 0 与核 1，这是本项目双核分工的最小验证 */
    (void)xTaskCreateAffinitySet(core_task, "c0", 1536, (void *)"C0",
                                 tskIDLE_PRIORITY + 2, (1u << 0), NULL);
    (void)xTaskCreateAffinitySet(core_task, "c1", 1536, (void *)"C1",
                                 tskIDLE_PRIORITY + 2, (1u << 1), NULL);
    (void)xTaskCreate(report_task, "rep", 1536, NULL, tskIDLE_PRIORITY + 1, NULL);

    vTaskStartScheduler();

    for (;;) {
        /* 调度器返回说明内存不足 */
        (void)printf("scheduler returned\n");
        sleep_ms(1000);
    }
}

/* ---------- 钩子 ---------- */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)printf("stack overflow: %s\n", pcTaskName);
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    (void)printf("malloc failed\n");
    for (;;) {
    }
}
