/**
 * @file    test_prog.c
 * @brief   附加逻辑主机侧测试：PHM-PRG 镜像校验、目录记录、PHM-IL 虚拟机。
 *
 * 实现侧用例编号 S1–S10（与设计方案 §9.1 的验收编号 V1–V10 是两套编号，勿混用；
 * 方案 §9.1 的 V1–V10 见文档，本文件按实现覆盖点重新编号，不逐一对应）：
 *   S1 空/短/超长镜像被拒；S2 头字段非法被拒；S3 CRC 被拒；S4 指令静态校验；
 *   S5 位逻辑真值表与 M 保持；S6 acc 跨帧保持；S7 TON 第 K 帧动作、断流清零；
 *   S8 CTU 上升沿计数、饱和 65535、RST_C/RST_T（仅 acc=1 才清零）；
 *   S9 Y3 只改 bit3、基础位不受影响、STOP 复位；
 *   S10 1024 条指令的扫描耗时（主机上仅作量级参照）。
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "phm_prog_img.h"
#include "phm_plc_vm.h"

static int g_fail;
static int g_checks;

#define CHECK(cond, msg)                                              \
    do {                                                              \
        g_checks++;                                                   \
        if (!(cond)) {                                                \
            g_fail++;                                                 \
            (void)printf("  [FAIL] %s (%s:%d)\n", msg, __FILE__, __LINE__); \
        }                                                             \
    } while (0)

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* 把 32 位指令字按小端写入字节流；返回字节数 */
static void put_code_le(uint8_t *dst, const uint32_t *words, uint32_t n)
{
    uint32_t i;

    for (i = 0u; i < n; i++) {
        uint32_t w = words[i];
        dst[i * 4u + 0u] = (uint8_t)(w & 0xFFu);
        dst[i * 4u + 1u] = (uint8_t)((w >> 8) & 0xFFu);
        dst[i * 4u + 2u] = (uint8_t)((w >> 16) & 0xFFu);
        dst[i * 4u + 3u] = (uint8_t)((w >> 24) & 0xFFu);
    }
}

/* 生成合法镜像：头字段固定 + 正确的 code_crc / hdr_crc；返回镜像总字节数 */
static uint32_t build_image(uint8_t *img, const uint32_t *words, uint32_t n, uint16_t flags)
{
    phm_prog_header_t h;
    uint32_t len = PHM_PROG_HEADER_SIZE + n * 4u;

    put_code_le(img + PHM_PROG_HEADER_SIZE, words, n);

    (void)memset(&h, 0, sizeof(h));
    h.magic = PHM_PROG_MAGIC;
    h.fmt_ver = PHM_PROG_FMT_VER;
    h.flags = flags;
    h.code_len = n;
    h.code_crc = phm_prog_crc32(img + PHM_PROG_HEADER_SIZE, n * 4u);
    h.build_id = 0x12345678u;
    h.prog_ver = 3u;
    h.reserved = 0u;
    phm_prog_header_encode(&h, img);
    return len;
}

#define LOAD_IMG(img, words, flags) build_image((img), (words), (uint32_t)ARRAY_LEN(words), (flags))

static void test_crc_and_header(void)
{
    static const uint8_t s9[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    uint8_t img[256];
    phm_prog_header_t h, back;
    uint32_t len;
    static const uint32_t words[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_X_BASE + 0u),
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };

    (void)printf("[prog] CRC32 与镜像头编解码\n");
    CHECK(phm_prog_crc32(NULL, 0u) == 0u, "空串 CRC32 为 0");
    CHECK(phm_prog_crc32(s9, 9u) == 0xCBF43926u, "CRC32(\"123456789\") 已知值 0xCBF43926");

    len = LOAD_IMG(img, words, PHM_PROG_FLAG_STOP_ONLY);
    CHECK(len == PHM_PROG_HEADER_SIZE + 3u * 4u, "镜像长度为头加代码");
    CHECK(phm_prog_validate(img, len) == PHM_PROG_OK, "手工构造的镜像合法");

    (void)memset(&h, 0, sizeof(h));
    phm_prog_header_decode(img, &h);
    CHECK(h.magic == PHM_PROG_MAGIC, "magic 解码正确");
    CHECK(h.fmt_ver == PHM_PROG_FMT_VER && h.flags == PHM_PROG_FLAG_STOP_ONLY, "格式/标志解码正确");
    CHECK(h.code_len == 3u && h.build_id == 0x12345678u && h.prog_ver == 3u, "字段解码正确");
    CHECK(h.hdr_crc == phm_prog_crc32(img, 28u), "hdr_crc 覆盖头的前 28 字节");
    CHECK(h.code_crc == phm_prog_crc32(img + 32, 12u), "code_crc 覆盖指令区");

    phm_prog_header_encode(&h, img);
    phm_prog_header_decode(img, &back);
    CHECK(back.hdr_crc == h.hdr_crc && back.code_len == h.code_len, "header encode/decode 回环");
    CHECK(phm_prog_header_crc(&h) == h.hdr_crc, "header_crc 与编码值一致");
}

