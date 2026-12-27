/**
 * @file    test_main.c
 * @brief   公共层单元测试（在 PC 上运行，不依赖任何内核与硬件）。
 *
 * 覆盖：环形缓冲、振动特征（含已知正弦的定量校验）、报警状态机、
 *       记录打包与 Flash 环形写入、Modbus 请求处理、PLC 联锁。
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "phm_alarm.h"
#include "phm_config.h"
#include "phm_dsp.h"
#include "phm_modbus.h"
#include "phm_plc.h"
#include "phm_record.h"
#include "phm_ring.h"

static int g_fail;
static int g_checks;

#define CHECK(cond, msg)                                            \
    do {                                                            \
        g_checks++;                                                 \
        if (!(cond)) {                                              \
            g_fail++;                                               \
            (void)printf("  [FAIL] %s (%s:%d)\n", msg, __FILE__, __LINE__); \
        }                                                           \
    } while (0)

#define CHECK_NEAR(a, b, tol, msg)                                  \
    do {                                                            \
        g_checks++;                                                 \
        float _d = (float)(a) - (float)(b);                         \
        if (_d < 0.0f) { _d = -_d; }                                \
        if (_d > (tol)) {                                           \
            g_fail++;                                               \
            (void)printf("  [FAIL] %s: %.6f vs %.6f (tol %.6f)\n", msg, (double)(a), (double)(b), (double)(tol)); \
        }                                                           \
    } while (0)

/* ---------------- 环形缓冲 ---------------- */
static void test_ring(void)
{
    static uint8_t mem[256];
    phm_ring_t r;
    uint8_t in[256];        /* issue #2 N2: 写/读 200/180 字节必须落在缓冲区内 */
    uint8_t out[256];
    uint8_t chunk[64];      /* 小段，用来把 256 字节的环按 64 字节逐次填满 */
    uint32_t i;
    uint32_t n;

    (void)printf("[ring]\n");
    phm_ring_init(&r, mem, sizeof(mem));
    CHECK(phm_ring_space(&r) == 256u, "初始空间为容量");

    for (i = 0u; i < sizeof(in); i++) {
        in[i] = (uint8_t)i;
    }
    (void)memcpy(chunk, in, sizeof(chunk));
    CHECK(phm_ring_write(&r, in, sizeof(in)) == sizeof(in), "整段写入成功");
    n = phm_ring_read(&r, out, sizeof(out));
    CHECK(n == sizeof(out), "整段读出长度一致");
    CHECK(memcmp(in, out, sizeof(in)) == 0, "读回内容一致");

    /* 跨界写入：先写 200 字节消耗尾部，再写 100 字节应回绕 */
    CHECK(phm_ring_write(&r, in, 200u) == 200u, "首次填充");
    CHECK(phm_ring_read(&r, out, 180u) == 180u, "部分读出");
    CHECK(phm_ring_write(&r, in, 100u) == 100u, "回绕写入成功");

    /* 溢出时整段拒绝，并累计丢弃 */
    (void)phm_ring_reset(&r);
    CHECK(phm_ring_write(&r, mem, 0u) == 0u, "零长度写入无副作用");
    for (i = 0u; i < (sizeof(mem) / sizeof(chunk)); i++) {
        CHECK(phm_ring_write(&r, chunk, sizeof(chunk)) == sizeof(chunk), "逐段填满");
    }
    CHECK(phm_ring_write(&r, chunk, sizeof(chunk)) == 0u, "空间不足整段拒绝");
    CHECK(r.dropped == sizeof(chunk), "丢弃计数准确");
    /* issue #1 m1：写 200 后剩 56，再写 64 被整段拒绝 → 丢弃计数应为 64 而非 8 */
    phm_ring_init(&r, mem, sizeof(mem));
    (void)phm_ring_write(&r, in, 200u);
    CHECK(phm_ring_write(&r, chunk, sizeof(chunk)) == 0u, "剩余空间不足时整段拒绝");
    CHECK(r.dropped == sizeof(chunk), "丢弃计数按整帧 len 计");

    /* issue #2 N5：容量非 2 的幂必须拒绝初始化，后续读写不得越界 */
    phm_ring_init(&r, mem, 100u);
    CHECK((r.buf == NULL) && (r.cap == 0u), "非 2 的幂容量被拒绝");
    CHECK(phm_ring_space(&r) == 0u, "无效环空间为 0");
    CHECK(phm_ring_write(&r, in, 10u) == 0u, "无效环写返回 0");
    CHECK(phm_ring_read(&r, out, 10u) == 0u, "无效环读返回 0");
}

