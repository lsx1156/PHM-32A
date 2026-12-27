/**
 * @file    phm_prog_img.h
 * @brief   PHM-PRG 程序镜像与目录记录的纯数据层（无平台依赖，主机可测）。
 *
 * 依据《PHM-32A_PLC程序在线下载_设计方案 V1.1》§3、§4：
 *   镜像 = 32 字节头 + code_len 条 32 位定长指令（每条小端）。
 *   指令字 = [31:24] opcode | [23:16] 定时器/计数器序号 n | [15:0] 位地址或预设值 a。
 *
 * 校验分三层，返回码与方案 §5.6 的 DL_ERR 同号，可直接写入下载状态机的错误码：
 *   4 = 格式错（magic / fmt_ver / code_len / flags / reserved）
 *   5 = 静态校验错（opcode / 操作数 / 写目标 / END 位置）
 *   6 = CRC 错（头 CRC 或代码 CRC）
 *   7 = 字节长度不符（不足或超长）
 *
 * 本文件只做纯校验，不访问 Flash、不依赖 HAL。
 */
#ifndef PHM_PROG_IMG_H
#define PHM_PROG_IMG_H

#include <stdint.h>
#include <stdbool.h>

/* ---------- 镜像头 ---------- */
#define PHM_PROG_MAGIC           0x504D4850u   /* "PHMP"（小端字节 P H M P） */
#define PHM_PROG_DIR_MAGIC       0x49444850u   /* "PHDI"（小端字节 P H D I） */
#define PHM_PROG_FMT_VER         0x0100u       /* PHM-IL v1.0 */
#define PHM_PROG_FLAG_STOP_ONLY  0x0001u       /* bit0：仅允许 STOP 下载（一期置 1） */
#define PHM_PROG_FLAG_ALL        0x0001u       /* 合法位掩码；其余位必须为 0 */
#define PHM_PROG_HEADER_SIZE     32u
#define PHM_PROG_HDR_CRC_SPAN    28u           /* hdr_crc 覆盖头的前 28 字节 */
#define PHM_PROG_DIR_SIZE        32u

/* PHM-IL v1.0 指令上限与镜像最大字节数 */
#define PHM_PLC_MAX_INST         1024u
#define PHM_PROG_MAX_IMAGE       (PHM_PROG_HEADER_SIZE + PHM_PLC_MAX_INST * 4u)

/* ---------- 校验返回码（= DL_ERR） ---------- */
#define PHM_PROG_OK              0u
#define PHM_PROG_ERR_FORMAT      4u
#define PHM_PROG_ERR_STATIC      5u
#define PHM_PROG_ERR_CRC         6u
#define PHM_PROG_ERR_LENGTH      7u

/* ---------- 指令字布局 ---------- */
#define PHM_INS_MAKE(op, n, a)   (((uint32_t)(op) << 24) | ((uint32_t)(n) << 16) | (uint32_t)(a))
#define PHM_INS_OP(w)            ((uint8_t)(((w) >> 24) & 0xFFu))
#define PHM_INS_N(w)             ((uint8_t)(((w) >> 16) & 0xFFu))
#define PHM_INS_A(w)             ((uint16_t)((w) & 0xFFFFu))

/* ---------- 位地址区编码（16 位 a） ----------
 * 方案表 2-2 的四个区：X 0x0000+n / Y 0x0100+n / M 0x0200+n / S 0x0300+n。
 * 实现补充（见方案 §2.2 脚注）：定时器 done、计数器 done 的触点地址为
 *   Tn = 0x0400+n（n=0..7，只读）、Cn = 0x0500+n（n=0..7，只读）。
 * OUT/SET/RST 的写目标只能 M0..M63 或 Y3（0x0103）。
 */
#define PHM_BIT_X_BASE           0x0000u
#define PHM_BIT_Y_BASE           0x0100u
#define PHM_BIT_M_BASE           0x0200u
#define PHM_BIT_S_BASE           0x0300u
#define PHM_BIT_T_BASE           0x0400u
#define PHM_BIT_C_BASE           0x0500u
#define PHM_BIT_Y3               0x0103u