static void test_validate_format_and_crc(void)
{
    uint8_t img[PHM_PROG_MAX_IMAGE];
    uint8_t tmp[PHM_PROG_MAX_IMAGE];
    static const uint32_t good[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_X_BASE + 1u),
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };
    uint32_t len;
    phm_prog_header_t h;

    (void)printf("[prog] 镜像长度 / 格式 / CRC 拒绝\n");
    len = LOAD_IMG(img, good, PHM_PROG_FLAG_STOP_ONLY);

    CHECK(phm_prog_validate(NULL, len) == PHM_PROG_ERR_LENGTH, "NULL 镜像按长度错拒绝");
    CHECK(phm_prog_validate(img, 0u) == PHM_PROG_ERR_LENGTH, "0 字节拒绝");
    CHECK(phm_prog_validate(img, 31u) == PHM_PROG_ERR_LENGTH, "不足头长度拒绝");
    CHECK(phm_prog_validate(img, len - 1u) == PHM_PROG_ERR_LENGTH, "截掉 1 字节拒绝(7)");
    (void)memcpy(tmp, img, len);
    tmp[len] = 0u;
    CHECK(phm_prog_validate(tmp, len + 1u) == PHM_PROG_ERR_LENGTH, "多 1 字节拒绝(7)");

    /* 格式错：改字段后重新计算头 CRC，保证落在格式检查上 */
#define PATCH_AND_VALIDATE(modify)                                          \
    do {                                                                    \
        (void)memcpy(tmp, img, len);                                        \
        phm_prog_header_decode(tmp, &h);                                    \
        modify;                                                             \
        phm_prog_header_encode(&h, tmp);                                    \
    } while (0)

    PATCH_AND_VALIDATE(h.magic = 0x11223344u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "magic 错 → 4");
    PATCH_AND_VALIDATE(h.fmt_ver = 0x0101u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "fmt_ver 错 → 4");
    PATCH_AND_VALIDATE(h.flags = 0x0002u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "flags 未定义位 → 4");
    PATCH_AND_VALIDATE(h.reserved = 1u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "reserved 非 0 → 4");
    PATCH_AND_VALIDATE(h.code_len = 0u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "code_len=0 → 4");
    PATCH_AND_VALIDATE(h.code_len = PHM_PLC_MAX_INST + 1u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_FORMAT, "code_len>1024 → 4");
    PATCH_AND_VALIDATE(h.flags = 0x0000u);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_OK, "flags=0 合法（位 0 不是强制位）");

    /* CRC 错：改头 CRC 或改代码字节 */
    (void)memcpy(tmp, img, len);
    tmp[28] ^= 0xFFu;
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_CRC, "hdr_crc 错 → 6");
    (void)memcpy(tmp, img, len);
    tmp[32] ^= 0x01u;   /* 改指令字节但不改 code_crc */
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_CRC, "code_crc 错 → 6");
    (void)memcpy(tmp, img, len);
    tmp[12] ^= 0x01u;
    phm_prog_header_decode(tmp, &h);
    phm_prog_header_encode(&h, tmp);
    CHECK(phm_prog_validate(tmp, len) == PHM_PROG_ERR_CRC, "改 code_crc 并重算 hdr_crc → 6");
#undef PATCH_AND_VALIDATE
}

