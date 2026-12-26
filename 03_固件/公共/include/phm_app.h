/**
 * @file    phm_app.h
 * @brief   业务编排层：把采集、特征、判据、记录、PLC、Modbus 串成一条闭环。
 *
 * 上层（FreeRTOS 任务或 Zephyr 线程）只按节拍调用 on_* 三个入口，
 * 本层不关心调度器、不阻塞、不做内存分配，所有状态都在 phm_app_t 里。
 */
#ifndef PHM_APP_H
#define PHM_APP_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_alarm.h"
#include "phm_board.h"
#include "phm_config.h"
#include "phm_dsp.h"
#include "phm_modbus.h"
#include "phm_plc.h"
#include "phm_record.h"

typedef struct {
    phm_board_t board;
    phm_alarm_t alarm;
    phm_plc_t plc;
    phm_log_t log;
    phm_mb_t mb;
    phm_feat_t feat;
    float temp_c;
    uint32_t seq;
    uint32_t vib_frames;
    uint32_t dropped_frames;
    uint32_t log_last_scan;      /* 上次写报警记录时的 plc.scan_count（持续期限频用） */
    uint32_t log_last_events;    /* 上次写报警记录时的 alarm.events */
    uint32_t wd_seen_frames;     /* 上次喂狗时的 vib_frames（看门狗要求关键路径在走） */
    uint8_t log_last_state;      /* 上次写报警记录时的 alarm.state */
} phm_app_t;

void phm_app_init(phm_app_t *app, const phm_board_t *board, uint32_t log_base, uint32_t log_sectors);

/* 每得到一帧 512 点加速度调用一次（80 ms 节奏） */
void phm_app_on_vib_frame(phm_app_t *app, const float *accel_g);

/* 每 10 ms 调用一次（PLC 扫描节拍） */
void phm_app_on_scan_tick(phm_app_t *app);

/* 每 100 ms 调用一次（温度 10 Hz 采样 + 滑动平均由平台层完成） */
void phm_app_on_temp(phm_app_t *app, float temp_c);

/* 按键事件：由平台层把 4051 扫描结果整理成"短按/长按"语义后传入 */
void phm_app_on_key(phm_app_t *app, uint8_t key_code, bool long_press);

/* Modbus 处理入口，平台层把收到的帧交进来，返回响应长度 */
uint32_t phm_app_on_modbus(phm_app_t *app, const uint8_t *req, uint32_t len,
                           uint8_t *rsp, uint32_t cap);

/* 把最新测量值同步到 Modbus 寄存器表 */
void phm_app_sync_regs(phm_app_t *app);

#endif /* PHM_APP_H */
