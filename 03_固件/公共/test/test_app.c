/**
 * @file    test_app.c
 * @brief   业务闭环集成测试：模拟 10 秒运行，验证采集->判据->记录->PLC->Modbus 全链路。
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "phm_app.h"
#include "phm_config.h"

#define FAKE_SECTORS 2u

static uint8_t g_flash[FAKE_SECTORS * PHM_RECORD_SECTOR];
static uint32_t g_do_image;
static uint32_t g_now;
static uint16_t g_di = 0x08u;   /* bit3=1：ESTOP_N 未动作（常闭闭合）；bit2=0：DO_EN 使能 */
static uint32_t g_wd_cnt;

static bool fake_erase(void *ctx, uint32_t sector)
{
    (void)ctx;
    if (sector >= FAKE_SECTORS) {
        return false;
    }
    (void)memset(&g_flash[sector * PHM_RECORD_SECTOR], 0xFF, PHM_RECORD_SECTOR);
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

static uint16_t fake_di(void *ctx)
{
    (void)ctx;
    return g_di;
}

static void fake_do(void *ctx, uint16_t image)
{
    (void)ctx;
    g_do_image = image;
}

static void fake_wd(void *ctx)
{
    (void)ctx;
    g_wd_cnt++;
}

static uint32_t fake_now(void *ctx)
{
    (void)ctx;
    return g_now;
}

static void feed_sine(float *x, float amp_g)
{
    uint32_t i;
    for (i = 0u; i < PHM_VIB_FRAME_LEN; i++) {
        x[i] = amp_g * sinf(2.0f * 3.14159265358979323846f * 50.0f * (float)i / (float)PHM_VIB_FS_HZ);
    }
}

int main(void)
{
    phm_app_t app;
    phm_board_t board;
    phm_flash_t fl;
    static float x[PHM_VIB_FRAME_LEN];
    uint16_t i;
    uint32_t logs_before;

    (void)printf("PHM-32A 业务闭环集成测试\n");

    fl.erase = fake_erase;
    fl.write = fake_write;
    fl.read = fake_read;
    fl.ctx = NULL;
    (void)memset(g_flash, 0xFF, sizeof(g_flash));

    (void)memset(&board, 0, sizeof(board));
    board.di_read = fake_di;
    board.do_write = fake_do;
    board.watchdog_feed = fake_wd;
    board.now_s = fake_now;
    board.flash = &fl;

    phm_app_init(&app, &board, 0u, FAKE_SECTORS);

    /* 10 秒正常运行：0.05 g @ 50 Hz（约 1.1 mm/s），125 帧 */
    feed_sine(x, 0.05f);
    for (i = 0u; i < 125u; i++) {
        g_now = (uint32_t)i;
        phm_app_on_temp(&app, 35.0f);
        phm_app_on_vib_frame(&app, x);
        phm_app_on_scan_tick(&app);
    }
    (void)printf("  正常段: 速度 %.2f mm/s, 状态 %d, 记录 %u 条\n",
                 (double)app.feat.vel_rms_mm_s, (int)app.alarm.state,
                 (unsigned)phm_log_count(&app.log));
    if (app.alarm.state != PHM_ST_NORMAL) {
        (void)printf("  [FAIL] 0.05 g@50Hz（约 1.1 mm/s）不应进入预警\n");
        return 1;
    }
    if ((g_do_image & PHM_DO_ALARM) != 0u) {
        (void)printf("  [FAIL] 正常时 DO1 不应吸合\n");
        return 1;
    }

    /* 切到 0.30 g @ 50 Hz，速度约 6.6 mm/s，超过报警阈值 2.8 */
    logs_before = phm_log_count(&app.log);
    feed_sine(x, 0.30f);
    for (i = 0u; i < 10u; i++) {
        g_now = 200u + i;
        phm_app_on_vib_frame(&app, x);
        phm_app_on_scan_tick(&app);
    }
    (void)printf("  报警段: 速度 %.2f mm/s, 状态 %d, 新增记录 %u 条\n",
                 (double)app.feat.vel_rms_mm_s, (int)app.alarm.state,
                 (unsigned)(phm_log_count(&app.log) - logs_before));
    if (app.alarm.state != PHM_ST_ALARM) {
        (void)printf("  [FAIL] 0.30 g@50Hz（约 6.6 mm/s）应进入报警\n");
        return 1;
    }
    if ((g_do_image & PHM_DO_ALARM) == 0u) {
        (void)printf("  [FAIL] 报警时 DO1 应吸合\n");
        return 1;
    }
    if (phm_log_count(&app.log) == logs_before) {
        (void)printf("  [FAIL] 报警应写入历史记录\n");
        return 1;
    }

    /* issue #3 F1：ESTOP_N 低有效。DI4(bit3) 读 0 = 急停动作 → 输出全断 */
    g_di = 0x00u;
    phm_app_on_scan_tick(&app);
    if (g_do_image != 0u) {
        (void)printf("  [FAIL] 急停动作（ESTOP_N=0）输出应全断（F1）\n");
        return 1;
    }
    g_di = 0x08u;
    phm_app_on_scan_tick(&app);
    if ((g_do_image & PHM_DO_ALARM) == 0u) {
        (void)printf("  [FAIL] 急停复位后 ALARM 态 DO1 应恢复吸合（F1）\n");
        return 1;
    }
    /* DI 链未就绪（无 di_read 回调）→ 按急停处理，fail-safe */
    app.board.di_read = NULL;
    phm_app_on_scan_tick(&app);
    if (g_do_image != 0u) {
        (void)printf("  [FAIL] DI 链未就绪时应按急停处理（F1）\n");
        return 1;
    }
    app.board.di_read = fake_di;
    phm_app_on_scan_tick(&app);

    /* issue #3 F7：没有新的振动帧时不应喂狗 */
    {
        uint32_t wd0 = g_wd_cnt;
        phm_app_on_scan_tick(&app);
        phm_app_on_scan_tick(&app);
        if (g_wd_cnt != wd0) {
            (void)printf("  [FAIL] 振动帧未前进时不应喂狗（F7）\n");
            return 1;
        }
    }

    /* issue #3 F3：持续报警期间不得每帧写记录；10 s 只写一条限频快照 */
    logs_before = phm_log_count(&app.log);
    for (i = 0u; i < 20u; i++) {
        phm_app_on_vib_frame(&app, x);
        phm_app_on_scan_tick(&app);
    }
    if (phm_log_count(&app.log) != logs_before) {
        (void)printf("  [FAIL] 持续报警 20 帧内不应再写记录（F3）\n");
        return 1;
    }
    for (i = 0u; i < 1000u; i++) {
        phm_app_on_vib_frame(&app, x);
        phm_app_on_scan_tick(&app);
    }
    if (phm_log_count(&app.log) != logs_before + 1u) {
        (void)printf("  [FAIL] 持续报警 10 s 应恰好写一条限频快照（F3）\n");
        return 1;
    }

    /* 长按确认键后状态变 ACK，继电器仍保持（报警未消失） */
    phm_app_on_key(&app, 2u, true);
    if (app.alarm.state != PHM_ST_ACK) {
        (void)printf("  [FAIL] 确认后应为 ACK\n");
        return 1;
    }

    (void)printf("  记录回读: 最新 seq=%u\n", (unsigned)phm_log_count(&app.log));


    /* issue #1 M2/M3：Modbus 写阈值立即进入报警器；CMD 命令处理并自清零 */
    {
        uint8_t req[16], rsp[16];
        uint16_t crc;
        uint32_t n;
        req[0] = PHM_MB_SLAVE_ADDR; req[1] = 0x06u; req[2] = 0u; req[3] = (uint8_t)PHM_REG_TH_TEMP_WARN;
        req[4] = 0u; req[5] = 200u;   /* 20.0 C */
        crc = phm_mb_crc16(req, 6u); req[6] = (uint8_t)(crc & 0xFFu); req[7] = (uint8_t)(crc >> 8);
        n = phm_app_on_modbus(&app, req, 8u, rsp, sizeof(rsp));
        if ((n != 8u) || (app.alarm.th.temp_warn_c < 19.99f)) {
            (void)printf("  [FAIL] Modbus 阈值写入未进入判据（M2）\n");
            return 1;
        }
        /* CMD=2：ACK 状态下清除锁存，且寄存器自清零 */
        req[3] = (uint8_t)PHM_REG_CMD; req[4] = 0u; req[5] = 2u;
        crc = phm_mb_crc16(req, 6u); req[6] = (uint8_t)(crc & 0xFFu); req[7] = (uint8_t)(crc >> 8);
        n = phm_app_on_modbus(&app, req, 8u, rsp, sizeof(rsp));
        if ((n != 8u) || (app.mb.reg[PHM_REG_CMD] != 0u)) {
            (void)printf("  [FAIL] CMD 命令未处理或未清零（M3）\n");
            return 1;
        }

        /* issue #2 N10：阈值写入口的范围与跨寄存器校验（非法回异常 03 并回滚） */
        req[1] = 0x06u; req[3] = (uint8_t)PHM_REG_TH_TEMP_WARN; req[4] = 0x03u; req[5] = 0x84u; /* 900 = 90.0 C >= 报警 85.0 C */
        crc = phm_mb_crc16(req, 6u); req[6] = (uint8_t)(crc & 0xFFu); req[7] = (uint8_t)(crc >> 8);
        n = phm_app_on_modbus(&app, req, 8u, rsp, sizeof(rsp));
        if ((n != 5u) || (rsp[1] != 0x86u) || (rsp[2] != 0x03u) || (app.alarm.th.temp_warn_c > 20.01f) ||
            (app.mb.reg[PHM_REG_TH_TEMP_WARN] != 200u)) {
            (void)printf("  [FAIL] 阈值 warn>=alarm 未被拒收或未回滚（N10）\n");
            return 1;
        }
        req[1] = 0x06u; req[3] = (uint8_t)PHM_REG_TH_VEL_WARN; req[4] = 0u; req[5] = 0u; /* 0 超下限 */
        crc = phm_mb_crc16(req, 6u); req[6] = (uint8_t)(crc & 0xFFu); req[7] = (uint8_t)(crc >> 8);
        n = phm_app_on_modbus(&app, req, 8u, rsp, sizeof(rsp));
        if ((n != 5u) || (rsp[1] != 0x86u) || (rsp[2] != 0x03u) || (app.mb.reg[PHM_REG_TH_VEL_WARN] != 140u)) {
            (void)printf("  [FAIL] 超量程阈值未被拒收（N10）\n");
            return 1;
        }
        {
            /* 0x10 多写：速度预警 300x100 / 报警 200x100 顺序颠倒 */
            uint8_t w[16];
            w[0] = PHM_MB_SLAVE_ADDR; w[1] = 0x10u; w[2] = 0u; w[3] = (uint8_t)PHM_REG_TH_VEL_WARN;
            w[4] = 0u; w[5] = 2u; w[6] = 4u; w[7] = 0x01u; w[8] = 0x2Cu; w[9] = 0x00u; w[10] = 0xC8u;
            crc = phm_mb_crc16(w, 11u); w[11] = (uint8_t)(crc & 0xFFu); w[12] = (uint8_t)(crc >> 8);
            n = phm_app_on_modbus(&app, w, 13u, rsp, sizeof(rsp));
            if ((n != 5u) || (rsp[1] != 0x90u) || (rsp[2] != 0x03u) ||
                (app.mb.reg[PHM_REG_TH_VEL_WARN] != 140u) || (app.mb.reg[PHM_REG_TH_VEL_ALARM] != 280u)) {
                (void)printf("  [FAIL] 0x10 非法阈值组合未被拒收或未回滚（N10）\n");
                return 1;
            }
        }
    }

    (void)printf("结果: 全部通过\n");
    return 0;
}