static void test_validate_static(void)
{
    uint8_t img[256];
    uint32_t len;

    (void)printf("[prog] 指令静态校验（PHM_PROG_ERR_STATIC=5）\n");

#define TRY_BAD(expect_rc, msg, ...)                                        \
    do {                                                                    \
        const uint32_t _w[] = { __VA_ARGS__ };                              \
        len = build_image(img, _w, (uint32_t)(sizeof(_w) / sizeof(_w[0])),  \
                          PHM_PROG_FLAG_STOP_ONLY);                         \
        CHECK(phm_prog_validate(img, len) == (expect_rc), msg);             \
    } while (0)

    /* 合法全集：每条指令各出现一次 */
    {
        static const uint32_t all_ok[] = {
            PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_X_BASE + 0u),
            PHM_INS_MAKE(PHM_OP_LDN, 0u, PHM_BIT_X_BASE + 15u),
            PHM_INS_MAKE(PHM_OP_AND, 0u, PHM_BIT_Y_BASE + 1u),
            PHM_INS_MAKE(PHM_OP_ANDN, 0u, PHM_BIT_M_BASE + 0u),
            PHM_INS_MAKE(PHM_OP_OR, 0u, PHM_BIT_S_BASE + 0u),
            PHM_INS_MAKE(PHM_OP_ORN, 0u, PHM_BIT_T_BASE + 7u),
            PHM_INS_MAKE(PHM_OP_OR, 0u, PHM_BIT_C_BASE + 7u),
            PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
            PHM_INS_MAKE(PHM_OP_SET, 0u, PHM_BIT_M_BASE + 63u),
            PHM_INS_MAKE(PHM_OP_RST, 0u, PHM_BIT_M_BASE + 0u),
            PHM_INS_MAKE(PHM_OP_TON, 7u, 5u),
            PHM_INS_MAKE(PHM_OP_CTU, 7u, 1u),
            PHM_INS_MAKE(PHM_OP_RST_T, 0u, 0u),
            PHM_INS_MAKE(PHM_OP_RST_C, 0u, 0u),
            PHM_INS_MAKE(PHM_OP_NOP, 0u, 0u),
            PHM_INS_END_WORD,
        };
        len = LOAD_IMG(img, all_ok, PHM_PROG_FLAG_STOP_ONLY);
        CHECK(phm_prog_validate(img, len) == PHM_PROG_OK, "15 条 opcode 合法全集通过");
    }

    TRY_BAD(PHM_PROG_ERR_STATIC, "未知 opcode → 5", (0x10u << 24), (0x7Fu << 24));
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD X16（越界）→ 5", PHM_INS_MAKE(PHM_OP_LD, 0u, 16u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD Y16 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_Y_BASE + 16u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD M64 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_M_BASE + 64u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD S8 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_S_BASE + 8u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD T8 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_T_BASE + 8u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD C8 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_C_BASE + 8u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "LD 的中间字节非 0 → 5", PHM_INS_MAKE(PHM_OP_LD, 1u, 0u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "OUT Y2（基础联锁位）→ 5", PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y_BASE + 2u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "SET S0 → 5", PHM_INS_MAKE(PHM_OP_SET, 0u, PHM_BIT_S_BASE + 0u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "RST X0 → 5", PHM_INS_MAKE(PHM_OP_RST, 0u, PHM_BIT_X_BASE + 0u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "OUT Y4 → 5", PHM_INS_MAKE(PHM_OP_OUT, 0u, 0x0104u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "OUT Y3 但 n≠0 → 5", PHM_INS_MAKE(PHM_OP_OUT, 1u, PHM_BIT_Y3), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "TON T8 → 5", PHM_INS_MAKE(PHM_OP_TON, 8u, 1u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "CTU C8 → 5", PHM_INS_MAKE(PHM_OP_CTU, 8u, 1u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "RST_T 低 16 位非 0 → 5", PHM_INS_MAKE(PHM_OP_RST_T, 0u, 1u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "RST_C 低 16 位非 0 → 5", PHM_INS_MAKE(PHM_OP_RST_C, 0u, 1u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "NOP 非 0 → 5", PHM_INS_MAKE(PHM_OP_NOP, 0u, 1u), PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_OK, "只有 END 也合法", PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "没有 END → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, 0u));
    TRY_BAD(PHM_PROG_ERR_STATIC, "END 不在最后 → 5", PHM_INS_END_WORD, PHM_INS_END_WORD);
    TRY_BAD(PHM_PROG_ERR_STATIC, "END 带非 0 位 → 5", PHM_INS_MAKE(PHM_OP_END, 0u, 1u));
    TRY_BAD(PHM_PROG_ERR_STATIC, "END 后还有指令 → 5", PHM_INS_MAKE(PHM_OP_LD, 0u, 0u), PHM_INS_END_WORD, PHM_INS_MAKE(PHM_OP_LD, 0u, 0u));
    TRY_BAD(PHM_PROG_OK, "TON K=0 合法", PHM_INS_MAKE(PHM_OP_TON, 0u, 0u), PHM_INS_END_WORD);
#undef TRY_BAD

    /* check_code 直接调用：空 / 超长 / 无 END */
    CHECK(phm_prog_check_code(NULL, 1u) == PHM_PROG_ERR_STATIC, "check_code(NULL) → 5");
    CHECK(phm_prog_check_code(img, 0u) == PHM_PROG_ERR_STATIC, "check_code len=0 → 5");
    CHECK(phm_prog_check_code(img, PHM_PLC_MAX_INST + 1u) == PHM_PROG_ERR_STATIC, "check_code len>1024 → 5");
}

/* ---------------- 虚拟机 ---------------- */

static phm_vm_t g_vm;

