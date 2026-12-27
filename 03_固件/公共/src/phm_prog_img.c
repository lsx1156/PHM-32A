/**
 * @file    phm_prog_img.c
 * @brief   PHM-PRG 镜像 / 目录记录的编码、CRC32 与静态校验。
 *
 * 纯函数、无平台依赖；所有多字节字段都按小端显式读写，不依赖结构体布局。
 */
#include "phm_prog_img.h"

#include <string.h>

/* ---------------- 小端读写 ---------------- */

static uint16_t le16_get(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32_get(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void le16_put(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void le32_put(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* ---------------- CRC32 ---------------- */

uint32_t phm_prog_crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint8_t b;

    for (i = 0u; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (b = 0u; b < 8u; b++) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}

/* ---------------- 镜像头 ---------------- */

void phm_prog_header_decode(const uint8_t buf[PHM_PROG_HEADER_SIZE], phm_prog_header_t *hdr)
{
    if ((buf == NULL) || (hdr == NULL)) {
        return;
    }
    hdr->magic     = le32_get(buf + 0u);
    hdr->fmt_ver   = le16_get(buf + 4u);
    hdr->flags     = le16_get(buf + 6u);
    hdr->code_len  = le32_get(buf + 8u);
    hdr->code_crc  = le32_get(buf + 12u);
    hdr->build_id  = le32_get(buf + 16u);
    hdr->prog_ver  = le32_get(buf + 20u);
    hdr->reserved  = le32_get(buf + 24u);
    hdr->hdr_crc   = le32_get(buf + 28u);
}

uint32_t phm_prog_header_crc(const phm_prog_header_t *hdr)
{
    uint8_t tmp[PHM_PROG_HDR_CRC_SPAN];

    if (hdr == NULL) {
        return 0u;
    }
    le32_put(tmp + 0u, hdr->magic);
    le16_put(tmp + 4u, hdr->fmt_ver);
    le16_put(tmp + 6u, hdr->flags);
    le32_put(tmp + 8u, hdr->code_len);
    le32_put(tmp + 12u, hdr->code_crc);
    le32_put(tmp + 16u, hdr->build_id);
    le32_put(tmp + 20u, hdr->prog_ver);
    le32_put(tmp + 24u, hdr->reserved);
    return phm_prog_crc32(tmp, (uint32_t)sizeof(tmp));
}

void phm_prog_header_encode(const phm_prog_header_t *hdr, uint8_t buf[PHM_PROG_HEADER_SIZE])
{
    uint32_t crc;

    if ((hdr == NULL) || (buf == NULL)) {
        return;
    }
    crc = phm_prog_header_crc(hdr);
    (void)memset(buf, 0, PHM_PROG_HEADER_SIZE);
    le32_put(buf + 0u, hdr->magic);
    le16_put(buf + 4u, hdr->fmt_ver);
    le16_put(buf + 6u, hdr->flags);
    le32_put(buf + 8u, hdr->code_len);
    le32_put(buf + 12u, hdr->code_crc);
    le32_put(buf + 16u, hdr->build_id);
    le32_put(buf + 20u, hdr->prog_ver);
    le32_put(buf + 24u, hdr->reserved);
    le32_put(buf + 28u, crc);
}

/* ---------------- 静态校验 ---------------- */

/* 位地址可否作为触点读取 */
static bool bit_readable(uint16_t a)
{
    if (a < 16u) {
        return true;                                    /* X0..X15 */
    }
    if ((a >= PHM_BIT_Y_BASE) && (a < PHM_BIT_Y_BASE + 16u)) {
        return true;                                    /* Y0..Y15 */
    }
    if ((a >= PHM_BIT_M_BASE) && (a < PHM_BIT_M_BASE + 64u)) {
        return true;                                    /* M0..M63 */
    }
    if ((a >= PHM_BIT_S_BASE) && (a < PHM_BIT_S_BASE + 8u)) {
        return true;                                    /* S0..S7 */
    }
    if ((a >= PHM_BIT_T_BASE) && (a < PHM_BIT_T_BASE + 8u)) {
        return true;                                    /* T0..T7（只读触点） */
    }
    if ((a >= PHM_BIT_C_BASE) && (a < PHM_BIT_C_BASE + 8u)) {
        return true;                                    /* C0..C7（只读触点） */
    }
    return false;
}

/* 位地址可否作为 OUT/SET/RST 的写目标：只有 Y3 与 M0..M63 */
static bool bit_writable(uint16_t a)
{
    if (a == PHM_BIT_Y3) {
        return true;
    }
    return (a >= PHM_BIT_M_BASE) && (a < PHM_BIT_M_BASE + 64u);
}

uint32_t phm_prog_check_code(const uint8_t *code, uint32_t code_len)
{
    uint32_t i;
    bool saw_end = false;

    if ((code == NULL) || (code_len == 0u) || (code_len > PHM_PLC_MAX_INST)) {
        return PHM_PROG_ERR_STATIC;
    }

    for (i = 0u; i < code_len; i++) {
        uint32_t w = le32_get(code + i * 4u);
        uint8_t op = PHM_INS_OP(w);
        uint8_t n = PHM_INS_N(w);
        uint16_t a = PHM_INS_A(w);

        switch (op) {
        case PHM_OP_LD:
        case PHM_OP_LDN:
        case PHM_OP_AND:
        case PHM_OP_ANDN:
        case PHM_OP_OR:
        case PHM_OP_ORN:
            /* 位逻辑：中间字节必须为 0，12 位地址须落在可读区 */
            if ((n != 0u) || !bit_readable(a)) {
                return PHM_PROG_ERR_STATIC;
            }
            break;

        case PHM_OP_OUT:
        case PHM_OP_SET:
        case PHM_OP_RST:
            /* 写目标只能是 Y3 或 M0..M63；Y0..Y2、X、S、T、C 一律拒绝 */
            if ((n != 0u) || !bit_writable(a)) {
                return PHM_PROG_ERR_STATIC;
            }
            break;

        case PHM_OP_TON:
        case PHM_OP_CTU:
            /* [23:16]=定时器/计数器序号 n（0..7），[15:0]=预设值 K 任意 */
            if (n >= 8u) {
                return PHM_PROG_ERR_STATIC;
            }
            break;

        case PHM_OP_RST_T:
        case PHM_OP_RST_C:
            /* [23:16]=序号 n（0..7），低 16 位必须为 0 */
            if ((n >= 8u) || (a != 0u)) {
                return PHM_PROG_ERR_STATIC;
            }
            break;

        case PHM_OP_NOP:
            if (w != 0u) {
                return PHM_PROG_ERR_STATIC;
            }
            break;

        case PHM_OP_END:
            /* END 必须是 0x7F000000 且只允许出现在最后一条 */
            if ((w != PHM_INS_END_WORD) || (i + 1u != code_len)) {
                return PHM_PROG_ERR_STATIC;
            }
            saw_end = true;
            break;

        default:
            return PHM_PROG_ERR_STATIC;
        }
    }

    if (!saw_end) {
        return PHM_PROG_ERR_STATIC;
    }
    return PHM_PROG_OK;
}

uint32_t phm_prog_validate(const uint8_t *image, uint32_t len)
{
    phm_prog_header_t h;
    uint32_t code_bytes;

    if (image == NULL) {
        return PHM_PROG_ERR_LENGTH;
    }
    if (len < PHM_PROG_HEADER_SIZE) {
        return PHM_PROG_ERR_LENGTH;
    }

    phm_prog_header_decode(image, &h);

    if (h.magic != PHM_PROG_MAGIC) {
        return PHM_PROG_ERR_FORMAT;
    }
    if (h.fmt_ver != PHM_PROG_FMT_VER) {
        return PHM_PROG_ERR_FORMAT;
    }
    if ((h.flags & (uint16_t)(~PHM_PROG_FLAG_ALL)) != 0u) {
        return PHM_PROG_ERR_FORMAT;
    }
    if (h.reserved != 0u) {
        return PHM_PROG_ERR_FORMAT;
    }
    if ((h.code_len == 0u) || (h.code_len > PHM_PLC_MAX_INST)) {
        return PHM_PROG_ERR_FORMAT;
    }

    code_bytes = h.code_len * 4u;
    if ((len - PHM_PROG_HEADER_SIZE) != code_bytes) {
        return PHM_PROG_ERR_LENGTH;
    }

    if (h.hdr_crc != phm_prog_crc32(image, PHM_PROG_HDR_CRC_SPAN)) {
        return PHM_PROG_ERR_CRC;
    }
    if (h.code_crc != phm_prog_crc32(image + PHM_PROG_HEADER_SIZE, code_bytes)) {
        return PHM_PROG_ERR_CRC;
    }

    return phm_prog_check_code(image + PHM_PROG_HEADER_SIZE, h.code_len);
}

/* ---------------- 目录记录 ---------------- */

void phm_prog_dir_encode(const phm_prog_dir_t *dir, uint8_t buf[PHM_PROG_DIR_SIZE])
{
    uint32_t crc;

    if ((dir == NULL) || (buf == NULL)) {
        return;
    }
    (void)memset(buf, 0, PHM_PROG_DIR_SIZE);
    le32_put(buf + 0u, dir->magic);
    le16_put(buf + 4u, dir->seq);
    buf[6] = dir->active;
    buf[7] = dir->last_good;
    le32_put(buf + 8u, dir->build_id);
    le32_put(buf + 12u, dir->code_crc);
    le32_put(buf + 16u, dir->prog_ver);
    (void)memcpy(buf + 20u, dir->rsv, sizeof(dir->rsv));
    crc = phm_prog_crc32(buf, PHM_PROG_DIR_SIZE - 4u);
    le32_put(buf + 28u, crc);
}

bool phm_prog_dir_decode(const uint8_t buf[PHM_PROG_DIR_SIZE], phm_prog_dir_t *dir)
{
    phm_prog_dir_t d;
    uint32_t crc;

    if ((buf == NULL) || (dir == NULL)) {
        return false;
    }
    d.magic     = le32_get(buf + 0u);
    d.seq       = le16_get(buf + 4u);
    d.active    = buf[6];
    d.last_good = buf[7];
    d.build_id  = le32_get(buf + 8u);
    d.code_crc  = le32_get(buf + 12u);
    d.prog_ver  = le32_get(buf + 16u);
    (void)memcpy(d.rsv, buf + 20u, sizeof(d.rsv));
    d.crc       = le32_get(buf + 28u);

    crc = phm_prog_crc32(buf, PHM_PROG_DIR_SIZE - 4u);

    if ((d.magic != PHM_PROG_DIR_MAGIC) || (d.crc != crc)) {
        return false;
    }
    {
        uint32_t i;
        for (i = 0u; i < sizeof(d.rsv); i++) {
            if (d.rsv[i] != 0u) {
                return false;
            }
        }
    }
    if (!((d.active <= 1u) || (d.active == 0xFFu))) {
        return false;
    }
    if (!((d.last_good <= 1u) || (d.last_good == 0xFFu))) {
        return false;
    }
    *dir = d;
    return true;
}
