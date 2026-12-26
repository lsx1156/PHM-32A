/**
 * @file    phm_alarm.h
 * @brief   三层判据与报警状态机。
 *
 * 状态：NORMAL -> WARNING -> ALARM -> ACK（人工确认后停留在 ACK，直到条件消失）
 * 判据：阈值（速度、加速度、温度）、趋势（温度上升速率）。
 * 防抖：连续 N 帧越限才置位；回差：每个通道各自按“本通道阈值 x HYST”复位
 *       （只有曾越限的通道才套用回差，通道之间互不干扰）。
 * 恢复：WARNING / ALARM / ACK 退出都要连续 N 帧条件消失（进入与退出去抖对称）。
 * 锁存：进入 ALARM 置 latched；只有条件消失去抖通过后才自动清零。
 *       ACK 期间再次触发不重计事件（latched 仍为真）；CMD=2 / 长按静音键可提前清锁存。
 */
#ifndef PHM_ALARM_H
#define PHM_ALARM_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_dsp.h"
#include "phm_config.h"

typedef enum {
    PHM_ST_NORMAL = 0,
    PHM_ST_WARNING,
    PHM_ST_ALARM,
    PHM_ST_ACK
} phm_state_t;

/* 判定码，按位置位，便于写入报警记录与 Modbus */
#define PHM_CODE_VEL_WARN    (1u << 0)
#define PHM_CODE_VEL_ALARM   (1u << 1)
#define PHM_CODE_ACC_WARN    (1u << 2)
#define PHM_CODE_ACC_ALARM   (1u << 3)
#define PHM_CODE_TEMP_WARN   (1u << 4)
#define PHM_CODE_TEMP_ALARM  (1u << 5)
#define PHM_CODE_TREND_WARN  (1u << 6)

typedef struct {
    float vel_warn_mm_s;
    float vel_alarm_mm_s;
    float acc_warn_g;
    float acc_alarm_g;
    float temp_warn_c;
    float temp_alarm_c;
    float trend_warn_c_per_min;
} phm_thresh_t;

typedef struct {
    phm_state_t state;
    uint8_t code;             /* 当前生效的判定码 */
    uint8_t cnt_warn;         /* 预警连续计数 */
    uint8_t cnt_alarm;        /* 报警连续计数 */
    uint8_t cnt_warn_rel;     /* 预警条件连续消失的帧数（恢复去抖） */
    uint8_t cnt_alarm_rel;    /* 报警条件连续消失的帧数（恢复去抖） */
    uint8_t ch_warn;          /* 预警各通道回差状态位：bit0 速度 bit1 加速度 bit2 温度 bit3 趋势 */
    uint8_t ch_alarm;         /* 报警各通道回差状态位：bit0 速度 bit1 加速度 bit2 温度 */
    bool latched;             /* 报警是否已锁存 */
    uint32_t events;          /* 累计报警事件数 */
    float temp_hist[PHM_TREND_WIN];
    uint8_t temp_idx;
    uint8_t temp_cnt;
    phm_thresh_t th;          /* 生效阈值：运行期唯一真源（Modbus 写入后由业务层更新） */
} phm_alarm_t;

/* 用 phm_config.h 的编译期默认值填满阈值表 */
void phm_thresh_defaults(phm_thresh_t *th);

/* 初始化状态机。th==NULL 时取 phm_config.h 的默认阈值。 */
void phm_alarm_init(phm_alarm_t *a, const phm_thresh_t *th);

/**
 * 每帧调用一次。
 * @param feat  振动特征
 * @param temp_c 当前温度（摄氏度）
 * @return 更新后的状态
 */
phm_state_t phm_alarm_update(phm_alarm_t *a, const phm_feat_t *feat, float temp_c);

/* 人工确认：ALARM -> ACK。返回是否接受了确认 */
bool phm_alarm_ack(phm_alarm_t *a);

/* 当前温度趋势（摄氏度/分钟），样本不足时返回 0 */
float phm_alarm_trend(const phm_alarm_t *a);

#endif /* PHM_ALARM_H */
