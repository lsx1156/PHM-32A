/**
 * @file    phm_runner.h
 * @brief   平台层：把 phm_board_t 的节拍事件翻译成 phm_app 的 on_* 调用。
 *
 * 这一层不含任何芯片驱动、不依赖内核，只做三件事：
 *   1. 按时间基线分发：10 ms 扫描节拍、80 ms 振动帧、100 ms 温度、按键长按判定；
 *   2. 统一调用 board.keys_scan / vib_read_frame / temp_read_c，失败时跳过不阻塞；
 *   3. 持有唯一的 phm_app_t 实例（业务状态全在这里，调度器只调 poll）。
 *
 * 目标板上的移植：FreeRTOS 任务或 Zephyr 线程以 1 ms（或更快）节奏调用 phm_runner_poll(now_ms)，
 * Modbus 收到一帧时调用 phm_runner_modbus()。PC 上的测试用假板直接调同一套代码。
 */
#ifndef PHM_RUNNER_H
#define PHM_RUNNER_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_app.h"
#include "phm_board.h"

#define PHM_RUNNER_KEY_LONG_MS   2000u   /* 长按判定阈值 */
#define PHM_RUNNER_KEY_BITS      16u     /* keys_scan 位图宽度 */

typedef struct {
    phm_app_t app;

    /* 三个周期任务的下一拍截止时刻（毫秒） */
    uint32_t next_scan_ms;
    uint32_t next_vib_ms;
    uint32_t next_temp_ms;

    /* 按键：最近一次 keys_scan 的原始位图、按下起始时刻、是否已报长按 */
    uint16_t key_mask;
    uint32_t key_press_ms[PHM_RUNNER_KEY_BITS];
    bool     key_reported[PHM_RUNNER_KEY_BITS];
    bool     key_used;                /* 至少调用过一次 keys_scan */

    /* 计数：可观测性地证明节拍真的跑了 */
    uint32_t scan_ticks;              /* on_scan_tick 实际调用次数 */
    uint32_t vib_calls;               /* 尝试读帧次数 */
    uint32_t vib_frames;              /* 成功读到并送入 on_vib_frame 的帧数 */
    uint32_t temp_calls;
    uint32_t key_events;              /* 报出的长按事件次数 */
} phm_runner_t;

void phm_runner_init(phm_runner_t *r, const phm_board_t *board,
                     uint32_t log_base, uint32_t log_sectors);

/* 以毫秒单调时基推进到 now_ms。可任意频率调用（1 ms 轮询或一次跳若干秒）。 */
void phm_runner_poll(phm_runner_t *r, uint32_t now_ms);

/* Modbus 入口：直接转给 phm_app_on_modbus，返回响应长度。 */
uint32_t phm_runner_modbus(phm_runner_t *r, const uint8_t *req, uint32_t len,
                           uint8_t *rsp, uint32_t cap);

#endif /* PHM_RUNNER_H */
