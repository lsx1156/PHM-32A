/**
 * @file    phm_app.c
 * @brief   业务编排实现。
 */
#include "phm_app.h"

#include <string.h>

/* F3：持续越限期间限频写报警快照，10 ms 扫描节拍下 1000 次 = 10 s 一条 */
#define PHM_RECORD_PERIOD_SCANS  1000u

/* N10：阈值寄存器的合法范围（定标与 phm_modbus.h 一致：速度/加速度 x100，
 * 温度 x10）。超量程的阈值会让判据永不动作或永远动作，必须在写入口拒掉。 */
#define PHM_TH_VEL_WARN_MAX   1000u   /* 10.00 mm/s */
#define PHM_TH_VEL_ALARM_MAX  3000u   /* 30.00 mm/s */
#define PHM_TH_ACC_WARN_MAX   1000u   /* 10.00 g */
#define PHM_TH_ACC_ALARM_MAX  3000u   /* 30.00 g */
#define PHM_TH_TEMP_MAX       1500u   /* 150.0 C */

static uint16_t to_u16(float v, float scale, uint16_t max)
{
    float x = v * scale;
    if (x < 0.0f) {
        x = 0.0f;
    }
    if (x > (float)max) {
        x = (float)max;
    }
    return (uint16_t)(x + 0.5f);
}

/* 阈值唯一真源是 Modbus 寄存器表：每次写请求之后把它反序列化进报警器。
 * 寄存器定标：速度/加速度 x100，温度 x10（见 phm_modbus.h）。 */
static void app_load_thresholds(phm_app_t *app)
{
    const uint16_t *r = app->mb.reg;
    phm_thresh_t th;

    th.vel_warn_mm_s = (float)r[PHM_REG_TH_VEL_WARN] / 100.0f;
    th.vel_alarm_mm_s = (float)r[PHM_REG_TH_VEL_ALARM] / 100.0f;
    th.acc_warn_g = (float)r[PHM_REG_TH_ACC_WARN] / 100.0f;
    th.acc_alarm_g = (float)r[PHM_REG_TH_ACC_ALARM] / 100.0f;
    th.temp_warn_c = (float)r[PHM_REG_TH_TEMP_WARN] / 10.0f;
    th.temp_alarm_c = (float)r[PHM_REG_TH_TEMP_ALARM] / 10.0f;
    th.trend_warn_c_per_min = app->alarm.th.trend_warn_c_per_min; /* 趋势阈值无寄存器 */
    app->alarm.th = th;
}

/* N10：阈值表的跨寄存器约束（alarm 必须严格大于 warn）与量程校验。
 * 返回 true 表示可以接受；调用方在 false 时回滚寄存器并回异常码 03。 */
static bool th_regs_valid(const phm_app_t *app)
{
    const uint16_t *r = app->mb.reg;
    uint32_t vw = r[PHM_REG_TH_VEL_WARN];
    uint32_t va = r[PHM_REG_TH_VEL_ALARM];
    uint32_t aw = r[PHM_REG_TH_ACC_WARN];
    uint32_t aa = r[PHM_REG_TH_ACC_ALARM];
    uint32_t tw = r[PHM_REG_TH_TEMP_WARN];
    uint32_t ta = r[PHM_REG_TH_TEMP_ALARM];

    if ((vw < 1u) || (vw > PHM_TH_VEL_WARN_MAX) || (va <= vw) || (va > PHM_TH_VEL_ALARM_MAX)) {
        return false;
    }
    if ((aw < 1u) || (aw > PHM_TH_ACC_WARN_MAX) || (aa <= aw) || (aa > PHM_TH_ACC_ALARM_MAX)) {
        return false;
    }
    if ((tw > PHM_TH_TEMP_MAX) || (ta <= tw) || (ta > PHM_TH_TEMP_MAX)) {
        return false;
    }
    return true;
}

void phm_app_init(phm_app_t *app, const phm_board_t *board, uint32_t log_base, uint32_t log_sectors)
{
    (void)memset(app, 0, sizeof(*app));
    app->board = *board;
    phm_dsp_init();
    phm_alarm_init(&app->alarm, NULL);
    phm_plc_init(&app->plc);
    phm_mb_init(&app->mb, PHM_MB_SLAVE_ADDR);
    app_load_thresholds(app);
    if (board->flash != NULL) {
        (void)phm_log_init(&app->log, board->flash, log_base, log_sectors);
    }
}

void phm_app_sync_regs(phm_app_t *app)
{
    phm_mb_t *mb = &app->mb;
    phm_feat_t *f = &app->feat;

    mb->reg[PHM_REG_STATE] = (uint16_t)app->alarm.state;
    mb->reg[PHM_REG_CODE] = app->alarm.code;
    mb->reg[PHM_REG_VEL] = to_u16(f->vel_rms_mm_s, 100.0f, 60000u);
    mb->reg[PHM_REG_ACC] = to_u16(f->peak_g, 100.0f, 60000u);
    mb->reg[PHM_REG_TEMP] = (uint16_t)(int16_t)(app->temp_c * 10.0f);
    mb->reg[PHM_REG_DOM_HZ] = to_u16(f->dom_hz, 1.0f, 3200u);
    mb->reg[PHM_REG_KURT] = to_u16(f->kurtosis, 100.0f, 60000u);
    mb->reg[PHM_REG_LOG_CNT] = (uint16_t)(phm_log_count(&app->log) & 0xFFFFu);
    mb->reg[PHM_REG_DI] = app->plc.di_image;
    mb->reg[PHM_REG_DO] = app->plc.do_image;
    mb->reg[PHM_REG_SCAN_US] = app->plc.last_scan_us;
}

