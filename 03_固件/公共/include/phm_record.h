/**
 * @file    phm_record.h
 * @brief   报警历史记录：48 字节定长打包 + Flash 扇区环形写入。
 *
 * 记录必须定长、显式字节序，跨版本读取才不会被结构体对齐坑掉；
 * 环形按扇区轮转写，每个扇区写满前先擦下一个扇区，实现磨损均衡。
 */
#ifndef PHM_RECORD_H
#define PHM_RECORD_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_config.h"
#include "phm_alarm.h"

typedef struct {
    uint32_t seq;        /* 记录序号，从 1 递增 */
    uint32_t timestamp;  /* 秒级时间戳 */
    uint16_t vel_x100;   /* 速度有效值 x100，mm/s */
    uint16_t acc_x100;   /* 加速度峰值 x100，g */
    int16_t  temp_x10;   /* 温度 x10，摄氏度 */
    uint16_t dom_hz;     /* 主频 */
    uint16_t kurt_x100;  /* 峭度 x100 */
    uint8_t  state;      /* phm_state_t */
    uint8_t  code;       /* 判定码 */
} phm_record_t;

/* Flash 抽象：由平台层填入具体实现（片上 QSPI Flash 或测试用内存） */
typedef struct {
    bool (*erase)(void *ctx, uint32_t sector_index);
    bool (*write)(void *ctx, uint32_t addr, const void *buf, uint32_t len);
    bool (*read)(void *ctx, uint32_t addr, void *buf, uint32_t len);
    void *ctx;
} phm_flash_t;

typedef struct {
    const phm_flash_t *flash;
    uint32_t base;      /* 记录区起始地址 */
    uint32_t sectors;   /* 扇区数 */
    uint32_t sector;    /* 当前写入扇区 */
    uint32_t slot;      /* 当前扇区内槽位 */
    uint32_t count;     /* 累计写入记录数 */
} phm_log_t;

void phm_record_pack(const phm_record_t *rec, uint8_t out[PHM_RECORD_SIZE]);
bool phm_record_unpack(const uint8_t in[PHM_RECORD_SIZE], phm_record_t *rec);

bool phm_log_init(phm_log_t *log, const phm_flash_t *flash, uint32_t base, uint32_t sectors);
bool phm_log_append(phm_log_t *log, const phm_record_t *rec);
uint32_t phm_log_count(const phm_log_t *log);

/* age=0 表示最新一条；返回 false 表示越界或数据损坏 */
bool phm_log_read(const phm_log_t *log, uint32_t age, phm_record_t *rec);

#endif /* PHM_RECORD_H */