/* ---------------- 振动特征 ---------------- */
static void test_dsp(void)
{
    static float x[PHM_VIB_FRAME_LEN];
    static float mag[PHM_VIB_FRAME_LEN / 2u];
    phm_feat_t f;
    uint32_t i;
    const float amp = 1.0f;                       /* 1 g */
    const float f0 = 200.0f;                      /* 200 Hz，落在第 32 根谱线 */

    (void)printf("[dsp]\n");
    phm_dsp_init();
    for (i = 0u; i < PHM_VIB_FRAME_LEN; i++) {
        x[i] = amp * sinf(2.0f * 3.14159265358979323846f * f0 * (float)i / (float)PHM_VIB_FS_HZ);
    }
    phm_dsp_features(x, &f);
    CHECK(f.dom_bin == 32u, "主频谱线为第 32 根");
    CHECK_NEAR(f.dom_hz, 200.0f, 1.0f, "主频 200 Hz");
    CHECK_NEAR(f.rms_g, 0.707f, 0.01f, "正弦有效值 0.707 g");
    CHECK_NEAR(f.peak_g, 1.0f, 0.02f, "峰值 1 g");
    CHECK_NEAR(f.crest, 1.414f, 0.03f, "峰值因子 1.414");
    CHECK_NEAR(f.kurtosis, 1.5f, 0.1f, "峭度 1.5");
    /* 200 Hz、1 g 正弦的速度幅值 = 9.80665/(2*pi*200)*1000 = 7.80 mm/s，
       有效值 = 幅值/sqrt(2) = 5.52 mm/s */
    CHECK_NEAR(f.vel_rms_mm_s, 5.52f, 0.15f, "速度有效值 5.52 mm/s");

    phm_dsp_spectrum(x, mag);
    CHECK_NEAR(mag[32], 1.0f, 0.03f, "200 Hz 谱线幅度 1 g");
    /* Hann 窗主瓣在 ±1 根谱线处为 -6 dB，即 0.5 幅值 */
    CHECK_NEAR(mag[31], 0.5f, 0.05f, "相邻谱线为 0.5 幅值");
    CHECK(mag[29] < 0.05f, "相隔两根谱线时泄漏可忽略");
}

/* ---------------- 报警状态机 ---------------- */
static void test_alarm(void)
{
    phm_alarm_t a;
    phm_feat_t f;
    uint32_t i;

    (void)printf("[alarm]\n");
    (void)memset(&f, 0, sizeof(f));
    phm_alarm_init(&a, NULL);

    f.vel_rms_mm_s = 0.5f;
    CHECK(phm_alarm_update(&a, &f, 30.0f) == PHM_ST_NORMAL, "低速时正常");

    f.vel_rms_mm_s = 1.6f; /* 超过预警 1.4 */
    (void)phm_alarm_update(&a, &f, 30.0f);
    (void)phm_alarm_update(&a, &f, 30.0f);
    CHECK(phm_alarm_update(&a, &f, 30.0f) == PHM_ST_WARNING, "连续三帧后进入预警");

    f.vel_rms_mm_s = 3.2f; /* 超过报警 2.8 */
    for (i = 0u; i < PHM_ALARM_DEBOUNCE_N; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_ALARM, "连续三帧后进入报警");
    CHECK(a.events == 1u, "事件计数为 1");
    CHECK(phm_alarm_ack(&a), "报警可确认");
    CHECK(a.state == PHM_ST_ACK, "状态转为已确认");

    /* 回差：阈值 90% 以上仍保持，低于则复位 */
    f.vel_rms_mm_s = 2.7f;
    (void)phm_alarm_update(&a, &f, 30.0f);
    CHECK(a.state == PHM_ST_ACK, "回差区间内不复位");
    f.vel_rms_mm_s = 1.0f;
    for (i = 0u; i < 20u; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_NORMAL, "低于回差阈值后复位");

    /* 温度趋势：每秒 +0.02 ℃ 等于每分钟 +1.2 ℃，应触发趋势预警 */
    phm_alarm_init(&a, NULL);
    f.vel_rms_mm_s = 0.2f;
    for (i = 0u; i < PHM_TREND_WIN; i++) {
        float t = 30.0f + (0.02f * (float)i);
        (void)phm_alarm_update(&a, &f, t);
    }
    CHECK(phm_alarm_trend(&a) > 0.9f, "趋势斜率约 1.2 ℃/min");
    CHECK((a.code & PHM_CODE_TREND_WARN) != 0u, "趋势预警置位");
    /* issue #1 M1：再喂 10 个采样让环形温度窗外绕一圈，斜率仍应为 +1.2 ℃/min */
    for (i = 0u; i < PHM_TREND_WIN; i++) {
        float t2 = 30.0f + (0.02f * (float)(PHM_TREND_WIN + i));
        (void)phm_alarm_update(&a, &f, t2);
    }
    CHECK(phm_alarm_trend(&a) > 0.9f, "回绕后趋势斜率仍约 1.2 ℃/min");

}

