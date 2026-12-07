/**
 * @file    phm_dsp.h
 * @brief   振动帧特征提取：时域统计量与 0-1.6 kHz 速度谱。
 *
 * 频域量按 ISO 20816-3 的口径换算为速度有效值（mm/s）：
 *   加速度谱 A(f)[m/s^2] -> 速度谱 V(f) = A(f) / (2*pi*f) [m/s]
 * 频率低于 10 Hz 的分量不计入，避免积分放大直流与低频漂移。
 */
#ifndef PHM_DSP_H
#define PHM_DSP_H

#include <stdint.h>

#include "phm_config.h"

typedef struct {
    float rms_g;            /* 加速度有效值 */
    float peak_g;           /* 加速度峰值 */
    float crest;            /* 峰值因子 = peak / rms */
    float kurtosis;         /* 峭度，正弦约 1.5，高斯噪声约 3 */
    float vel_rms_mm_s;     /* 10-1000 Hz 速度有效值，对应指标 3 的振动烈度 */
    float vel_band_lo;      /* 10-100 Hz 速度有效值 */
    float vel_band_mid;     /* 100-500 Hz */
    float vel_band_hi;      /* 500-1000 Hz */
    float dom_hz;           /* 主频 */
    uint16_t dom_bin;       /* 主频所在谱线 */
} phm_feat_t;

/* 初始化窗函数与旋转因子，只调用一次 */
void phm_dsp_init(void);

/**
 * 计算一帧特征。
 * @param accel_g 长度必须为 PHM_VIB_FRAME_LEN 的加速度序列（单位 g）
 * @param out     输出特征
 */
void phm_dsp_features(const float *accel_g, phm_feat_t *out);

/* 供离线分析/单元测试：单边幅度谱，长度 n/2 */
void phm_dsp_spectrum(const float *accel_g, float *mag_out);

#endif /* PHM_DSP_H */
