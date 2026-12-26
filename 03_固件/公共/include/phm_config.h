/**
 * @file    phm_config.h
 * @brief   全局配置常量与阈值定义。
 *
 * 本文件是固件与硬件之间的"数字契约"：所有上限、阈值、周期集中在此，
 * 修改任何一个都必须同步《架构设计规范》与《分板与板间接口定义》。
 *
 * 采样与帧结构依据任务书指标 3/5/6，数值调整见说明书表 1-2。
 */
#ifndef PHM_CONFIG_H
#define PHM_CONFIG_H

/* ---------- 振动通道 ---------- */
#define PHM_VIB_FS_HZ            3200u   /* 采样率 3.2 kS/s（指标 5，已按 ADXL345 ODR 上限调整） */
#define PHM_VIB_FRAME_LEN        512u    /* 每帧点数（指标 5） */
#define PHM_VIB_HOP_LEN          256u    /* 50% 重叠 */
#define PHM_VIB_ANALOG_BW_HZ     1600u   /* 分析带宽 0-1.6 kHz（指标 3） */
#define PHM_VIB_G_TO_MPS2        9.80665f
#define PHM_VIB_FRAME_PERIOD_MS  ((PHM_VIB_HOP_LEN * 1000u) / PHM_VIB_FS_HZ)  /* 80 ms */

/* ---------- 温度通道 ---------- */
#define PHM_TEMP_FS_HZ           10u     /* 指标 6：1-10 Hz */
#define PHM_TEMP_MA_WIN          8u      /* 滑动平均窗口 */

/* ---------- PLC 扫描 ---------- */
#define PHM_SCAN_PERIOD_MS       10u     /* 指标 7 */
#define PHM_SCAN_BUDGET_MS       4u      /* 扫描自身预算，见规范表 3-2 */
#define PHM_DI_COUNT             4u
#define PHM_DO_COUNT             4u
#define PHM_DI_CHAIN_MAX         8u      /* 74HC165 一片的容量 */
#define PHM_DO_CHAIN_MAX         8u      /* 74HC595 一片的容量 */

/* ---------- 报警判据 ---------- */
#define PHM_ALARM_DEBOUNCE_N     3u      /* 连续 N 帧越限才置位（指标 8：<=1 s，80 ms x 3 = 240 ms） */
#define PHM_ALARM_HYST           0.90f   /* 回差：低于阈值的 90% 才允许复位 */

/* 阈值来自 ISO 20816-3 的 1 类机器 A/B 区边界，现场可经 Modbus 改写 */
#define PHM_VEL_WARN_MM_S        1.40f   /* 振动烈度（速度有效值）预警 */
#define PHM_VEL_ALARM_MM_S       2.80f   /* 振动烈度报警 */
#define PHM_ACC_WARN_G           0.50f   /* 加速度峰值预警 */
#define PHM_ACC_ALARM_G          1.00f   /* 加速度峰值报警 */
#define PHM_TEMP_WARN_C          70.0f   /* 温度预警 */
#define PHM_TEMP_ALARM_C         85.0f   /* 温度报警 */
#define PHM_TREND_WARN_C_PER_MIN 0.50f   /* 温度上升速率预警（趋势判据） */
#define PHM_TREND_WIN            30u     /* 趋势窗口点数（10 Hz 下 3 s 起步） */

/* ---------- 报警历史 ---------- */
#define PHM_RECORD_SIZE          48u     /* 单条记录字节数，见《架构设计规范》表 8 */
#define PHM_RECORD_SECTOR        4096u   /* Flash 扇区大小 */
#define PHM_RECORD_PER_SECTOR    (PHM_RECORD_SECTOR / PHM_RECORD_SIZE)
#define PHM_RECORD_TARGET        10000u  /* 指标 12：>=10000 条 */

/* ---------- Modbus ---------- */
#define PHM_MB_SLAVE_ADDR        1u
#define PHM_MB_MAX_ADU           256u
#define PHM_MB_BAUD              115200u
/* 设备序列号（Modbus 19/20 寄存器读它）。默认值仅作占位编号，
 * 量产时以出厂序列（见《架构设计规范》PHM32A-YYMMDD-NNN）替换。 */
#define PHM_SN                   0x50483241u   /* ASCII "PH2A" */

/* ---------- 编译期自检 ---------- */
#if (PHM_VIB_FRAME_LEN & (PHM_VIB_FRAME_LEN - 1u)) != 0u
#error "PHM_VIB_FRAME_LEN 必须是 2 的幂，供基 2 FFT 使用"
#endif
#if (PHM_VIB_HOP_LEN & (PHM_VIB_HOP_LEN - 1u)) != 0u
#error "PHM_VIB_HOP_LEN 必须是 2 的幂"
#endif

#endif /* PHM_CONFIG_H */