void phm_app_on_vib_frame(phm_app_t *app, const float *accel_g)
{
    phm_record_t rec;

    phm_dsp_features(accel_g, &app->feat);
    app->vib_frames++;

    (void)phm_alarm_update(&app->alarm, &app->feat, app->temp_c);

    /* F3：报警历史记事件，不记每条采样。只有状态翻转或新报警事件（events 增加）
     * 才落盘；持续越限期间按 10 s 限频记一条快照，避免 12.5 Hz 洪泛冲掉真正的
     * 状态变化记录。 */
    if ((app->alarm.state != (phm_state_t)app->log_last_state) ||
        (app->alarm.events != app->log_last_events) ||
        ((app->alarm.state != PHM_ST_NORMAL) &&
         ((uint32_t)(app->plc.scan_count - app->log_last_scan) >= PHM_RECORD_PERIOD_SCANS))) {
        rec.seq = ++app->seq;
        rec.timestamp = (app->board.now_s != NULL) ? app->board.now_s(app->board.ctx) : app->seq;
        rec.vel_x100 = to_u16(app->feat.vel_rms_mm_s, 100.0f, 60000u);
        rec.acc_x100 = to_u16(app->feat.peak_g, 100.0f, 60000u);
        rec.temp_x10 = (int16_t)(app->temp_c * 10.0f);
        rec.dom_hz = to_u16(app->feat.dom_hz, 1.0f, 3200u);
        rec.kurt_x100 = to_u16(app->feat.kurtosis, 100.0f, 60000u);
        rec.state = (uint8_t)app->alarm.state;
        rec.code = app->alarm.code;
        if (!phm_log_append(&app->log, &rec)) {
            app->dropped_frames++;
        }
        app->log_last_state = (uint8_t)app->alarm.state;
        app->log_last_events = app->alarm.events;
        app->log_last_scan = app->plc.scan_count;
    }
    phm_app_sync_regs(app);
}

void phm_app_on_scan_tick(phm_app_t *app)
{
    bool do_en;
    bool estop;

    if (app->board.di_read != NULL) {
        phm_plc_set_inputs(&app->plc, app->board.di_read(app->board.ctx));
        /* F1：DI4（bit3）= ESTOP_N，急停常闭回读，低有效（读 0 = 急停动作）。
         * 接口定义 V1.1 安全输入约定见 §数字量输入。 */
        estop = ((app->plc.di_image & (1u << 3)) == 0u);
    } else {
        /* DI 链未就绪：按急停处理（fail-safe，输出全断） */
        estop = true;
    }
    /* DI3（bit2）= DO_EN 回读，低有效（读 0 = 输出使能） */
    do_en = ((app->plc.di_image & (1u << 2)) == 0u);

    phm_plc_scan(&app->plc, app->alarm.state, do_en, estop);

    if (app->board.do_write != NULL) {
        app->board.do_write(app->board.ctx, app->plc.do_image);
    }
    if (app->board.watchdog_feed != NULL) {
        /* F7：只有振动采集路径也在前进时才喂狗；vib 挂死时不再无条件喂狗 */
        if (app->vib_frames != app->wd_seen_frames) {
            app->wd_seen_frames = app->vib_frames;
            app->board.watchdog_feed(app->board.ctx);
        }
    }
    phm_app_sync_regs(app);
}

void phm_app_on_temp(phm_app_t *app, float temp_c)
{
    app->temp_c = temp_c;
    phm_app_sync_regs(app);
}

void phm_app_on_key(phm_app_t *app, uint8_t key_code, bool long_press)
{
    if (!long_press) {
        return;
    }
    switch (key_code) {
    case 2u: /* 确认键长按：报警确认 */
        (void)phm_alarm_ack(&app->alarm);
        break;
    case 4u: /* 静音键长按：清除报警锁存，下一次越限重新计事件 */
        if (app->alarm.state == PHM_ST_ACK) {
            app->alarm.latched = false;
        }
        break;
    default:
        break;
    }
    phm_app_sync_regs(app);
}

uint32_t phm_app_on_modbus(phm_app_t *app, const uint8_t *req, uint32_t len,
                           uint8_t *rsp, uint32_t cap)
{
    uint32_t n;
    uint16_t cmd;
    uint16_t saved[6];

    phm_app_sync_regs(app);
    /* N10：先存一份阈值寄存器，写请求若把表写成非法组合则就地回滚 */
    (void)memcpy(saved, &app->mb.reg[PHM_REG_TH_VEL_WARN], sizeof(saved));
    n = phm_mb_handle(&app->mb, req, len, rsp, cap);

    if ((n >= 3u) && ((rsp[1] & 0x80u) == 0u) && ((rsp[1] == 0x06u) || (rsp[1] == 0x10u))) {
        if (!th_regs_valid(app)) {
            (void)memcpy(&app->mb.reg[PHM_REG_TH_VEL_WARN], saved, sizeof(saved));
            n = phm_mb_exception(rsp, cap, rsp[0], rsp[1], 0x03u);
        }
    }

    /* 阈值写入后立即生效：寄存器表就是唯一真源（0x06/0x10 写后重新反序列化） */
    app_load_thresholds(app);

    /* 控制命令：写 1 = 报警确认，2 = 清除报警锁存；处理完清零，一次有效 */
    cmd = app->mb.reg[PHM_REG_CMD];
    if (cmd != 0u) {
        app->mb.reg[PHM_REG_CMD] = 0u;
        if (cmd == 1u) {
            (void)phm_alarm_ack(&app->alarm);
        } else if (cmd == 2u) {
            if (app->alarm.state == PHM_ST_ACK) {
                app->alarm.latched = false;
            }
        }
        phm_app_sync_regs(app);
    }
    return n;
}
