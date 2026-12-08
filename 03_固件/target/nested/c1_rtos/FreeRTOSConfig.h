#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* Core 1 runs FreeRTOS as a slave: single core, no MPU, no TrustZone. */
#define configNUMBER_OF_CORES 1
#define configUSE_CORE_AFFINITY 0
#define configENABLE_MPU 0
#define configENABLE_TRUSTZONE 0
#define configRUN_FREERTOS_SECURE_ONLY 1
#define configENABLE_FPU 0
#define configENABLE_MVE 0

#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE 0
#define configTICK_RATE_HZ ((TickType_t)1000)
#define configMAX_PRIORITIES 8
#define configMINIMAL_STACK_SIZE ((configSTACK_DEPTH_TYPE)256)
#define configMAX_TASK_NAME_LEN 12
#define configUSE_16_BIT_TICKS 0
#define configIDLE_SHOULD_YIELD 1
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 0
#define configUSE_COUNTING_SEMAPHORES 1
#define configUSE_TASK_NOTIFICATIONS 1
#define configUSE_QUEUE_SETS 0
#define configUSE_TIMERS 1
#define configTIMER_TASK_PRIORITY 4
#define configTIMER_QUEUE_LENGTH 8
#define configTIMER_TASK_STACK_DEPTH 256

#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configSUPPORT_STATIC_ALLOCATION 0
#define configTOTAL_HEAP_SIZE ((size_t)6144)
#define configAPPLICATION_ALLOCATED_HEAP 0
#define configUSE_MALLOC_FAILED_HOOK 1
#define configCHECK_FOR_STACK_OVERFLOW 2

#define configCPU_CLOCK_HZ 150000000
/* 不定义 configSYSTICK_CLOCK_HZ：让端口走处理器时钟（CLKSOURCE=1） */
#define configKERNEL_INTERRUPT_PRIORITY 255
#define configMAX_SYSCALL_INTERRUPT_PRIORITY 16

#define INCLUDE_vTaskDelay 1
#define INCLUDE_vTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_vTaskDelete 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetIdleTaskHandle 1
#define INCLUDE_xTimerPendFunctionCall 1

#define configUSE_IDLE_HOOK 0
#define configUSE_TICK_HOOK 1
extern volatile unsigned int g_sw_count;
extern void * volatile g_cur_tcb;
#define traceTASK_SWITCHED_IN() do { g_sw_count++; g_cur_tcb = (void *)pxCurrentTCB; } while (0)

/* Hook prototypes for malloc-failed and stack-overflow come from the kernel
 * headers (TaskHandle_t); only the assert hook is ours. */
void vAssertCalled(const char *file, int line);

#define configASSERT(x)                        \
    do {                                       \
        if ((x) == 0) {                        \
            vAssertCalled(__FILE__, __LINE__); \
        }                                      \
    } while (0)

#endif /* FREERTOS_CONFIG_H */