static void vm_load_program(const uint32_t *words, uint32_t n)
{
    static uint8_t img[PHM_PROG_MAX_IMAGE];
    uint32_t len = build_image(img, words, n, PHM_PROG_FLAG_STOP_ONLY);

    phm_vm_init(&g_vm);
    CHECK(phm_vm_load(&g_vm, img, len) == PHM_PROG_OK, "装载合法程序");
}

#define VM_LOAD(words) vm_load_program((words), (uint32_t)ARRAY_LEN(words))

static void test_vm_logic_and_state(void)
{
    static const uint32_t prog_and_or[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                  /* LD X0 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_M_BASE + 0u),/* OUT M0 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_M_BASE + 0u), /* LD M0 */
        PHM_INS_MAKE(PHM_OP_OR, 0u, 1u),                  /* OR X1 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),         /* OUT Y3 */
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_or_and[] = {
        PHM_INS_MAKE(PHM_OP_OR, 0u, PHM_BIT_X_BASE + 10u),   /* OR X10 */
        PHM_INS_MAKE(PHM_OP_AND, 0u, PHM_BIT_X_BASE + 11u),  /* AND X11 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_M_BASE + 21u),  /* OUT M21 */
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_set[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                    /* LD X0 */
        PHM_INS_MAKE(PHM_OP_SET, 0u, PHM_BIT_M_BASE + 7u), /* SET M7 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_M_BASE + 7u),  /* LD M7 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),           /* OUT Y3 */
        PHM_INS_MAKE(PHM_OP_LDN, 0u, 12u),                  /* LDN X12 */
        PHM_INS_MAKE(PHM_OP_ANDN, 0u, 13u),                 /* ANDN X13 */
        PHM_INS_MAKE(PHM_OP_ORN, 0u, 14u),                  /* ORN X14 */
        PHM_INS_MAKE(PHM_OP_RST, 0u, PHM_BIT_M_BASE + 7u),  /* RST M7 (acc 为真时) */
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_only_out[] = {
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };
    uint16_t y;

    (void)printf("[vm] 位逻辑真值表、M 保持、acc 跨帧、STOP 复位\n");

    /* 未载入程序：Y 只透传基础位 */
    phm_vm_init(&g_vm);
    y = phm_vm_scan(&g_vm, 0xFFFFu, 0xFFu, 0x0005u);
    CHECK(y == 0x0005u, "未载入程序时透传 y_base bit0..2、Y3=0");

    VM_LOAD(prog_and_or);
    y = phm_vm_scan(&g_vm, 0x0000u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u, "X=0: Y3=0");
    y = phm_vm_scan(&g_vm, 0x0001u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u, "X0=1: M0 置位并经 OR 输出到 Y3");
    CHECK((g_vm.m & 1u) != 0u, "M0 置位");
    y = phm_vm_scan(&g_vm, 0x0000u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u, "X0 回 0: OUT M0 刷新为 0 → Y3=0");
    y = phm_vm_scan(&g_vm, 0x0002u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u, "X1 直接 OR 到 Y3");

    /* acc 跨帧保持：OR X10; AND X11; OUT M21 */
    VM_LOAD(prog_or_and);
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK(g_vm.acc == 0u && g_vm.m == 0u, "初值 acc=0, M=0");
    y = phm_vm_scan(&g_vm, (uint16_t)(1u << 10), 0u, 0u);
    CHECK(g_vm.acc == 0u, "X10=1, X11=0: acc 被 AND 清 0");
    y = phm_vm_scan(&g_vm, (uint16_t)((1u << 10) | (1u << 11)), 0u, 0u);
    CHECK(g_vm.acc == 1u && ((g_vm.m >> 21) & 1u) == 1u, "X10=1,X11=1: acc=1 → M21=1");
    y = phm_vm_scan(&g_vm, (uint16_t)(1u << 11), 0u, 0u);
    CHECK(g_vm.acc == 1u, "X10=0,X11=1: acc 由上一帧保持为 1（帧首无 LD）");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK(g_vm.acc == 0u, "X11=0 后 acc 清 0");

    /* SET/RST 保持；LDN/ANDN/ORN
     * 程序：LD X0; SET M7; LD M7; OUT Y3;
     *       LDN X12; ANDN X13; ORN X14; RST M7; END
     * 末段 acc = !X12 & !X13 | !X14：X13=1 且 X14=1 时 acc=0（不执行 RST）。 */
    VM_LOAD(prog_set);

    /* 帧 1: X0=1, X12=X13=X14=0 → SET 生效；末段 acc=1 → RST 也执行 → M7 最终 0 */
    y = phm_vm_scan(&g_vm, 0x0001u, 0u, 0u);
    CHECK((g_vm.m & (1u << 7)) == 0u, "同帧内 SET 后 RST 条件成立 → M7 最终被清 0");
    CHECK((y & 0x0008u) != 0u, "帧 1 OUT Y3 在 RST 之前执行 → 该帧 Y3=1");

    /* 帧 2: X0=1, X13=1, X14=1 → SET 生效，末段 acc=0 → 不 RST → M7=1，OUT Y3（读 M7）=1 */
    y = phm_vm_scan(&g_vm, (uint16_t)(0x0001u | (1u << 13) | (1u << 14)), 0u, 0u);
    CHECK((g_vm.m & (1u << 7)) != 0u, "SET 生效且 RST 条件不满足时保持 M7=1");
    CHECK((y & 0x0008u) != 0u, "读 M7 得 1 → Y3=1");

    /* 帧 3: X0=0, 其余同上 → SET 不执行，M7 保持 1，Y3=1 */
    y = phm_vm_scan(&g_vm, (uint16_t)((1u << 13) | (1u << 14)), 0u, 0u);
    CHECK((g_vm.m & (1u << 7)) != 0u, "X0=0: SET 不执行，M7 保持 1");
    CHECK((y & 0x0008u) != 0u, "M7 保持 → Y3=1");

    /* 帧 4: 全 0 → LDN X12=1, ANDN X13(0)=1, ORN X14(0)=1 → RST M7 生效 */
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK((g_vm.m & (1u << 7)) == 0u, "RST 条件成立后 M7 清 0");

    /* 写 Y3 只改 bit3，基础联锁位不受 VM 影响 */
    VM_LOAD(prog_only_out);
    g_vm.acc = 1u;
    y = phm_vm_scan(&g_vm, 0u, 0u, 0x0005u);
    CHECK(y == 0x000Du, "y_base=5, acc=1 → OUT Y3 后 Y=0xD");
    g_vm.acc = 0u;
    y = phm_vm_scan(&g_vm, 0u, 0u, 0x0005u);
    CHECK(y == 0x0005u, "acc=0 → Y3=0，基础位仍为 5");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0x0002u);
    CHECK(y == 0x0002u, "y_base=2 原样透传");

    /* STOP → RUN：phm_vm_reset 清 acc/M/T/C/Y3，但保留程序 */
    g_vm.acc = 1u;
    (void)phm_vm_scan(&g_vm, 0u, 0u, 0x0007u);
    CHECK((g_vm.y_image & 0x0008u) != 0u, "复位前 Y3=1");
    g_vm.m = 0xFFFFFFFFFFFFFFFFull;
    phm_vm_reset(&g_vm);
    CHECK(g_vm.m == 0u && g_vm.acc == 0u && g_vm.loaded == 1u, "reset 清 M/acc 但保留已载入程序");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0x0004u);
    CHECK(y == 0x0004u, "reset 后程序仍可运行（acc=0 → Y3=0）");
    g_vm.acc = 1u;
    y = phm_vm_scan(&g_vm, 0u, 0u, 0x0004u);
    CHECK(y == 0x000Cu, "reset 后程序仍可运行（acc=1 → Y3=1）");

    /* 读 X/Y/M/S 的基本通路：LD X15 / LDN Y0 等 */
    {
        static const uint32_t prog_read[] = {
            PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_X_BASE + 15u),
            PHM_INS_MAKE(PHM_OP_ANDN, 0u, PHM_BIT_Y_BASE + 0u),
            PHM_INS_MAKE(PHM_OP_AND, 0u, PHM_BIT_S_BASE + 7u),
            PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
            PHM_INS_END_WORD,
        };
        VM_LOAD(prog_read);
        y = phm_vm_scan(&g_vm, (uint16_t)(1u << 15), 0x80u, 0x0000u);
        CHECK((y & 0x0008u) != 0u, "LD X15 & /Y0 & S7 → Y3=1");
        y = phm_vm_scan(&g_vm, (uint16_t)(1u << 15), 0x80u, 0x0001u);
        CHECK((y & 0x0008u) == 0u, "Y0=1 经 LDN 后 AND 清 0 → Y3=0");
        y = phm_vm_scan(&g_vm, (uint16_t)(1u << 15), 0x00u, 0x0001u);
        CHECK((y & 0x0008u) == 0u, "S7=0 → Y3=0");
    }
}

