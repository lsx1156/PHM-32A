/**
 * @file    phm_dsp.c
 * @brief   振动帧特征提取实现（基 2 FFT，静态内存，无动态分配）。
 */
#include "phm_dsp.h"

#include <math.h>
#include <string.h>

#define N       PHM_VIB_FRAME_LEN
#define N_HALF  (N / 2u)

/* Hann 窗的相干增益为 0.5，幅度还原系数 = 2 / (N * 0.5) = 4 / N */
#define AMP_SCALE  (4.0f / (float)N)

static float s_win[N];
static float s_re[N];
static float s_im[N];
static float s_mag[N_HALF];
static float s_tw_re[N_HALF];   /* exp(-j*2*pi*k/N)，k in [0, N/2) */
static float s_tw_im[N_HALF];
static uint8_t s_inited;

static void fft_bitrev(float *re, float *im)
{
    uint32_t j = 0u;
    uint32_t i;

    for (i = 1u; i < N; i++) {
        uint32_t bit = N >> 1;
        while ((j & bit) != 0u) {
            j &= ~bit;
            bit >>= 1;
        }
        j |= bit;
        if (i < j) {
            float t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
}

static void fft_radix2(float *re, float *im)
{
    uint32_t len;

    fft_bitrev(re, im);
    for (len = 2u; len <= N; len <<= 1) {
        uint32_t half = len >> 1;
        uint32_t step = N / len;
        uint32_t i;
        for (i = 0u; i < N; i += len) {
            uint32_t k;
            for (k = 0u; k < half; k++) {
                float w_re = s_tw_re[k * step];
                float w_im = s_tw_im[k * step];
                float xr = re[i + k + half] * w_re - im[i + k + half] * w_im;
                float xi = re[i + k + half] * w_im + im[i + k + half] * w_re;
                re[i + k + half] = re[i + k] - xr;
                im[i + k + half] = im[i + k] - xi;
                re[i + k] += xr;
                im[i + k] += xi;
            }
        }
    }
}

void phm_dsp_init(void)
{
    uint32_t i;

    if (s_inited != 0u) {
        return;
    }
    for (i = 0u; i < N; i++) {
        /* Hann 窗，N-1 为分母保证首尾为 0 */
        s_win[i] = 0.5f - 0.5f * cosf(2.0f * 3.14159265358979323846f * (float)i / (float)(N - 1u));
    }
    for (i = 0u; i < N_HALF; i++) {
        float ang = -2.0f * 3.14159265358979323846f * (float)i / (float)N;
        s_tw_re[i] = cosf(ang);
        s_tw_im[i] = sinf(ang);
    }
    s_inited = 1u;
}

void phm_dsp_spectrum(const float *accel_g, float *mag_out)
{
    uint32_t i;

    phm_dsp_init();
    for (i = 0u; i < N; i++) {
        s_re[i] = accel_g[i] * s_win[i];
        s_im[i] = 0.0f;
    }
    fft_radix2(s_re, s_im);
    for (i = 0u; i < N_HALF; i++) {
        s_mag[i] = AMP_SCALE * sqrtf(s_re[i] * s_re[i] + s_im[i] * s_im[i]);
    }
    if (mag_out != NULL) {
        (void)memcpy(mag_out, s_mag, sizeof(float) * N_HALF);
    }
}

static float band_rms_mm_s(float f_lo, float f_hi)
{
    float acc = 0.0f;
    uint32_t k;

    for (k = 1u; k < N_HALF; k++) {
        float f = ((float)k * (float)PHM_VIB_FS_HZ) / (float)N;
        if ((f >= f_lo) && (f <= f_hi)) {
            /* 加速度(g) -> m/s^2 -> 速度(m/s) -> mm/s */
            float a_mps2 = s_mag[k] * PHM_VIB_G_TO_MPS2;
            float v_mm_s = (a_mps2 / (2.0f * 3.14159265358979323846f * f)) * 1000.0f;
            acc += v_mm_s * v_mm_s;
        }
    }
    /* Hann 窗的等效噪声带宽为 1.5 个谱线：带内平方和除以 2（正弦有效值）再
       除以 1.5，即除以 3。独立数值复核（issue #2 N9）的口径：
         - 纯音（落在谱线上）：读数比 1.000–1.007，等价于精确；
         - 带限白噪声：64 帧平均读数比 0.949 ± 0.211（单帧涨落来自卡方统计，
           -5% 是系统偏差，在阈值裕度内）。 */
    return sqrtf(acc / 3.0f);
}

void phm_dsp_features(const float *accel_g, phm_feat_t *out)
{
    float sum = 0.0f;
    float sum2 = 0.0f;
    float sum4 = 0.0f;
    float mean;
    float peak = 0.0f;
    float best = 0.0f;
    uint32_t i;
    uint32_t best_k = 1u;

    if ((accel_g == NULL) || (out == NULL)) {
        return;
    }
    phm_dsp_init();

    for (i = 0u; i < N; i++) {
        float x = accel_g[i];
        sum += x;
        if (fabsf(x) > peak) {
            peak = fabsf(x);
        }
    }
    mean = sum / (float)N;
    for (i = 0u; i < N; i++) {
        float d = accel_g[i] - mean;
        sum2 += d * d;
        sum4 += d * d * d * d;
    }
    out->rms_g = sqrtf(sum2 / (float)N);
    out->peak_g = peak;
    out->crest = (out->rms_g > 1e-6f) ? (peak / out->rms_g) : 0.0f;
    out->kurtosis = (sum2 > 1e-12f) ? ((sum4 / (float)N) / ((sum2 / (float)N) * (sum2 / (float)N))) : 0.0f;

    phm_dsp_spectrum(accel_g, NULL);

    for (i = 1u; i < N_HALF; i++) {
        float f = ((float)i * (float)PHM_VIB_FS_HZ) / (float)N;
        if ((f >= 10.0f) && (f <= (float)PHM_VIB_ANALOG_BW_HZ)) {
            if (s_mag[i] > best) {
                best = s_mag[i];
                best_k = i;
            }
        }
    }
    out->dom_bin = (uint16_t)best_k;
    out->dom_hz = ((float)best_k * (float)PHM_VIB_FS_HZ) / (float)N;

    out->vel_rms_mm_s = band_rms_mm_s(10.0f, 1000.0f);
    out->vel_band_lo = band_rms_mm_s(10.0f, 100.0f);
    out->vel_band_mid = band_rms_mm_s(100.0f, 500.0f);
    out->vel_band_hi = band_rms_mm_s(500.0f, 1000.0f);
}
