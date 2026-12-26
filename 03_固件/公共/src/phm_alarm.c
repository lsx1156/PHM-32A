/**
 * @file    phm_alarm.c
 * @brief   三层判据与报警状态机实现。
 */
#include "phm_alarm.h"

#include <string.h>

void phm_thresh_defaults(phm_thresh_t *th)
{
    if (th == NULL) {
        return;
    }
    th->vel_warn_mm_s = PHM_VEL_WARN_MM_S;
    th->vel_alarm_mm_s = PHM_VEL_ALARM_MM_S;
    th->acc_warn_g = PHM_ACC_WARN_G;
    th->acc_alarm_g = PHM_ACC_ALARM_G;
    th->temp_warn_c = PHM_TEMP_WARN_C;
    th->temp_alarm_c = PHM_TEMP_ALARM_C;
    th->trend_warn_c_per_min = PHM_TREND_WARN_C_PER_MIN;
}

void phm_alarm_init(phm_alarm_t *a, const phm_thresh_t *th)
{
    (void)memset(a, 0, sizeof(*a));
    a->state = PHM_ST_NORMAL;
    if (th != NULL) {
        a->th = *th;
    } else {
        phm_thresh_defaults(&a->th);
    }
}

/* 最小二乘斜率，单位：摄氏度/分钟。采样间隔为 1/PHM_TEMP_FS_HZ 秒。
 * temp_hist 是环形缓冲：最老的样本在 temp_idx - temp_cnt 处（模窗口长），
 * 必须按时间先后遍历。若直接按下标 0..cnt-1 取值，回绕后数组是旋转序列，
 * 拟合斜率会系统性偏小（实测约 0.81 倍）乃至漏报。 */
static float slope_c_per_min(const phm_alarm_t *a)
{
    float n = (float)a->temp_cnt;
    float sx = 0.0f;
    float sy = 0.0f;
    float sxx = 0.0f;
    float sxy = 0.0f;
    float den;
    uint32_t i;
    uint32_t start;

    if (a->temp_cnt < 4u) {
        return 0.0f;
    }
    start = ((uint32_t)a->temp_idx + PHM_TREND_WIN - (uint32_t)a->temp_cnt) % PHM_TREND_WIN;
    for (i = 0u; i < a->temp_cnt; i++) {
        float x = (float)i;
        float y = a->temp_hist[(start + i) % PHM_TREND_WIN];
        sx += x;
        sy += y;
        sxx += x * x;
        sxy += x * y;
    }
    den = n * sxx - sx * sx;
    if (den <= 1e-6f) {
        return 0.0f;
    }
    return ((n * sxy - sx * sy) / den) * (float)PHM_TEMP_FS_HZ * 60.0f;
}

float phm_alarm_trend(const phm_alarm_t *a)
{
    return slope_c_per_min(a);
}

static void temp_push(phm_alarm_t *a, float temp_c)
{
    a->temp_hist[a->temp_idx] = temp_c;
    a->temp_idx = (uint8_t)((a->temp_idx + 1u) % PHM_TREND_WIN);
    if (a->temp_cnt < PHM_TREND_WIN) {
        a->temp_cnt++;
    }
}

phm_state_t phm_alarm_update(phm_alarm_t *a, const phm_feat_t *feat, float temp_c)
{
    uint8_t code = 0u;
    bool warn = false;
    bool alarm = false;
    float trend;

    temp_push(a, temp_c);
    trend = slope_c_per_min(a);

    /* 所有比较都用 a->th（运行期阈值）：业务层把 Modbus 寄存器表反序列化后
     * 写进这里，因此寄存器表是唯一真源，写阈值立刻参与判据。 */
    if (feat->vel_rms_mm_s >= a->th.vel_alarm_mm_s) {
        code |= PHM_CODE_VEL_ALARM;
        alarm = true;
    } else if (feat->vel_rms_mm_s >= a->th.vel_warn_mm_s) {
        code |= PHM_CODE_VEL_WARN;
        warn = true;
    }
    if (feat->peak_g >= a->th.acc_alarm_g) {
        code |= PHM_CODE_ACC_ALARM;
        alarm = true;
    } else if (feat->peak_g >= a->th.acc_warn_g) {
        code |= PHM_CODE_ACC_WARN;
        warn = true;
    }
    if (temp_c >= a->th.temp_alarm_c) {
        code |= PHM_CODE_TEMP_ALARM;
        alarm = true;
    } else if (temp_c >= a->th.temp_warn_c) {
        code |= PHM_CODE_TEMP_WARN;
        warn = true;
    }
    if (trend >= a->th.trend_warn_c_per_min) {
        code |= PHM_CODE_TREND_WARN;
        warn = true;
    }

    if (alarm) {
        if (a->cnt_alarm < 255u) {
            a->cnt_alarm++;
        }
    } else if (feat->vel_rms_mm_s < (a->th.vel_alarm_mm_s * PHM_ALARM_HYST)) {
        a->cnt_alarm = 0u;
    }

    if (warn) {
        if (a->cnt_warn < 255u) {
            a->cnt_warn++;
        }
    } else if (feat->vel_rms_mm_s < (a->th.vel_warn_mm_s * PHM_ALARM_HYST)) {
        a->cnt_warn = 0u;
    }

    if ((a->cnt_alarm >= PHM_ALARM_DEBOUNCE_N) && !a->latched) {
        a->latched = true;
        a->events++;
        a->state = PHM_ST_ALARM;
    } else if ((a->state != PHM_ST_ALARM) && (a->state != PHM_ST_ACK)) {
        if (a->cnt_warn >= PHM_ALARM_DEBOUNCE_N) {
            a->state = PHM_ST_WARNING;
        } else if ((a->cnt_warn == 0u) && (a->cnt_alarm == 0u)) {
            a->state = PHM_ST_NORMAL;
        }
    }

    /* 条件消失后：ACK 与 ALARM 都回到 NORMAL */
    if ((a->state == PHM_ST_ALARM) || (a->state == PHM_ST_ACK)) {
        if (!alarm && !warn) {
            a->latched = false;
            a->state = PHM_ST_NORMAL;
        }
    }

    a->code = code;
    return a->state;
}

bool phm_alarm_ack(phm_alarm_t *a)
{
    if (a->state != PHM_ST_ALARM) {
        return false;
    }
    a->state = PHM_ST_ACK;
    return true;
}