static void test_vm_timer_counter(void)
{
    static const uint32_t prog_ton[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                   /* LD X0 */
        PHM_INS_MAKE(PHM_OP_TON, 0u, 3u),                  /* TON T0, K=3 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_T_BASE + 0u),  /* LD T0 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),          /* OUT Y3 */
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_ctu[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                   /* LD X0 */
        PHM_INS_MAKE(PHM_OP_CTU, 0u, 2u),                  /* CTU C0, K=2 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_C_BASE + 0u),  /* LD C0 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),          /* OUT Y3 */
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_ctu_rst[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                   /* LD X0 */
        PHM_INS_MAKE(PHM_OP_CTU, 0u, 2u),                  /* CTU C0, K=2 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, 2u),                   /* LD X2 */
        PHM_INS_MAKE(PHM_OP_RST_C, 0u, 0u),                /* RST_C C0 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_C_BASE + 0u),  /* LD C0 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_ton_rst[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),                   /* LD X0 */
        PHM_INS_MAKE(PHM_OP_TON, 1u, 2u),                  /* TON T1, K=2 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, 2u),                   /* LD X2 */
        PHM_INS_MAKE(PHM_OP_RST_T, 1u, 0u),                /* RST_T T1 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_T_BASE + 1u),  /* LD T1 */
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };
    static const uint32_t prog_ton0[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),
        PHM_INS_MAKE(PHM_OP_TON, 2u, 0u),                  /* TON T2, K=0 */
        PHM_INS_MAKE(PHM_OP_LD, 0u, PHM_BIT_T_BASE + 2u),
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };
    uint16_t y;

    (void)printf("[vm] TON / CTU / RST\n");

    /* ---- TON，K=3，第 3 帧动作 ---- */
    VM_LOAD(prog_ton);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u && g_vm.t[0].elapsed == 1u, "TON 第 1 帧 elapsed=1 未到");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u && g_vm.t[0].elapsed == 2u, "TON 第 2 帧 elapsed=2 未到");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u && g_vm.t[0].done == 1u, "TON 第 3 帧(第 3×10ms) 动作");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.t[0].elapsed == 3u, "TON 到达后 elapsed 饱和在 K");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u && g_vm.t[0].elapsed == 0u && g_vm.t[0].done == 0u, "TON 断流后清零");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.t[0].elapsed == 1u, "TON 断流后重新从 1 计");

    /* ---- TON K=0：当帧立即完成 ---- */
    VM_LOAD(prog_ton0);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u && g_vm.t[2].done == 1u, "TON K=0 当帧完成");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK((y & 0x0008u) == 0u && g_vm.t[2].done == 0u, "TON K=0 断流后清零");

    /* ---- CTU K=2：上升沿计数 ---- */
    VM_LOAD(prog_ctu);
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK(g_vm.c[0].count == 0u && (y & 0x0008u) == 0u, "CTU 初始 0");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 1u && (y & 0x0008u) == 0u, "CTU 第 1 个上升沿 count=1");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 1u, "CTU 高电平持续不再计数");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK(g_vm.c[0].count == 1u && g_vm.c[0].prev == 0u, "CTU 低电平不计数");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 2u && (y & 0x0008u) != 0u, "CTU 第 2 个上升沿 count=2 → done → Y3=1");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 2u && (y & 0x0008u) != 0u, "CTU 达 K 后保持");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u, "CTU 低电平不清计数（保持）");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 3u, "CTU 继续累计 3");

    /* ---- CTU 饱和到 65535，不回绕 ---- */
    g_vm.c[0].count = 0xFFFEu;
    g_vm.c[0].prev = 0u;
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 0xFFFFu && (y & 0x0008u) != 0u, "CTU 计到 65535");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 0xFFFFu && (y & 0x0008u) != 0u, "CTU 到 65535 后饱和不再回绕");

    /* ---- RST_C ---- */
    VM_LOAD(prog_ctu_rst);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 2u && (y & 0x0008u) != 0u, "RST_C 前 count=2 done");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u); /* X2=0 → RST_C 的 acc=0，不应清零 */
    CHECK(g_vm.c[0].count == 2u && g_vm.c[0].done == 1u && (y & 0x0008u) != 0u, "acc=0 时 RST_C 不清计数");
    y = phm_vm_scan(&g_vm, (uint16_t)(1u | (1u << 2)), 0u, 0u); /* X2=1 → RST_C 执行 → count=0 */
    CHECK(g_vm.c[0].count == 0u && g_vm.c[0].done == 0u && (y & 0x0008u) == 0u, "X2=1 时 RST_C 清计数与 done");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.c[0].count == 1u, "RST_C 后重新从 0 计：下一上升沿 1");

    /* ---- RST_T ---- */
    VM_LOAD(prog_ton_rst);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK((y & 0x0008u) != 0u && g_vm.t[1].done == 1u, "TON T1 K=2 第 2 帧完成");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u); /* X2=0 → RST_T 的 acc=0，不应清零 */
    CHECK(g_vm.t[1].elapsed == 2u && g_vm.t[1].done == 1u && (y & 0x0008u) != 0u, "acc=0 时 RST_T 不清零");
    y = phm_vm_scan(&g_vm, (uint16_t)(1u | (1u << 2)), 0u, 0u); /* X2=1 → RST_T → done=0, elapsed=0 */
    CHECK(g_vm.t[1].done == 0u && g_vm.t[1].elapsed == 0u && (y & 0x0008u) == 0u, "X2=1 时 RST_T 清 elapsed/done");
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.t[1].elapsed == 1u, "RST_T 后重新计时");
}

