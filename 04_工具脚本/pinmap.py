# -*- coding: utf-8 -*-
"""PHM-32A 引脚分配的唯一权威表。

任何文档、器件树、BOM 都从这里读，不允许各写一份。修改流程：
    改本文件 -> 跑 check_pins.py -> 跑 build_all.py -> git commit
check_pins.py 会核对每个网络名是否落在合法的复用脚上，以及有没有重复占用。
"""

# (GPIO, 网络名, 方向, 用途)
PINS = [
    (0,  "LCD_MISO",   "in",  "SPI0 RX  (第一组)"),
    (1,  "LCD_CS",     "out", "SPI0 CSN (第一组)"),
    (2,  "LCD_SCK",    "out", "SPI0 SCK (第一组)"),
    (3,  "LCD_MOSI",   "out", "SPI0 TX  (第一组)"),
    (4,  "LCD_DC",     "out", "并口/串口数据命令选择"),
    (5,  "LCD_RST",    "out", "屏复位"),
    (6,  "BL_PWM",     "out", "背光调光 PWM3A"),
    (8,  "SPI1_MISO",  "in",  "SPI1 RX  (第一组)，经 ISO7741"),
    (9,  "ADC_CS",     "out", "SPI1 CSN (第一组)，经 ISO7741"),
    (10, "SPI1_SCK",   "out", "SPI1 SCK (第一组)，经 ISO7741"),
    (11, "SPI1_MOSI",  "out", "SPI1 TX  (第一组)，经 ISO7741"),
    (12, "ADC_DRDY",   "in",  "ADS1220 转换完成"),
    (16, "ADXL_MISO",  "in",  "SPI0 RX  (第二组)"),
    (17, "ADXL_CS",    "out", "SPI0 CSN (第二组)"),
    (18, "SPI0_SCK",   "out", "SPI0 SCK (第二组)"),
    (19, "SPI0_MOSI",  "out", "SPI0 TX  (第二组)"),
    (20, "ADXL_INT",   "in",  "ADXL345 中断"),
    (21, "KEY_A0",     "out", "74HC4051 选址 bit0"),
    (22, "KEY_A1",     "out", "74HC4051 选址 bit1"),
    (23, "KEY_A2",     "out", "74HC4051 选址 bit2"),
    (24, "KEY_IN",     "in",  "74HC4051 读回，10k 上拉 + 74HC14"),
    (25, "CAN_CS",     "out", "MCP2515 片选"),
    (26, "CAN_INT",    "in",  "MCP2515 中断"),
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

# RP2350 管脚复用表（官方手册 Table 1115 / Zephyr pinctrl 同一张表）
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

# 网络名 -> 必须满足的复用功能
REQUIRED = {
    "LCD_MISO": "SPI0_RX",
    "LCD_CS": "SPI0_CSN",
    "LCD_SCK": "SPI0_SCK",
    "LCD_MOSI": "SPI0_TX",
    "SPI1_MISO": "SPI1_RX",
    "ADC_CS": "SPI1_CSN",
    "SPI1_SCK": "SPI1_SCK",
    "SPI1_MOSI": "SPI1_TX",
    "ADXL_MISO": "SPI0_RX",
    "ADXL_CS": "SPI0_CSN",
    "SPI0_SCK": "SPI0_SCK",
    "SPI0_MOSI": "SPI0_TX",
    "UART0_TX": "UART0_TX",
    "UART0_RX": "UART0_RX",
}

# ADC 通道：RP2350B 的 GPIO40-47 依次是 ADC0-ADC7
ADC_BASE = 40

USED = {p[0] for p in PINS}
FREE = [g for g in range(48) if g not in USED]
