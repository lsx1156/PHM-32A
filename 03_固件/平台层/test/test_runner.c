/**
 * @file    test_runner.c
 * @brief   平台层 runner 的 PC 侧集成测试：用假板驱动 10 s 正常→报警→按键确认→Modbus 的整条链路。
 *
 * 目的是证明「调度节拍 → 平台回调 → phm_app 业务 → 记录/DO/Modbus」在没有硬件的 PC 上也是通的。
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "phm_runner.h"

#define FAKE_SECTORS 2u

static uint8_t  g_flash[FAKE_SECTORS * PHM_RECORD_SECTOR];
static uint16_t g_do_image;
static uint32_t g_now_s;
static float    g_temp_c = 35.0f;
static float    g_amp_g = 0.05f;
static uint16_t g_keys;
static uint16_t g_di = 0x08u;   /* bit3 = ESTOP_N = 1（急停未动作），bit2 = DO_EN 回读 = 0（允许输出） */
static bool     g_vib_fail;
static bool     g_keys_fail;
static uint32_t g_wdt_feeds;
static uint32_t g_vib_reads;
static uint32_t g_key_scans;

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
    if ((addr + len) > (uint32_t)sizeof(g_flash)) {
        return false;
    }
    (void)memcpy(&g_flash[addr], buf, len);
    return true;
}

static bool fake_read(void *ctx, uint32_t addr, void *buf, uint32_t len)
{
    (void)ctx;
    if ((addr + len) > (uint32_t)sizeof(g_flash)) {
        return false;
    }
    (void)memcpy(buf, &g_flash[addr], len);
    return true;
}

static void fake_event_set(void *ctx, uint32_t bits) { (void)ctx; (void)bits; }
static void fake_event_wait(void *ctx, uint32_t bits) { (void)ctx; (void)bits; }

static bool fake_vib_read(void *ctx, float *accel_g, uint32_t n)
{
    uint32_t i;
    (void)ctx;
    g_vib_reads++;
    if (g_vib_fail) {
        return false;
    }
    for (i = 0u; i < n; i++) {
        accel_g[i] = g_amp_g * sinf(2.0f * 3.14159265358979323846f * 50.0f *
                                    (float)i / (float)PHM_VIB_FS_HZ);
    }
    return true;
}

static float fake_temp_read(void *ctx)
{
    (void)ctx;
    return g_temp_c;
}

static bool fake_keys_scan(void *ctx, uint16_t *key_mask)
{
    (void)ctx;
    g_key_scans++;
    if (g_keys_fail) {
        return false;
    }
    *key_mask = g_keys;
    return true;
}

static void fake_do_write(void *ctx, uint16_t image)
{
    (void)ctx;
    g_do_image = image;
}

static uint16_t fake_di_read(void *ctx)
{
    (void)ctx;
    return g_di;
}

static uint32_t fake_now_s(void *ctx)
{
    (void)ctx;
    return g_now_s;
}

static void fake_wdt_feed(void *ctx)
{
    (void)ctx;
    g_wdt_feeds++;
}

#define CHECK(cond, msg) do { if (!(cond)) { \
    (void)printf("  [FAIL] %s (line %d)\n", msg, __LINE__); return 1; } } while (0)

