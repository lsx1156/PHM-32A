/**
 * @file    FreeRTOSConfig.h
 * @brief   RP2350 Armv8-M SMP 端口配置（RP2350_ARM_NTZ，非 TrustZone、无 MPU）。
 *
 * 显式给出 FreeRTOS 11 要求的全部开关，避免 "Missing definition" 编译错误。
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* ---- RP2350_ARM_NTZ 端口强制项（README 明文要求） ---- */
#define configENABLE_MPU                        0
#define configENABLE_TRUSTZONE                  0
#define configRUN_FREERTOS_SECURE_ONLY          1
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    16
#define configENABLE_FPU                        1   /* 本项目有 FFT 与浮点算法 */

/* ---- 调度与节拍 ---- */
#define configCPU_CLOCK_HZ                      150000000
#define configTICK_RATE_HZ                      1000
#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE                 0
#define configMAX_PRIORITIES                    8
#define configMINIMAL_STACK_SIZE                256
#define configMAX_TASK_NAME_LEN                 16
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                 1
#define configUSE_MINI_LIST_ITEM                1

/* ---- 同步原语 ---- */
#define configUSE_TASK_NOTIFICATIONS            1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_QUEUE_SETS                    0
#define configUSE_EVENT_GROUPS                  1
#define configUSE_STREAM_BUFFERS                1
#define configQUEUE_REGISTRY_SIZE               8

/* ---- 内存 ---- */
#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        1
#define configTOTAL_HEAP_SIZE                   (48 * 1024)
#define configAPPLICATION_ALLOCATED_HEAP        0
#define configHEAP_CLEAR_MEMORY_ON_FREE         1
#define configKERNEL_PROVIDED_STATIC_MEMORY     1
#define configUSE_NEWLIB_REENTRANT              0

/* ---- 定时器服务 ---- */
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               (configMAX_PRIORITIES - 1)
#define configTIMER_TASK_STACK_DEPTH            configMINIMAL_STACK_SIZE
#define configTIMER_QUEUE_LENGTH                8

/* ---- 钩子 ---- */
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_MALLOC_FAILED_HOOK            1
#define configUSE_DAEMON_TASK_STARTUP_HOOK      0
#define configUSE_PASSIVE_IDLE_HOOK             0
#define configCHECK_FOR_STACK_OVERFLOW          2

/* ---- 调试与统计 ---- */
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_TRACE_FACILITY                0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0

/* ---- 协程（本工程不用） ---- */
#define configUSE_CO_ROUTINES                   0
#define configMAX_CO_ROUTINE_PRIORITIES         1

/* ---- 类型与兼容 ---- */
#define configSTACK_DEPTH_TYPE                  size_t
#define configMESSAGE_BUFFER_LENGTH_TYPE        size_t
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 0
#define configSTACK_ALLOCATION_FROM_SEPARATE_HEAP 0
#define configENABLE_HEAP_PROTECTOR             0
#define configSTATS_BUFFER_MAX_LENGTH           0xFFFF

/* ---- SMP：两核 + 任务亲和 ---- */
#define configNUMBER_OF_CORES                   2
#define configUSE_CORE_AFFINITY                 1
#define configTASK_DEFAULT_CORE_AFFINITY        tskNO_AFFINITY
#define configTIMER_SERVICE_TASK_CORE_AFFINITY  tskNO_AFFINITY
#define configRUN_MULTIPLE_PRIORITIES           0
#define configUSE_TASK_PREEMPTION_DISABLE       0

/* ---- 可选 API 开关（FreeRTOS 11 默认全 0，必须显式打开） ---- */
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_xTaskGetIdleTaskHandle          1
#define INCLUDE_pcTaskGetName                   1
#define INCLUDE_xTaskResumeFromISR              1
#define INCLUDE_xTimerPendFunctionCall          1
#define INCLUDE_xSemaphoreGetMutexHolder        1
#define INCLUDE_uxTaskGetNumberOfTasks          0

/* 断言里不能调 FreeRTOS API：portmacro.h 会在 task.h 之前展开本宏 */
#define configASSERT(x)                                                        \
    do {                                                                       \
        if (!(x)) {                                                            \
            __asm volatile("cpsid i" ::: "memory");                            \
            for (;;) {                                                         \
            }                                                                  \
        }                                                                      \
    } while (0)

#endif /* FREERTOS_CONFIG_H */
