/**
 * @file    phm_record.c
 * @brief   48 字节记录打包与 Flash 环形写入实现。
 *
 * 字节布局（小端）：
 *   0  seq u32
 *   4  timestamp u32
 *   8  vel_x100 u16
 *  10  acc_x100 u16
 *  12  temp_x10 i16
 *  14  dom_hz u16
 *  16  kurt_x100 u16
 *  18  state u8
 *  19  code u8
 *  20  reserved[27]      （20..46，由 memset 清零）
 *  47  checksum u8       （REC_OFF_SUM = PHM_RECORD_SIZE - 1）
 */
#include "phm_record.h"

#include <string.h>

#define REC_OFF_SEQ     0u
#define REC_OFF_TS      4u
#define REC_OFF_VEL     8u
#define REC_OFF_ACC     10u
#define REC_OFF_TEMP    12u
#define REC_OFF_DOM     14u
#define REC_OFF_KURT    16u
#define REC_OFF_STATE   18u
#define REC_OFF_CODE    19u
#define REC_OFF_RSV     20u
#define REC_OFF_SUM     (PHM_RECORD_SIZE - 1u)

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* 简单异或累加校验，够抓空片 0xFF 与半写；不做密码学校验 */
static uint8_t rec_sum(const uint8_t *p)
{
    uint8_t s = 0x5Au;
    uint32_t i;

    for (i = 0u; i < REC_OFF_SUM; i++) {
        s = (uint8_t)(s + p[i]);
        s = (uint8_t)((s << 1) | (s >> 7));
    }
    return s;
}

void phm_record_pack(const phm_record_t *rec, uint8_t out[PHM_RECORD_SIZE])
{
    (void)memset(out, 0, PHM_RECORD_SIZE);
    put_u32(&out[REC_OFF_SEQ], rec->seq);
    put_u32(&out[REC_OFF_TS], rec->timestamp);
    put_u16(&out[REC_OFF_VEL], rec->vel_x100);
    put_u16(&out[REC_OFF_ACC], rec->acc_x100);
    put_u16(&out[REC_OFF_TEMP], (uint16_t)rec->temp_x10);
    put_u16(&out[REC_OFF_DOM], rec->dom_hz);
    put_u16(&out[REC_OFF_KURT], rec->kurt_x100);
    out[REC_OFF_STATE] = rec->state;
    out[REC_OFF_CODE] = rec->code;
    out[REC_OFF_SUM] = rec_sum(out);
}

bool phm_record_unpack(const uint8_t in[PHM_RECORD_SIZE], phm_record_t *rec)
{
    if ((in == NULL) || (rec == NULL)) {
        return false;
    }
    if (in[REC_OFF_SUM] != rec_sum(in)) {
        return false;
    }
    rec->seq = get_u32(&in[REC_OFF_SEQ]);
    rec->timestamp = get_u32(&in[REC_OFF_TS]);
    rec->vel_x100 = get_u16(&in[REC_OFF_VEL]);
    rec->acc_x100 = get_u16(&in[REC_OFF_ACC]);
    rec->temp_x10 = (int16_t)get_u16(&in[REC_OFF_TEMP]);
    rec->dom_hz = get_u16(&in[REC_OFF_DOM]);
    rec->kurt_x100 = get_u16(&in[REC_OFF_KURT]);
    rec->state = in[REC_OFF_STATE];
    rec->code = in[REC_OFF_CODE];
    return true;
}

static uint32_t slot_addr(const phm_log_t *log, uint32_t sector, uint32_t slot)
{
    return log->base + (sector * PHM_RECORD_SECTOR) + (slot * PHM_RECORD_SIZE);
}

bool phm_log_init(phm_log_t *log, const phm_flash_t *flash, uint32_t base, uint32_t sectors)
{
    if ((log == NULL) || (flash == NULL) || (sectors == 0u)) {
        return false;
    }
    if ((flash->erase == NULL) || (flash->write == NULL) || (flash->read == NULL)) {
        return false;
    }
    (void)memset(log, 0, sizeof(*log));
    log->flash = flash;
    log->base = base;
    log->sectors = sectors;
    return true;
}

bool phm_log_append(phm_log_t *log, const phm_record_t *rec)
{
    uint8_t buf[PHM_RECORD_SIZE];
    uint32_t addr;

    if ((log == NULL) || (rec == NULL)) {
        return false;
    }
    if (log->count == 0u) {
        /* 上电后的第一次写入：环形区里可能残留上一次运行的数据。NOR 只能
           1->0 地编程，不能直接覆盖已经写过字的扇区，所以先从扇区 0 开头、
           先擦再写（RAM 状态在掉电后归零，不擦就直接写会写坏记录）。 */
        if (!log->flash->erase(log->flash->ctx, 0u)) {
            return false;
        }
        log->sector = 0u;
        log->slot = 0u;
    }
    if (log->slot >= PHM_RECORD_PER_SECTOR) {
        /* 进入新扇区：先擦掉这一格（它装着最老的记录），再写 */
        uint32_t next = (log->sector + 1u) % log->sectors;
        if (!log->flash->erase(log->flash->ctx, next)) {
            return false;
        }
        log->sector = next;
        log->slot = 0u;
    }
    phm_record_pack(rec, buf);
    addr = slot_addr(log, log->sector, log->slot);
    if (!log->flash->write(log->flash->ctx, addr, buf, PHM_RECORD_SIZE)) {
        return false;
    }
    log->slot++;
    log->count++;
    return true;
}

uint32_t phm_log_count(const phm_log_t *log)
{
    return (log == NULL) ? 0u : log->count;
}

bool phm_log_read(const phm_log_t *log, uint32_t age, phm_record_t *rec)
{
    uint32_t remaining;
    uint32_t slot;
    uint32_t sector;
    uint32_t retained;
    uint8_t buf[PHM_RECORD_SIZE];

    if ((log == NULL) || (rec == NULL) || (age >= log->count)) {
        return false;
    }
    /* 环形区实际保留的条数：当前扇区已写的 slot 条，加上此前最多
       sectors-1 个写满的扇区。count 是累计写入数，会超过保留容量；
       只按 age<count 判越界，就会把已被擦除/覆写的物理槽位当成有效记录返回。 */
    retained = ((log->sectors - 1u) * PHM_RECORD_PER_SECTOR) + log->slot;
    if (retained > log->count) {
        retained = log->count;
    }
    if (age >= retained) {
        return false;
    }
    /* 从最新一条往回数 age 条：写入位置之前是 count-1-age 处的记录 */
    remaining = log->count - 1u - age;
    sector = (remaining / PHM_RECORD_PER_SECTOR) % log->sectors;
    slot = remaining % PHM_RECORD_PER_SECTOR;
    if (!log->flash->read(log->flash->ctx, slot_addr(log, sector, slot), buf, PHM_RECORD_SIZE)) {
        return false;
    }
    return phm_record_unpack(buf, rec);
}