/* ---------- opcode（PHM-IL v1.0，共 15 条） ---------- */
#define PHM_OP_NOP               0x00u
#define PHM_OP_LD                0x01u
#define PHM_OP_LDN               0x02u
#define PHM_OP_AND               0x03u
#define PHM_OP_ANDN              0x04u
#define PHM_OP_OR                0x05u
#define PHM_OP_ORN               0x06u
#define PHM_OP_OUT               0x07u
#define PHM_OP_SET               0x08u
#define PHM_OP_RST               0x09u
#define PHM_OP_TON               0x20u
#define PHM_OP_CTU               0x21u
#define PHM_OP_RST_T             0x22u
#define PHM_OP_RST_C             0x23u
#define PHM_OP_END               0x7Fu

/* 未被该指令使用的字段必须为 0（静态校验按此执行） */
#define PHM_INS_NONE             0x00u
#define PHM_INS_END_WORD         PHM_INS_MAKE(PHM_OP_END, 0u, 0u)

/** 镜像头（解码后的字段视图；不直接按内存布局对外解释字节流） */
typedef struct {
    uint32_t magic;      /* +0  PHM_PROG_MAGIC */
    uint16_t fmt_ver;    /* +4  PHM_PROG_FMT_VER */
    uint16_t flags;      /* +6  bit0 = STOP-only */
    uint32_t code_len;   /* +8  指令条数（不含头），1..PHM_PLC_MAX_INST */
    uint32_t code_crc;   /* +12 指令区 CRC32 */
    uint32_t build_id;   /* +16 每次构建唯一 */
    uint32_t prog_ver;   /* +20 用户可见版本号 */
    uint32_t reserved;   /* +24 必须为 0 */
    uint32_t hdr_crc;    /* +28 前 28 字节 CRC32 */
} phm_prog_header_t;

/** 目录记录（32 B，追加写）；上电取 crc 合法且 seq 最大的一条 */
typedef struct {
    uint32_t magic;      /* +0  PHM_PROG_DIR_MAGIC */
    uint16_t seq;        /* +4  记录序号，每次提交 +1 */
    uint8_t  active;     /* +6  生效槽：0=A，1=B，0xFF=无附加程序 */
    uint8_t  last_good;  /* +7  上一个已知可用的槽 */
    uint32_t build_id;   /* +8  与槽头一致 */
    uint32_t code_crc;   /* +12 与槽头一致 */
    uint32_t prog_ver;   /* +16 与槽头一致 */
    uint8_t  rsv[8];     /* +20 必须为 0 */
    uint32_t crc;        /* +28 前 28 字节 CRC32 */
} phm_prog_dir_t;

/* ---------- CRC32（IEEE 802.3，反射多项式 0xEDB88320，与 zlib.crc32 一致） ---------- */
uint32_t phm_prog_crc32(const uint8_t *data, uint32_t len);

/* ---------- 镜像头编解码 ---------- */
void phm_prog_header_decode(const uint8_t buf[PHM_PROG_HEADER_SIZE], phm_prog_header_t *hdr);
void phm_prog_header_encode(const phm_prog_header_t *hdr, uint8_t buf[PHM_PROG_HEADER_SIZE]);
/* 按 hdr 的前 8 个字段（不含 hdr_crc）计算 hdr_crc */
uint32_t phm_prog_header_crc(const phm_prog_header_t *hdr);

/* ---------- 校验 ---------- */
/**
 * 只校验指令区的静态合法性（不看头、不算 CRC）。
 * @param code     指令区首字节（小端 4 字节一条）
 * @param code_len 指令条数
 * @return PHM_PROG_OK 或 PHM_PROG_ERR_STATIC
 */
uint32_t phm_prog_check_code(const uint8_t *code, uint32_t code_len);

/**
 * 校验完整镜像：长度 -> 格式 -> 头 CRC -> 代码 CRC -> 指令静态合法性。
 * @return PHM_PROG_OK 或 PHM_PROG_ERR_*
 */
uint32_t phm_prog_validate(const uint8_t *image, uint32_t len);

/* ---------- 目录记录编解码 ---------- */
void phm_prog_dir_encode(const phm_prog_dir_t *dir, uint8_t buf[PHM_PROG_DIR_SIZE]);
/** 解码并按 magic + crc + 字段约束（rsv 全 0、active/last_good ∈ {0,1,0xFF}）判断；不合法返回 false */
bool phm_prog_dir_decode(const uint8_t buf[PHM_PROG_DIR_SIZE], phm_prog_dir_t *dir);

#endif /* PHM_PROG_IMG_H */
