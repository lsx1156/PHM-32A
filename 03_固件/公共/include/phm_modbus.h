/**
 * @file    phm_modbus.h
 * @brief   Modbus RTU 从站：寄存器映射与请求处理。
 *
 * 只实现工程需要的三个功能码：0x03 读保持寄存器、0x06 写单个、0x10 写多个。
 * 异常码按规范返回 01（非法功能）、02（非法地址）、03（非法数据）。
 * 本模块不做串口与定时器，收发由平台层负责，便于在 PC 上做单元测试。
 */
#ifndef PHM_MODBUS_H
#define PHM_MODBUS_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_config.h"

#define PHM_MB_REG_COUNT   32u

/* 保持寄存器地址表，Modbus 侧只暴露这些语义 */
enum {
    PHM_REG_STATE = 0,      /* 只读：0 NORMAL 1 WARNING 2 ALARM 3 ACK */
    PHM_REG_CODE = 1,       /* 只读：判定码位图 */
    PHM_REG_VEL = 2,        /* 只读：速度有效值 x100 mm/s */
    PHM_REG_ACC = 3,        /* 只读：加速度峰值 x100 g */
    PHM_REG_TEMP = 4,       /* 只读：温度 x10 摄氏度（有符号，按补码读） */
    PHM_REG_DOM_HZ = 5,     /* 只读：主频 Hz */
    PHM_REG_KURT = 6,       /* 只读：峭度 x100 */
    PHM_REG_LOG_CNT = 7,    /* 只读：历史记录条数低 16 位 */
    PHM_REG_DI = 8,         /* 只读：数字输入映像 */
    PHM_REG_DO = 9,         /* 只读：数字输出映像 */
    PHM_REG_TH_VEL_WARN = 10,   /* 读写：速度预警阈值 x100 */
    PHM_REG_TH_VEL_ALARM = 11,  /* 读写：速度报警阈值 x100 */
    PHM_REG_TH_ACC_WARN = 12,   /* 读写：加速度预警阈值 x100 */
    PHM_REG_TH_ACC_ALARM = 13,  /* 读写：加速度报警阈值 x100 */
    PHM_REG_TH_TEMP_WARN = 14,  /* 读写：温度预警阈值 x10 */
    PHM_REG_TH_TEMP_ALARM = 15, /* 读写：温度报警阈值 x10 */
    PHM_REG_CMD = 16,           /* 写：1 表示报警确认，2 表示清除报警锁存 */
    PHM_REG_SCAN_US = 17,       /* 只读：上次扫描耗时，微秒 */
    PHM_REG_FW_VER = 18,        /* 只读：固件版本，高字节主版本 */
    PHM_REG_SN_LO = 19,         /* 只读：序列号低 16 位 */
    PHM_REG_SN_HI = 20          /* 只读：序列号高 16 位 */
};

typedef struct {
    uint16_t reg[PHM_MB_REG_COUNT];
    uint8_t addr;               /* 从站地址 */
} phm_mb_t;

void phm_mb_init(phm_mb_t *mb, uint8_t slave_addr);

/* Modbus RTU 的 CRC16（多项式 0xA001，初值 0xFFFF） */
uint16_t phm_mb_crc16(const uint8_t *buf, uint32_t len);

/**
 * 处理一帧请求。
 * @return 响应长度（字节）；返回 0 表示不应答（地址不匹配或帧非法）
 */
uint32_t phm_mb_handle(phm_mb_t *mb, const uint8_t *req, uint32_t req_len,
                       uint8_t *rsp, uint32_t rsp_cap);

/**
 * 由业务层在拒绝一次已写入的非法寄存器值后调用：生成 Modbus 异常响应。
 * （issue #2 N10：阈值表跨寄存器约束只有业务层知道，故异常响应由其补发）
 */
uint32_t phm_mb_exception(uint8_t *rsp, uint32_t rsp_cap, uint8_t addr, uint8_t func, uint8_t ex);

#endif /* PHM_MODBUS_H */
