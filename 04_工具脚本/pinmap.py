# -*- coding: utf-8 -*-
"""PHM-32A 引脚分配的唯一权威表（V0.9）。

V0.8 之前把显示屏与 ADXL345 分别放在 SPI0 的两组引脚上（0-3 与 16-19），
这在电气上不成立：RP2350 的一个 SPI 实例只有一组输入/输出通路，
同一时刻只能选一组引脚（PERI 的 FUNCSEL 也要落到那一组）。
所以按"一个 SPI 实例 = 一组引脚、多从机靠独立片选"重排：
    SPI0：显示屏，0-3
    SPI1：ADXL345 + ADS1220 + MCP2515 共享，8/10/11，片选各自用普通 GPIO
    UART0：隔离 RS485，28/29
修改流程：改本文件 -> python check_pins.py -> build_all.py -> git commit
"""

# (GPIO, 网络名, 方向, 用途)
PINS = [
    (0,  "LCD_MISO",   "in",  "SPI0 RX"),
    (1,  "LCD_CS",     "out", "SPI0 CSN"),
    (2,  "LCD_SCK",    "out", "SPI0 SCK"),
    (3,  "LCD_MOSI",   "out", "SPI0 TX"),
    (4,  "LCD_DC",     "out", "数据/命令选择"),
    (5,  "LCD_RST",    "out", "屏复位"),
    (6,  "BL_PWM",     "out", "背光调光 PWM3A"),
    (8,  "SPI1_MISO",  "in",  "SPI1 RX，ADXL345/ADS1220/MCP2515 共用"),
    (9,  "ADXL_CS",    "out", "ADXL345 片选"),
    (10, "SPI1_SCK",   "out", "SPI1 SCK"),
    (11, "SPI1_MOSI",  "out", "SPI1 TX"),
    (12, "ADC_CS",     "out", "ADS1220 片选，经 ISO7741 至模拟板"),
    (13, "CAN_CS",     "out", "MCP2515 片选"),
    (14, "ADXL_INT",   "in",  "ADXL345 数据就绪"),
    (15, "ADC_DRDY",   "in",  "ADS1220 转换完成，经 ISO7741"),
    (16, "CAN_INT",    "in",  "MCP2515 中断"),
    (27, "RS485_DE",   "out", "RS485 收发使能"),
    (28, "UART0_TX",   "out", "UART0 TX -> ADM2483 DI"),
    (29, "UART0_RX",   "in",  "UART0 RX <- ADM2483 RO"),
    (30, "DO_SER",     "out", "74HC595 串行数据"),
    (31, "DO_SRCLK",   "out", "74HC595 移位时钟"),
    (32, "DO_RCLK",    "out", "74HC595 锁存时钟"),
    (33, "DO_EN",      "out", "74HC595 /OE，低有效"),
    (34, "DI_PL_N",    "out", "74HC165 并行装载"),
    (35, "DI_CP",      "out", "74HC165 移位时钟"),
    (36, "DI_Q7",      "in",  "74HC165 串行输出"),
    (42, "BUZZ_DRV",   "out", "蜂鸣器驱动"),
    (43, "SENSE_24V",  "ain", "ADC3，24 V 母线检测"),
]

# RP2350 管脚复用表（官方手册 Table 1115，与 Zephyr pinctrl 同一张）
LEGAL = {
    "SPI0_RX":  {0, 4, 16, 20},
    "SPI0_CSN": {1, 5, 17, 21},
    "SPI0_SCK": {2, 6, 18, 22},
    "SPI0_TX":  {3, 7, 19, 23},
    "SPI1_RX":  {8, 12, 24, 28},
    "SPI1_CSN": {9, 13, 25, 29},
    "SPI1_SCK": {10, 14, 26},
    "SPI1_TX":  {11, 15, 27},
    "UART0_TX": {0, 12, 16, 28},
    "UART0_RX": {1, 13, 17, 29},
    "UART1_TX": {4, 8, 20, 24},
    "UART1_RX": {5, 9, 21, 25},
}

# 只有真正接在硬件功能脚上的网络才需要校验复用；
# 普通 GPIO 片选/中断不受此表约束。
REQUIRED = {
    "LCD_MISO": "SPI0_RX",
    "LCD_CS": "SPI0_CSN",
    "LCD_SCK": "SPI0_SCK",
    "LCD_MOSI": "SPI0_TX",
    "SPI1_MISO": "SPI1_RX",
    "SPI1_SCK": "SPI1_SCK",
    "SPI1_MOSI": "SPI1_TX",
    "UART0_TX": "UART0_TX",
    "UART0_RX": "UART0_RX",
}

ADC_BASE = 40

USED = {p[0] for p in PINS}
FREE = [g for g in range(48) if g not in USED]