/* ---------------- 记录与 Flash 环形 ---------------- */
#define FAKE_SECTORS 2u
static uint8_t g_flash[FAKE_SECTORS * PHM_RECORD_SECTOR];
static uint32_t g_erase_cnt;

static bool fake_erase(void *ctx, uint32_t sector)
{
    (void)ctx;
    if (sector >= FAKE_SECTORS) {
        return false;
    }
    (void)memset(&g_flash[sector * PHM_RECORD_SECTOR], 0xFF, PHM_RECORD_SECTOR);
    g_erase_cnt++;
    return true;
}

static bool fake_write(void *ctx, uint32_t addr, const void *buf, uint32_t len)
{
    (void)ctx;
    if ((addr + len) > sizeof(g_flash)) {
        return false;
    }
    (void)memcpy(&g_flash[addr], buf, len);
    return true;
}

static bool fake_read(void *ctx, uint32_t addr, void *buf, uint32_t len)
{
    (void)ctx;
    if ((addr + len) > sizeof(g_flash)) {
        return false;
    }
    (void)memcpy(buf, &g_flash[addr], len);
    return true;
}

static void test_record(void)
{
    phm_flash_t fl;
    phm_log_t log;
    phm_record_t rec;
    phm_record_t rd;
    uint8_t buf[PHM_RECORD_SIZE];
    uint32_t i;
    uint32_t total = (FAKE_SECTORS * PHM_RECORD_PER_SECTOR) + 5u;

    (void)printf("[record]\n");
    CHECK(sizeof(phm_record_t) <= PHM_RECORD_SIZE, "结构体不超过定长");

    rec.seq = 7u;
    rec.timestamp = 123456u;
    rec.vel_x100 = 250u;
    rec.acc_x100 = 120u;
    rec.temp_x10 = -155;
    rec.dom_hz = 200u;
    rec.kurt_x100 = 150u;
    rec.state = PHM_ST_WARNING;
    rec.code = PHM_CODE_VEL_WARN;
    phm_record_pack(&rec, buf);
    CHECK(phm_record_unpack(buf, &rd), "打包后可解包");
    CHECK((rd.seq == 7u) && (rd.temp_x10 == -155) && (rd.vel_x100 == 250u), "字段无损");

    buf[PHM_RECORD_SIZE - 1u] = (uint8_t)(buf[PHM_RECORD_SIZE - 1u] ^ 0xFFu);
    CHECK(!phm_record_unpack(buf, &rd), "校验错误的记录被拒绝");

    fl.erase = fake_erase;
    fl.write = fake_write;
    fl.read = fake_read;
    fl.ctx = NULL;
    (void)memset(g_flash, 0xFF, sizeof(g_flash));
    g_erase_cnt = 0u;
    CHECK(phm_log_init(&log, &fl, 0u, FAKE_SECTORS), "日志区初始化");

    g_erase_cnt = 0u;
    rec.seq = 1u;
    rec.timestamp = 10u;
    CHECK(phm_log_append(&log, &rec), "首次追加");
    CHECK(g_erase_cnt == 1u, "首次写入先擦扇区 0（M6）");
    for (i = 2u; i <= total; i++) {
        rec.seq = i;
        rec.timestamp = i * 10u;
        CHECK(phm_log_append(&log, &rec), "追加记录");
    }
    CHECK(phm_log_count(&log) == total, "计数正确");
    CHECK(g_erase_cnt > 0u, "发生扇区轮转擦除");
    CHECK(phm_log_read(&log, 0u, &rd) && (rd.seq == total), "读到最新一条");
    CHECK(phm_log_read(&log, 1u, &rd) && (rd.seq == total - 1u), "读到次新一条");
    CHECK(!phm_log_read(&log, total, &rd), "越界读取被拒绝");
    {
        uint32_t retained = ((log.sectors - 1u) * PHM_RECORD_PER_SECTOR) + log.slot;
        if (retained > log.count) retained = log.count;
        CHECK(retained < total, "样本确实发生了覆写");
        CHECK(phm_log_read(&log, retained - 1u, &rd), "仍保留的最旧一条可读");
        CHECK(!phm_log_read(&log, retained, &rd), "已被覆写的旧记录不可读（M7）");
    }

}

