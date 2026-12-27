/**
 * @file    phm_modbus.c
 * @brief   Modbus RTU 从站实现（0x03 / 0x06 / 0x10）。
 */
#include "phm_modbus.h"

#include <string.h>

#define MB_EX_ILLEGAL_FUNCTION  0x01u
#define MB_EX_ILLEGAL_ADDRESS   0x02u
#define MB_EX_ILLEGAL_VALUE     0x03u

void phm_mb_init(phm_mb_t *mb, uint8_t slave_addr)
{
    (void)memset(mb, 0, sizeof(*mb));
    mb->addr = slave_addr;
    mb->reg[PHM_REG_TH_VEL_WARN] = (uint16_t)(PHM_VEL_WARN_MM_S * 100.0f);
    mb->reg[PHM_REG_TH_VEL_ALARM] = (uint16_t)(PHM_VEL_ALARM_MM_S * 100.0f);
    mb->reg[PHM_REG_TH_ACC_WARN] = (uint16_t)(PHM_ACC_WARN_G * 100.0f);
    mb->reg[PHM_REG_TH_ACC_ALARM] = (uint16_t)(PHM_ACC_ALARM_G * 100.0f);
    mb->reg[PHM_REG_TH_TEMP_WARN] = (uint16_t)(PHM_TEMP_WARN_C * 10.0f);
    mb->reg[PHM_REG_TH_TEMP_ALARM] = (uint16_t)(PHM_TEMP_ALARM_C * 10.0f);
    mb->reg[PHM_REG_FW_VER] = 0x0110u; /* V1.1 */
    mb->reg[PHM_REG_SN_LO] = (uint16_t)(PHM_SN & 0xFFFFu);
    mb->reg[PHM_REG_SN_HI] = (uint16_t)((PHM_SN >> 16) & 0xFFFFu);
}

uint16_t phm_mb_crc16(const uint8_t *buf, uint32_t len)
{
    uint16_t crc = 0xFFFFu;
    uint32_t i;
    uint32_t b;

    for (i = 0u; i < len; i++) {
        crc ^= (uint16_t)buf[i];
        for (b = 0u; b < 8u; b++) {
            if ((crc & 1u) != 0u) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001u);
            } else {
                crc = (uint16_t)(crc >> 1);
            }
        }
    }
    return crc;
}

static uint32_t put_exception(uint8_t *rsp, uint32_t cap, uint8_t addr, uint8_t func, uint8_t ex)
{
    uint16_t crc;

    if (cap < 5u) {
        return 0u;
    }
    rsp[0] = addr;
    rsp[1] = (uint8_t)(func | 0x80u);
    rsp[2] = ex;
    crc = phm_mb_crc16(rsp, 3u);
    rsp[3] = (uint8_t)(crc & 0xFFu);
    rsp[4] = (uint8_t)(crc >> 8);
    return 5u;
}

uint32_t phm_mb_exception(uint8_t *rsp, uint32_t rsp_cap, uint8_t addr, uint8_t func, uint8_t ex)
{
    return put_exception(rsp, rsp_cap, addr, func, ex);
}

static uint32_t finish(uint8_t *rsp, uint32_t len)
{
    uint16_t crc = phm_mb_crc16(rsp, len);

    rsp[len] = (uint8_t)(crc & 0xFFu);
    rsp[len + 1u] = (uint8_t)(crc >> 8);
    return len + 2u;
}

uint32_t phm_mb_handle(phm_mb_t *mb, const uint8_t *req, uint32_t req_len,
                       uint8_t *rsp, uint32_t rsp_cap)
{
    uint8_t addr;
    uint8_t func;
    uint16_t crc_rx;
    uint16_t crc_calc;
    uint16_t start;
    uint16_t qty;
    uint32_t i;

    if ((mb == NULL) || (req == NULL) || (rsp == NULL) || (req_len < 4u) || (rsp_cap < 8u)) {
        return 0u;
    }
    addr = req[0];
    func = req[1];
    crc_rx = (uint16_t)((uint16_t)req[req_len - 2u] | ((uint16_t)req[req_len - 1u] << 8));
    crc_calc = phm_mb_crc16(req, req_len - 2u);
    if (crc_rx != crc_calc) {
        return 0u;
    }
    if (addr != mb->addr) {
        return 0u;
    }

    switch (func) {
    case 0x03u:
        if (req_len != 8u) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        start = (uint16_t)(((uint16_t)req[2] << 8) | req[3]);
        qty = (uint16_t)(((uint16_t)req[4] << 8) | req[5]);
        if ((qty == 0u) || (qty > 125u)) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        if (((uint32_t)start + qty) > PHM_MB_REG_COUNT) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_ADDRESS);
        }
        /* 响应长度 = 地址+功能码+字节数 (3) + 2*qty + CRC (2) = 5 + 2*qty。
         * 调用方缓冲不够时不写缓冲区（否则越界），直接不应答。 */
        if (rsp_cap < (5u + ((uint32_t)qty * 2u))) {
            return 0u;
        }
        rsp[0] = addr;
        rsp[1] = func;
        rsp[2] = (uint8_t)(qty * 2u);
        for (i = 0u; i < qty; i++) {
            rsp[3u + (i * 2u)] = (uint8_t)(mb->reg[start + i] >> 8);
            rsp[4u + (i * 2u)] = (uint8_t)(mb->reg[start + i] & 0xFFu);
        }
        return finish(rsp, 3u + (qty * 2u));

    case 0x06u:
        if (req_len != 8u) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        start = (uint16_t)(((uint16_t)req[2] << 8) | req[3]);
        if (start >= PHM_MB_REG_COUNT) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_ADDRESS);
        }
        mb->reg[start] = (uint16_t)(((uint16_t)req[4] << 8) | req[5]);
        (void)memcpy(rsp, req, 6u);
        return finish(rsp, 6u);

    case 0x10u:
        if (req_len < 11u) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        start = (uint16_t)(((uint16_t)req[2] << 8) | req[3]);
        qty = (uint16_t)(((uint16_t)req[4] << 8) | req[5]);
        if ((qty == 0u) || (qty > 123u) || (req[6] != (uint8_t)(qty * 2u))) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        /* 帧长必须与数量一致：地址(1)+功能码(1)+起始(2)+数量(2)+字节数(1)
         * +数据(2*qty)+CRC(2) = 9 + 2*qty。缺这条校验时截短的合法 CRC 帧
         * 会越界读入相邻内存并写进寄存器（可经 0x03 读回）。 */
        if (req_len != (9u + ((uint32_t)qty * 2u))) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_VALUE);
        }
        if (((uint32_t)start + qty) > PHM_MB_REG_COUNT) {
            return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_ADDRESS);
        }
        for (i = 0u; i < qty; i++) {
            mb->reg[start + i] = (uint16_t)(((uint16_t)req[7u + (i * 2u)] << 8) | req[8u + (i * 2u)]);
        }
        rsp[0] = addr;
        rsp[1] = func;
        rsp[2] = req[2];
        rsp[3] = req[3];
        rsp[4] = req[4];
        rsp[5] = req[5];
        return finish(rsp, 6u);

    default:
        return put_exception(rsp, rsp_cap, addr, func, MB_EX_ILLEGAL_FUNCTION);
    }
}
