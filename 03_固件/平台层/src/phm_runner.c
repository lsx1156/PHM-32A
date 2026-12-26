/**
 * @file    phm_runner.c
 * @brief   平台层调度器：把毫秒时基变成 phm_app 的三个入口调用 + 按键长按。
 */
#include "phm_runner.h"

#include <string.h>

#define PHM_RUNNER_SCAN_PERIOD_MS  10u
#define PHM_RUNNER_TEMP_PERIOD_MS  100u
#define PHM_RUNNER_CATCHUP_LIMIT   2000u   /* 落后超过 2 s 就重新对齐，不追补 */

static void runner_keys(phm_runner_t *r, uint32_t now_ms)
{
    const phm_board_t *b = &r->app.board;
    uint16_t mask = 0u;
    uint16_t i;

    if (b->keys_scan == NULL) {
        return;
    }
    if (!b->keys_scan(b->ctx, &mask)) {
        return;   /* 扫描失败：本拍不动按键状态，不阻塞 */
    }

    for (i = 0u; i < PHM_RUNNER_KEY_BITS; i++) {
        bool down = ((mask >> i) & 1u) != 0u;
        bool was_down = ((r->key_mask >> i) & 1u) != 0u;

        if (down && !was_down) {
            r->key_press_ms[i] = now_ms;
            r->key_reported[i] = false;
        }
        if (down && !r->key_reported[i] &&
            ((uint32_t)(now_ms - r->key_press_ms[i]) >= PHM_RUNNER_KEY_LONG_MS)) {
            r->key_reported[i] = true;
            r->key_events++;
            phm_app_on_key(&r->app, (uint8_t)i, true);
        }
    }
    r->key_mask = mask;
    r->key_used = true;
}

static void runner_advance(uint32_t *next_ms, uint32_t period, uint32_t now_ms)
{
    if ((uint32_t)(now_ms - *next_ms) > PHM_RUNNER_CATCHUP_LIMIT) {
        *next_ms = now_ms + period;   /* 长时间没被调度：重新对齐，不追补 */
        return;
    }
    *next_ms += period;
}

void phm_runner_init(phm_runner_t *r, const phm_board_t *board,
                     uint32_t log_base, uint32_t log_sectors)
{
    (void)memset(r, 0, sizeof(*r));
    phm_app_init(&r->app, board, log_base, log_sectors);
    r->next_scan_ms = 0u;
    r->next_vib_ms = 0u;
    r->next_temp_ms = 0u;
}

void phm_runner_poll(phm_runner_t *r, uint32_t now_ms)
{
    const phm_board_t *b = &r->app.board;
    static float vib_buf[PHM_VIB_FRAME_LEN];

    /* 10 ms 扫描节拍：按截止时刻逐个执行，落后时能追补（上限 2 s） */
    while ((uint32_t)(now_ms - r->next_scan_ms) < 0x80000000u) {
        runner_keys(r, now_ms);
        phm_app_on_scan_tick(&r->app);
        r->scan_ticks++;
        runner_advance(&r->next_scan_ms, PHM_RUNNER_SCAN_PERIOD_MS, now_ms);
    }

    /* 100 ms 温度采样（滑动平均由平台层 temp_read_c 完成） */
    while ((uint32_t)(now_ms - r->next_temp_ms) < 0x80000000u) {
        if (b->temp_read_c != NULL) {
            float t = b->temp_read_c(b->ctx);
            phm_app_on_temp(&r->app, t);
            r->temp_calls++;
        }
        runner_advance(&r->next_temp_ms, PHM_RUNNER_TEMP_PERIOD_MS, now_ms);
    }

    /* 80 ms 振动帧（PHM_VIB_FRAME_PERIOD_MS）：读不到就跳过这一帧 */
    while ((uint32_t)(now_ms - r->next_vib_ms) < 0x80000000u) {
        if (b->vib_read_frame != NULL) {
            r->vib_calls++;
            if (b->vib_read_frame(b->ctx, vib_buf, PHM_VIB_FRAME_LEN)) {
                r->vib_frames++;
                phm_app_on_vib_frame(&r->app, vib_buf);
            }
        }
        runner_advance(&r->next_vib_ms, PHM_VIB_FRAME_PERIOD_MS, now_ms);
    }
}

uint32_t phm_runner_modbus(phm_runner_t *r, const uint8_t *req, uint32_t len,
                           uint8_t *rsp, uint32_t cap)
{
    return phm_app_on_modbus(&r->app, req, len, rsp, cap);
}
