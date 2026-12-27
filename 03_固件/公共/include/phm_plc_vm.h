/**
 * @file    phm_plc_vm.h
 * @brief   附加逻辑虚拟机（PHM-IL v1.0）——主机可测的纯逻辑解释器。
 *
 * 依据《PHM-32A_PLC程序在线下载_设计方案 V1.1》§2：
 *   - 固定 10 ms 扫描周期由调用方保证；VM 不读时钟、不访问硬件、不做边界校验以外的假设。
 *   - 位逻辑：LD / LDN / AND / ANDN / OR / ORN 读触点，结果进 acc（1 位，跨帧保持）。
 *   - OUT / SET / RST 只写 M0..M63 或 Y3（0x0103）；Y0..Y2、X、S、T、C 静态拒绝。
 *   - TON / CTU 的序号 n = 0..7，预设值 K = 低 16 位（0 合法）。
 *   - T/C 触点：Tn = 0x0400+n（TON 完成），Cn = 0x0500+n（CTU 完成）。
 *   - 写 Y3 就是 DO4 = 附加继电器；DO1..DO3 由基础联锁独占，VM 永远碰不到。
 *
 * 本文件不依赖 HAL / Zephyr，可在主机单测与目标端共用。
 */
#ifndef PHM_PLC_VM_H
#define PHM_PLC_VM_H

#include <stdint.h>
#include <stdbool.h>

#include "phm_prog_img.h"

#define PHM_VM_TIMER_COUNT       8u
#define PHM_VM_COUNTER_COUNT     8u

/** 接通延时定时器 T0..T7（单位：扫描周期，10 ms/拍） */
typedef struct {
    uint16_t preset;     /* K：延时拍数 */
    uint16_t elapsed;    /* 已累计拍数（饱和在 preset 之上不再增长） */
    uint8_t  done;       /* elapsed >= preset */
} phm_vm_ton_t;

/** 加计数器 C0..C7（4096? 不，16 位无符号，计数 0..65535） */
typedef struct {
    uint16_t preset;     /* K */
    uint16_t count;      /* 当前计数值 */
    uint8_t  done;       /* count >= preset */
    uint8_t  prev;       /* 上一帧 acc，用于上升沿 */
} phm_vm_ctu_t;

/** 虚拟机实例（约 300 字节；可静态分配） */
typedef struct {
    const uint8_t *code;     /* 指向镜像头之后的指令区（调用方持有镜像生命周期） */
    uint32_t code_len;       /* 指令条数 */
    uint8_t  loaded;         /* 已载入合法程序 */
    uint8_t  fault;          /* 运行期遇到非法指令/越界 → 置 1，Y3 强制 0 */
    uint8_t  acc;            /* 位累加器，跨帧保持 */
    uint16_t x_image;        /* X0..X15 输入映像 */
    uint16_t y_base;         /* 基础联锁输出映像（只读 Y0..Y2） */
    uint8_t  s_image;        /* S0..S7 系统位 */
    uint16_t y_image;        /* 运行后 Y 映像（bit3 = 附加 Y3） */
    uint64_t m;              /* M0..M63 内部保持位，跨帧保持 */
    phm_vm_ton_t t[PHM_VM_TIMER_COUNT];
    phm_vm_ctu_t c[PHM_VM_COUNTER_COUNT];
} phm_vm_t;

/** 上电清零所有状态（未载入程序） */
void phm_vm_init(phm_vm_t *vm);

/**
 * STOP → RUN 边沿调用：清 acc、M、T、C、Y3、fault，保留已载入的程序。
 * 写 Y3 的“断电保持/复电续跑”不在本期范围：每次 STOP 复位都清。
 */
void phm_vm_reset(phm_vm_t *vm);

/**
 * 载入并校验镜像（调 phm_prog_validate）。
 * @return PHM_PROG_OK；失败返回 4/5/6/7，且 vm 原有状态与已载入程序保持不变。
 */
uint32_t phm_vm_load(phm_vm_t *vm, const uint8_t *image, uint32_t len);

/**
 * 执行一帧附加逻辑（应每 10 ms 调用一次）。
 * @param vm         虚拟机
 * @param x_image    X 区输入映像（X0..X3 = DI0..DI3）
 * @param s_image    S 区系统位（S0..S7，定义见方案表 2-1）
 * @param y_base     基础联锁输出映像（只取 bit0..bit2 作为只读 Y0..Y2）
 * @return 合并后的 Y 映像：bit0..2 固定等于 y_base bit0..2；bit3 = 附加逻辑 Y3。
 *         未载入程序时 bit3 = 0；fault 后 bit3 = 0。
 */
uint16_t phm_vm_scan(phm_vm_t *vm, uint16_t x_image, uint8_t s_image, uint16_t y_base);

#endif /* PHM_PLC_VM_H */