/* ---------------- Modbus ---------------- */
static uint32_t build_req(uint8_t *buf, uint8_t func, uint16_t a, uint16_t b, uint16_t c)
{
    uint16_t crc;

    buf[0] = PHM_MB_SLAVE_ADDR;
    buf[1] = func;
    buf[2] = (uint8_t)(a >> 8);
    buf[3] = (uint8_t)(a & 0xFFu);
    buf[4] = (uint8_t)(b >> 8);
    buf[5] = (uint8_t)(b & 0xFFu);
    if (func == 0x06u) {
        crc = phm_mb_crc16(buf, 6u);
        buf[6] = (uint8_t)(crc & 0xFFu);
        buf[7] = (uint8_t)(crc >> 8);
        return 8u;
    }
    crc = phm_mb_crc16(buf, 6u);
    buf[6] = (uint8_t)(crc & 0xFFu);
    buf[7] = (uint8_t)(crc >> 8);
    (void)c;
    return 8u;
}

static void test_modbus(void)
{
    phm_mb_t mb;
    uint8_t req[16];
    uint8_t rsp[32];
    uint32_t n;
    uint16_t crc;

    (void)printf("[modbus]\n");
    phm_mb_init(&mb, PHM_MB_SLAVE_ADDR);
    mb.reg[PHM_REG_VEL] = 0x0123u;
    mb.reg[PHM_REG_TEMP] = (uint16_t)(-155 & 0xFFFF);

    n = build_req(req, 0x03u, PHM_REG_VEL, 2u, 0u);
    n = phm_mb_handle(&mb, req, n, rsp, sizeof(rsp));
    CHECK(n == 9u, "读两寄存器的响应长度");
    CHECK(rsp[2] == 4u, "字节计数为 4");
    CHECK((rsp[3] == 0x01u) && (rsp[4] == 0x23u), "速度寄存器值正确");
    crc = phm_mb_crc16(rsp, n - 2u);
    CHECK(((uint8_t)(crc & 0xFFu) == rsp[n - 2u]) && ((uint8_t)(crc >> 8) == rsp[n - 1u]), "响应 CRC 正确");

    n = build_req(req, 0x06u, PHM_REG_TH_VEL_WARN, 200u, 0u);
    n = phm_mb_handle(&mb, req, n, rsp, sizeof(rsp));
    CHECK((n == 8u) && (mb.reg[PHM_REG_TH_VEL_WARN] == 200u), "写单寄存器生效");

    n = build_req(req, 0x03u, PHM_MB_REG_COUNT, 1u, 0u);
    n = phm_mb_handle(&mb, req, n, rsp, sizeof(rsp));
    CHECK((n == 5u) && ((rsp[1] & 0x80u) != 0u) && (rsp[2] == 0x02u), "越界地址返回异常码 02");

    /* issue #1 M3：FW_VER / SN 寄存器应已填 */
    CHECK(mb.reg[PHM_REG_FW_VER] != 0u, "固件版本寄存器已填（M3）");
    CHECK((((uint32_t)mb.reg[PHM_REG_SN_HI] << 16) | mb.reg[PHM_REG_SN_LO]) == PHM_SN, "序列号寄存器已填（M3）");

    /* issue #1 M5：响应缓冲不足时返回 0，不越界写 */
    n = build_req(req, 0x03u, 0u, 2u, 0u);
    CHECK(phm_mb_handle(&mb, req, n, rsp, 4u) == 0u, "响应缓冲不足时不应答（M5）");

    /* issue #1 M4：0x10 少一个数据字的截短帧（CRC 合法）应被拒绝 */
    {
        uint8_t r10[16];
        r10[0] = PHM_MB_SLAVE_ADDR; r10[1] = 0x10u;
        r10[2] = 0u; r10[3] = (uint8_t)PHM_REG_TH_VEL_WARN; r10[4] = 0u; r10[5] = 2u; r10[6] = 4u;
        r10[7] = 0u; r10[8] = 0u;
        crc = phm_mb_crc16(r10, 9u); r10[9] = (uint8_t)(crc & 0xFFu); r10[10] = (uint8_t)(crc >> 8);
        n = phm_mb_handle(&mb, r10, 11u, rsp, sizeof(rsp));
        CHECK((n == 5u) && ((rsp[1] & 0x80u) != 0u) && (rsp[2] == 0x03u), "0x10 截短帧返回非法数据值（M4）");
    }

    req[0] = 9u; /* 非本站地址 */
    req[6] = (uint8_t)(phm_mb_crc16(req, 6u) & 0xFFu);
    req[7] = (uint8_t)(phm_mb_crc16(req, 6u) >> 8);
    CHECK(phm_mb_handle(&mb, req, 8u, rsp, sizeof(rsp)) == 0u, "地址不符不应答");
}