int main(void)
{
    phm_runner_t r;
    phm_board_t b;
    phm_flash_t fl;
    uint32_t ms;
    uint32_t logs_before;

    (void)printf("PHM-32A 平台层 runner 集成测试\n");
    (void)memset(g_flash, 0xFF, sizeof(g_flash));
    (void)memset(&b, 0, sizeof(b));
    fl.erase = fake_erase;
    fl.write = fake_write;
    fl.read = fake_read;
    fl.ctx = NULL;
    b.event_set = fake_event_set;
    b.event_wait = fake_event_wait;
    b.vib_read_frame = fake_vib_read;
    b.temp_read_c = fake_temp_read;
    b.keys_scan = fake_keys_scan;
    b.do_write = fake_do_write;
    b.di_read = fake_di_read;
    b.now_s = fake_now_s;
    b.watchdog_feed = fake_wdt_feed;
    b.flash = &fl;

    phm_runner_init(&r, &b, 0u, FAKE_SECTORS);

    /* ---- 阶段 1：10 s 正常运行，1 ms 轮询 ---- */
    for (ms = 0u; ms <= 10000u; ms++) {
        g_now_s = ms / 1000u;
        phm_runner_poll(&r, ms);
    }
    (void)printf("  10 s 正常段: scans=%u vib=%u temp=%u wdt=%u vel=%.2f mm/s state=%d\n",
                 (unsigned)r.scan_ticks, (unsigned)r.vib_frames, (unsigned)r.temp_calls,
                 (unsigned)g_wdt_feeds, (double)r.app.feat.vel_rms_mm_s, (int)r.app.alarm.state);
    CHECK(r.scan_ticks == 1001u, "10 s 内应有 1001 次 10 ms 扫描节拍");
    CHECK(r.vib_frames == 126u, "10 s 内应有 126 帧（80 ms 一帧）");
    CHECK(r.temp_calls == 101u, "10 s 内应有 101 次温度采样（100 ms 一次）");
    CHECK(g_wdt_feeds == 125u, "喂狗只在振动帧前进的扫描节拍：10 s 126 帧对应 125 次");
    CHECK(r.app.alarm.state == PHM_ST_NORMAL, "0.05 g 正常应为 NORMAL");

    /* ---- 阶段 2：加大振幅到 0.30 g，应进入报警 ---- */
    logs_before = phm_log_count(&r.app.log);
    g_amp_g = 0.30f;
    for (; ms <= 12000u; ms++) {
        g_now_s = ms / 1000u;
        phm_runner_poll(&r, ms);
    }
    (void)printf("  0.30 g 段: state=%d vel=%.2f mm/s do=0x%04x logs=%u\n",
                 (int)r.app.alarm.state, (double)r.app.feat.vel_rms_mm_s,
                 (unsigned)g_do_image, (unsigned)phm_log_count(&r.app.log));
    CHECK(r.app.alarm.state == PHM_ST_ALARM, "0.30 g 应进入 ALARM");
    CHECK((g_do_image & PHM_DO_ALARM) != 0u, "报警时 DO1 应吸合");
    CHECK(phm_log_count(&r.app.log) > logs_before, "报警应写入历史记录");

    /* ---- 阶段 3：长按确认键（位 2）2 s → ACK ---- */
    g_keys = (uint16_t)(1u << 2);
    for (; ms <= 14200u; ms++) {
        g_now_s = ms / 1000u;
        phm_runner_poll(&r, ms);
    }
    g_keys = 0u;
    for (; ms <= 14300u; ms++) {
        g_now_s = ms / 1000u;
        phm_runner_poll(&r, ms);
    }
    (void)printf("  长按确认后: state=%d key_events=%u\n",
                 (int)r.app.alarm.state, (unsigned)r.key_events);
    CHECK(r.app.alarm.state == PHM_ST_ACK, "长按确认后应为 ACK");
    CHECK(r.key_events == 1u, "应只报一次长按事件");

    /* ---- 阶段 4：Modbus 写阈值 + CMD 清锁存（走 runner 入口） ---- */
    {
        uint8_t req[16], rsp[16];
        uint16_t crc;
        uint32_t n;

        req[0] = PHM_MB_SLAVE_ADDR; req[1] = 0x06u; req[2] = 0u;
        req[3] = (uint8_t)PHM_REG_TH_TEMP_WARN;
        req[4] = 0u; req[5] = 200u;   /* 20.0 C */
        crc = phm_mb_crc16(req, 6u);
        req[6] = (uint8_t)(crc & 0xFFu);
        req[7] = (uint8_t)(crc >> 8);
        n = phm_runner_modbus(&r, req, 8u, rsp, sizeof(rsp));
        CHECK(n == 8u, "Modbus 写阈值应返回 8 字节");
        CHECK(r.app.alarm.th.temp_warn_c > 19.99f && r.app.alarm.th.temp_warn_c < 20.01f, "写入阈值应生效（20.0 C）");

        req[3] = (uint8_t)PHM_REG_CMD; req[4] = 0u; req[5] = 2u;
        crc = phm_mb_crc16(req, 6u);
        req[6] = (uint8_t)(crc & 0xFFu);
        req[7] = (uint8_t)(crc >> 8);
        n = phm_runner_modbus(&r, req, 8u, rsp, sizeof(rsp));
        CHECK(n == 8u, "Modbus CMD 应返回 8 字节");
        CHECK(r.app.mb.reg[PHM_REG_CMD] == 0u, "CMD 寄存器应自清零");
    }

    /* ---- 阶段 5：节拍追补 & 读不到数据不阻塞 ---- */
    {
        uint32_t before = r.scan_ticks;
        g_vib_fail = true;
        uint32_t vf = r.vib_frames;
        uint32_t vc = r.vib_calls;
        uint32_t wdt_before = g_wdt_feeds;
        ms += 100u;                       /* 模拟被高优先级中断 100 ms：应追补 10 拍 */
        g_now_s = ms / 1000u;
        phm_runner_poll(&r, ms);
        (void)printf("  追补: +%u 拍（期望 10）; vib_calls +%u frames +%u wdt +%u\n",
                     (unsigned)(r.scan_ticks - before), (unsigned)(r.vib_calls - vc),
                     (unsigned)(r.vib_frames - vf), (unsigned)(g_wdt_feeds - wdt_before));
        CHECK(r.scan_ticks - before == 10u, "跳 100 ms 应追补 10 次扫描");
        CHECK(g_wdt_feeds == wdt_before, "振动读帧失败、没有新帧时不应喂狗");
        CHECK(r.vib_frames == vf, "读帧失败不应增加成功帧数");
        CHECK(r.vib_calls > vc, "读帧失败也应计一次尝试");
        g_vib_fail = false;
        g_keys_fail = true;
        before = r.key_events;
        phm_runner_poll(&r, ms + 10u);
        CHECK(r.key_events == before, "按键扫描失败不应产生事件");
        g_keys_fail = false;
    }

    (void)printf("  结果: 全部通过（scans=%u vib=%u temp=%u）\n",
                 (unsigned)r.scan_ticks, (unsigned)r.vib_frames, (unsigned)r.temp_calls);
    return 0;
}