static void test_vm_fault_and_limits(void)
{
    static uint8_t img[PHM_PROG_MAX_IMAGE];
    static uint32_t words[PHM_PLC_MAX_INST + 1u];
    uint32_t i;
    uint32_t len;
    uint16_t y;
    clock_t t0, t1;
    double us_per_scan;
    phm_vm_t saved;
    static const uint32_t prog[] = {
        PHM_INS_MAKE(PHM_OP_LD, 0u, 0u),
        PHM_INS_MAKE(PHM_OP_OUT, 0u, PHM_BIT_Y3),
        PHM_INS_END_WORD,
    };

    (void)printf("[vm] 装载失败不改状态 / 运行期 fault / 1024 条耗时\n");

    /* 非法镜像装载失败时 vm 不变 */
    len = build_image(img, prog, ARRAY_LEN(prog), PHM_PROG_FLAG_STOP_ONLY);
    phm_vm_init(&g_vm);
    CHECK(phm_vm_load(&g_vm, img, len) == PHM_PROG_OK, "装载合法镜像");
    (void)phm_vm_scan(&g_vm, 1u, 0u, 0u);
    saved = g_vm;
    {
        uint8_t bad[128];
        (void)memcpy(bad, img, len);
        bad[32] ^= 0x01u;   /* 破坏指令 → code_crc 错(6) */
        CHECK(phm_vm_load(&g_vm, bad, len) == PHM_PROG_ERR_CRC, "坏镜像装载返回 6");
        CHECK(g_vm.code == saved.code && g_vm.code_len == saved.code_len && g_vm.loaded == saved.loaded, "装载失败不改程序指针/长度");
        CHECK(g_vm.acc == saved.acc && g_vm.y_image == saved.y_image, "装载失败不改运行状态");
        CHECK(phm_vm_load(&g_vm, bad, 5u) == PHM_PROG_ERR_LENGTH, "短镜像装载返回 7");
    }
    y = phm_vm_scan(&g_vm, 1u, 0u, 0x0002u);
    CHECK(y == 0x000Au, "装载失败后旧程序仍可运行");

    /* 运行期 fault：装载后手工破坏一条指令 → fault 置位、Y3 强制 0 */
    len = build_image(img, prog, ARRAY_LEN(prog), PHM_PROG_FLAG_STOP_ONLY);
    phm_vm_init(&g_vm);
    CHECK(phm_vm_load(&g_vm, img, len) == PHM_PROG_OK, "装载合法镜像（fault 测试）");
    CHECK((phm_vm_scan(&g_vm, 1u, 0u, 0u) & 0x0008u) != 0u, "fault 前 Y3=1");
    img[35] = 0x55u;        /* 指令字最高字节是 opcode：把 LD 改成未知 opcode */
    y = phm_vm_scan(&g_vm, 1u, 0u, 0u);
    CHECK(g_vm.fault == 1u && (y & 0x0008u) == 0u, "未知指令 → fault=1 且 Y3=0");
    y = phm_vm_scan(&g_vm, 0u, 0u, 0u);
    CHECK(g_vm.fault == 1u && (y & 0x0008u) == 0u, "fault 后保持，不再执行");
    phm_vm_reset(&g_vm);
    CHECK(g_vm.fault == 0u, "reset 清 fault");

    /* 1024 条指令：1023×NOP + END */
    for (i = 0u; i < PHM_PLC_MAX_INST - 1u; i++) {
        words[i] = PHM_INS_MAKE(PHM_OP_NOP, 0u, 0u);
    }
    words[PHM_PLC_MAX_INST - 1u] = PHM_INS_END_WORD;
    len = build_image(img, words, PHM_PLC_MAX_INST, PHM_PROG_FLAG_STOP_ONLY);
    CHECK(len == PHM_PROG_MAX_IMAGE, "1024 条镜像恰为 4128 字节");
    CHECK(phm_prog_validate(img, len) == PHM_PROG_OK, "1024 条镜像合法");
    phm_vm_init(&g_vm);
    CHECK(phm_vm_load(&g_vm, img, len) == PHM_PROG_OK, "1024 条程序装载成功");
    t0 = clock();
    for (i = 0u; i < 100000u; i++) {
        (void)phm_vm_scan(&g_vm, 0u, 0u, 0u);
    }
    t1 = clock();
    us_per_scan = ((double)(t1 - t0) * 1e6 / (double)CLOCKS_PER_SEC) / 100000.0;
    (void)printf("  [info] 1024 条指令在主机上的平均扫描耗时约 %.2f us/帧\n", us_per_scan);
    CHECK(us_per_scan < 5000.0, "1024 条指令主机扫描 < 5 ms（量级参照）");
    CHECK(g_vm.fault == 0u, "1024 条 NOP 执行无 fault");

    /* 1025 条：静态校验层 code_len 超限之前，镜像头字段先拒绝 → 4。
       这个负例的镜像本身比 PHM_PROG_MAX_IMAGE 大 4 B，必须用单独的大缓冲，
       否则测试自己会越界写（ASan 在 CI 上抓到过）。 */
    words[PHM_PLC_MAX_INST - 1u] = PHM_INS_MAKE(PHM_OP_NOP, 0u, 0u);
    words[PHM_PLC_MAX_INST] = PHM_INS_END_WORD;
    {
        static uint8_t img_over[PHM_PROG_MAX_IMAGE + 4u];
        len = build_image(img_over, words, PHM_PLC_MAX_INST + 1u, PHM_PROG_FLAG_STOP_ONLY);
        CHECK(len == PHM_PROG_MAX_IMAGE + 4u, "1025 条镜像长 4132 字节");
        CHECK(phm_prog_validate(img_over, len) == PHM_PROG_ERR_FORMAT, "1025 条 → 头静态拒绝 4");
    }
}

