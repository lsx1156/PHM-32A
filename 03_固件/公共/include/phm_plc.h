/**
 * @file    phm_plc.h
 * @brief   软 PLC 扫描：过程映像、联锁逻辑与安全态。
 *
 * 扫描顺序固定为：刷新输入映像 -> 执行逻辑 -> 刷新输出映像 -> 喂狗。
 * 逻辑只读写 Input_Image/Output_Image，不直接碰硬件寄存器，
 * 这与《架构设计规范》3.3 条的过程映像区要求一致。
 */
#ifndef PHM_PLC_H
#define PHM_PLC_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_config.h"
#include "phm_alarm.h"

/* 输出位定义 */
#define PHM_DO_ALARM      (1u << 0)  /* 报警输出，驱动声光 */
#define PHM_DO_WARNING    (1u << 1)  /* 预警输出 */
#define PHM_DO_HEARTBEAT  (1u << 2)  /* 扫描心跳，示波器可测 */
#define PHM_DO_SPARE      (1u << 3)

typedef struct {
    uint16_t di_image;   /* 输入映像，bit0..bit3 对应 DI1..DI4 */
    uint16_t do_image;   /* 输出映像，bit0..bit3 对应 DO1..DO4 */
    uint32_t scan_count;
    uint16_t last_scan_us;
} phm_plc_t;

void phm_plc_init(phm_plc_t *plc);

/* 由 165 链读回的裸值写入输入映像（高有效） */
void phm_plc_set_inputs(phm_plc_t *plc, uint16_t raw_inputs);

uint16_t phm_plc_outputs(const phm_plc_t *plc);

/**
 * 执行一次扫描。
 * @param st      当前报警状态
 * @param do_en   硬件输出使能（595 的 /OE 反相后的逻辑值）
 * @param estop   急停输入（逻辑值）：true = 急停动作（有效），输出全断。
 *                物理来源 DI4（bit3）= ESTOP_N 低有效，见 phm_app.c。
 */
void phm_plc_scan(phm_plc_t *plc, phm_state_t st, bool do_en, bool estop);

#endif /* PHM_PLC_H */
