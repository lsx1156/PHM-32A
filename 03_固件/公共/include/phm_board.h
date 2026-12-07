/**
 * @file    phm_board.h
 * @brief   板级接口契约：由平台层（FreeRTOS 或 Zephyr）实现，业务层只调用这些函数。
 *
 * 之所以用函数指针而不是直接包含驱动头文件，是为了让 03_固件\公共 这一层
 * 在 PC 上就能编译与测试；换内核时只重写 platform 目录，业务代码一行不改。
 */
#ifndef PHM_BOARD_H
#define PHM_BOARD_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_config.h"
#include "phm_record.h"

typedef struct {
    /* 事件组：置位表示对应任务有新数据，由中断/定时器触发 */
    void (*event_set)(void *ctx, uint32_t bits);
    void (*event_wait)(void *ctx, uint32_t bits);

    /* 传感器 */
    bool (*vib_read_frame)(void *ctx, float *accel_g, uint32_t n);
    float (*temp_read_c)(void *ctx);

    /* 人机与 IO */
    bool (*keys_scan)(void *ctx, uint16_t *key_mask);
    void (*do_write)(void *ctx, uint16_t do_image);
    uint16_t (*di_read)(void *ctx);

    /* 时间与服务 */
    uint32_t (*now_s)(void *ctx);
    void (*watchdog_feed)(void *ctx);

    /* 报警历史存储 */
    const phm_flash_t *flash;

    void *ctx;
} phm_board_t;

/* 事件位定义 */
#define PHM_EVT_VIB_FRAME   (1u << 0)
#define PHM_EVT_SCAN_TICK   (1u << 1)
#define PHM_EVT_TEMP        (1u << 2)
#define PHM_EVT_KEY         (1u << 3)
#define PHM_EVT_LOG         (1u << 4)

#endif /* PHM_BOARD_H */
