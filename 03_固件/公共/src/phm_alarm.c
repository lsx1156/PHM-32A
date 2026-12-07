/**
 * @file    phm_alarm.c
 * @brief   三层判据与报警状态机实现。
 */
#include "phm_alarm.h"

#include <string.h>

void phm_alarm_init(phm_alarm_t *a, const phm_thresh_t *th)
{
    (void)memset(a, 0, sizeof(*a));
    a->state = PHM_ST_NORMAL;
    /* 阈值来自 phm_config.h 的编译期定义；运行期改动走 Modbus 寄存器表，
       此处保留形参以便将来按机型下发阈值表。 */
    (void)th;
}

/* 最小二乘斜率，单位：摄氏度/分钟。采样间隔为 1/PHM_TEMP_FS_HZ 秒 */
static float slope_c_per_min(const phm_alarm_t *a)
{
    float n = (float)a->temp_cnt;
    float sx = 0.0f;
    float sy = 0.0f;
    float sxx = 0.0f;
    float sxy = 0.0f;
    float den;
    uint32_t i;

    if (a->temp_cnt < 4u) {
        return 0.0f;
    }
    for (i = 0u; i < a->temp_cnt; i++) {
        float x = (float)i;
        float y = a->temp_hist[i];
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

    if (feat->vel_rms_mm_s >= PHM_VEL_ALARM_MM_S) {
        code |= PHM_CODE_VEL_ALARM;
        alarm = true;
    } else if (feat->vel_rms_mm_s >= PHM_VEL_WARN_MM_S) {
        code |= PHM_CODE_VEL_WARN;
        warn = true;
    }
    if (feat->peak_g >= PHM_ACC_ALARM_G) {
        code |= PHM_CODE_ACC_ALARM;
        alarm = true;
    } else if (feat->peak_g >= PHM_ACC_WARN_G) {
        code |= PHM_CODE_ACC_WARN;
        warn = true;
    }
    if (temp_c >= PHM_TEMP_ALARM_C) {
        code |= PHM_CODE_TEMP_ALARM;
        alarm = true;
    } else if (temp_c >= PHM_TEMP_WARN_C) {
        code |= PHM_CODE_TEMP_WARN;
        warn = true;
    }
    if (trend >= PHM_TREND_WARN_C_PER_MIN) {
        code |= PHM_CODE_TREND_WARN;
        warn = true;
    }

    if (alarm) {
        if (a->cnt_alarm < 255u) {
            a->cnt_alarm++;
        }
    } else if (feat->vel_rms_mm_s < (PHM_VEL_ALARM_MM_S * PHM_ALARM_HYST)) {
        a->cnt_alarm = 0u;
    }

    if (warn) {
        if (a->cnt_warn < 255u) {
            a->cnt_warn++;
        }
    } else if (feat->vel_rms_mm_s < (PHM_VEL_WARN_MM_S * PHM_ALARM_HYST)) {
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