/* ---------------- issue #3 F2：通道独立回差与恢复去抖 ---------------- */
static void test_alarm_issue3(void)
{
    phm_alarm_t a;
    phm_feat_t f;
    uint32_t i;

    (void)printf("[alarm/F2]\n");
    (void)memset(&f, 0, sizeof(f));

    /* 温度越限进入 WARNING；vel 停在迟滞带 [1.26, 1.40) 内（未到越限门限）。
     * 修复前：vel 主导 cnt_warn 复位 → 温度恢复后仍卡死在 WARNING。 */
    phm_alarm_init(&a, NULL);
    f.vel_rms_mm_s = 1.30f;
    for (i = 0u; i < 10u; i++) {
        (void)phm_alarm_update(&a, &f, 75.0f);
    }
    CHECK(a.state == PHM_ST_WARNING, "温度越限（75 C）进入预警");
    for (i = 0u; i < PHM_ALARM_DEBOUNCE_N; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_NORMAL, "温度恢复后预警退出（vel 在迟滞带内不再卡死）");

    /* 加速度预警同样不受 vel 迟滞带影响 */
    phm_alarm_init(&a, NULL);
    f.vel_rms_mm_s = 1.30f;
    f.peak_g = 0.6f;
    for (i = 0u; i < 6u; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_WARNING, "加速度越限（0.6 g）进入预警");
    f.peak_g = 0.1f;
    for (i = 0u; i < PHM_ALARM_DEBOUNCE_N + 1u; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_NORMAL, "加速度恢复后预警退出（通道独立）");

    /* ALARM/ACK 恢复也要去抖：N-1 帧仍保持，第 N 帧才恢复并清锁存 */
    phm_alarm_init(&a, NULL);
    f.vel_rms_mm_s = 3.5f;
    for (i = 0u; i < PHM_ALARM_DEBOUNCE_N; i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_ALARM, "速度越限进入报警");
    CHECK(phm_alarm_ack(&a), "报警可确认");
    f.vel_rms_mm_s = 1.0f;
    for (i = 0u; i < (uint32_t)(PHM_ALARM_DEBOUNCE_N - 1); i++) {
        (void)phm_alarm_update(&a, &f, 30.0f);
    }
    CHECK(a.state == PHM_ST_ACK, "低于回差后 N-1 帧仍保持（恢复去抖）");
    (void)phm_alarm_update(&a, &f, 30.0f);
    CHECK(a.state == PHM_ST_NORMAL, "连续 N 帧条件消失后恢复");
    CHECK(a.latched == false, "恢复后锁存清零");
}

/* ---------------- PLC ---------------- */
static void test_plc(void)
{
    phm_plc_t plc;

    (void)printf("[plc]\n");
    phm_plc_init(&plc);
    phm_plc_set_inputs(&plc, 0x5u);
    CHECK(plc.di_image == 0x5u, "输入映像写入");

    phm_plc_scan(&plc, PHM_ST_ALARM, true, false);
    CHECK((phm_plc_outputs(&plc) & PHM_DO_ALARM) != 0u, "报警时 DO1 吸合");

    phm_plc_scan(&plc, PHM_ST_ALARM, true, true);
    CHECK(phm_plc_outputs(&plc) == 0u, "急停时输出全断");

    phm_plc_scan(&plc, PHM_ST_ALARM, false, false);
    CHECK(phm_plc_outputs(&plc) == 0u, "输出未使能时全断");

    phm_plc_scan(&plc, PHM_ST_WARNING, true, false);
    CHECK((phm_plc_outputs(&plc) & PHM_DO_WARNING) != 0u, "预警时 DO2 吸合");
    CHECK((phm_plc_outputs(&plc) & PHM_DO_ALARM) == 0u, "预警时 DO1 不吸合");
}

int main(void)
{
    (void)printf("PHM-32A 固件公共层单元测试\n");
    test_ring();
    test_dsp();
    test_alarm();
    test_alarm_issue3();
    test_record();
    test_modbus();
    test_plc();
    (void)printf("\n结果: %d 项检查, %d 项失败\n", g_checks, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