static void test_dir_record(void)
{
    uint8_t buf[PHM_PROG_DIR_SIZE];
    phm_prog_dir_t d, back;
    phm_prog_dir_t d2;

    (void)printf("[prog] 目录记录编解码\n");

    (void)memset(&d, 0, sizeof(d));
    d.magic = PHM_PROG_DIR_MAGIC;
    d.seq = 7u;
    d.active = 1u;
    d.last_good = 0u;
    d.build_id = 0xCAFEBABEu;
    d.code_crc = 0xDEADBEEFu;
    d.prog_ver = 5u;

    phm_prog_dir_encode(&d, buf);
    CHECK(phm_prog_dir_decode(buf, &back), "目录记录解码成功");
    CHECK(back.magic == d.magic && back.seq == 7u && back.active == 1u && back.last_good == 0u, "标量字段回环");
    CHECK(back.build_id == d.build_id && back.code_crc == d.code_crc && back.prog_ver == d.prog_ver, "32 位字段回环");
    CHECK(back.crc == phm_prog_crc32(buf, 28u), "目录 crc 覆盖前 28 字节");

    /* active=0xFF（无附加程序）也是合法值 */
    d.active = 0xFFu;
    phm_prog_dir_encode(&d, buf);
    CHECK(phm_prog_dir_decode(buf, &back) && back.active == 0xFFu, "active=0xFF 可回环");
    d.active = 1u;
    phm_prog_dir_encode(&d, buf);

    buf[11] ^= 0x01u;   /* 改字段不重算 crc */
    CHECK(!phm_prog_dir_decode(buf, &d2), "篡改字段 → 解码失败");
    phm_prog_dir_encode(&d, buf);
    buf[0] ^= 0xFFu;
    CHECK(!phm_prog_dir_decode(buf, &d2), "magic 错 → 解码失败");
    CHECK(!phm_prog_dir_decode(NULL, &d2), "NULL 输入 → false");

    /* 字段约束：rsv 必须全 0；active/last_good 只接受 0x00 / 0x01 / 0xFF */
    d.rsv[0] = 1u;
    phm_prog_dir_encode(&d, buf);
    CHECK(!phm_prog_dir_decode(buf, &d2), "rsv 非 0 → 解码失败");
    (void)memset(d.rsv, 0, sizeof(d.rsv));
    d.active = 2u;
    phm_prog_dir_encode(&d, buf);
    CHECK(!phm_prog_dir_decode(buf, &d2), "active=2 → 解码失败");
    d.active = 1u;
    d.last_good = 0xFEu;
    phm_prog_dir_encode(&d, buf);
    CHECK(!phm_prog_dir_decode(buf, &d2), "last_good=0xFE → 解码失败");
    d.last_good = 0xFFu;
    phm_prog_dir_encode(&d, buf);
    CHECK(phm_prog_dir_decode(buf, &d2) && d2.last_good == 0xFFu, "last_good=0xFF 可回环");
    d.last_good = 0u;
}

int main(void)
{
    test_crc_and_header();
    test_validate_format_and_crc();
    test_validate_static();
    test_vm_logic_and_state();
    test_vm_timer_counter();
    test_vm_fault_and_limits();
    test_dir_record();

    (void)printf("\n结果: %d 项检查, %d 项失败\n", g_checks, g_fail);
    return (g_fail != 0) ? 1 : 0;
}
