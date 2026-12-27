# PHM-32A — 设备状态监测与故障预警终端

**PLC‑HMI 一体化 · RP2350B 双核 · 软 PLC + 振动/温度监测 · 边缘特征提取 · 三层故障判据**

[![MCU](https://img.shields.io/badge/MCU-RP2350B%20(2%C3%97Cortex--M33%20%40150%20MHz)-blue)](https://www.raspberrypi.com/products/rp2350/)
[![RTOS](https://img.shields.io/badge/RTOS-Zephyr%204.1%20%2B%20nested%20FreeRTOS%20SMP-9cf)]()
[![Language](https://img.shields.io/badge/code-C%20%2F%20CMake%20%2F%20Python-00599C)]()
[![Status](https://img.shields.io/badge/status-hardware%20prototype%20in%20progress-orange)]()

> **发布说明**：本仓库为对外公开的工程快照，仅用于技术展示与交流。为保护相关人员隐私，个人身份信息（姓名、学号、指导教师）已作匿名化处理；第三方厂商原始资料、含签署的交付文件及构建生成物不在本仓库范围内。仓库内的源码、设计文档与实验记录均为本项目自行产出，所引数值可追溯至对应记录。
>

---

## 项目简介

一台面向小型电机 / 风机的**设备健康管理终端（Prognostics and Health Management）**：用一颗 RP2350B 同时承担软 PLC 与 HMI 的职责，在本地完成从传感采样到报警输出的完整闭环。

```
采集 → 特征 → 判据 → 报警 → 记录 → 显示
 ADXL345 / NTC / 母线电压 / 电流
     ↘  FFT、RMS、峰值、滑窗趋势
           ↘  阈值 / 趋势 / 频域 三层判据
                 ↘ 继电器联锁、现场总线、历史记录、触摸屏
```

**核心设计：真双核，两个核跑两个 RTOS。**

| 核 | RTOS | 职责 | 时间尺度 |
|---|---|---|---|
| Core 0 | **Zephyr RTOS 4.1**（单核） | 软 PLC 10 ms 扫描、过程映像、振动/温度采样、三层判据、报警状态机、看门狗 | 硬实时 |
| Core 1 | **FreeRTOS SMP 嵌套**（裸机启动后由 Core 0 拉起） | LVGL HMI、Modbus RTU、CAN、Flash 环形记录、参数下发 | 交互 / 服务 |

两核通过固定地址的共享页、无锁 SPSC 环形缓冲与 seqlock 快照交互；所有跨核数据结构有编译期断言。

---

## 已实现与实测结果

| 里程碑 | 内容 | 结果（实测） |
|---|---|---|
| M0 | bootrom 拉起 Core 1、共享页读写、双向命令环 | 通过 |
| M1 | 共享页环形缓冲 + 双向命令 | 通过 |
| M2 | seqlock 快照一致性（200 帧） | 撕裂 0、序号 0 错 |
| M3 | Core 0 时序抖动（10 ms 周期） | 预热后单拍偏差最小 6 µs / 最大 131 µs；稳态未再刷新 |
| M4 / M5 | Core 1 换用 **FreeRTOS**（SMP 端口、任务亲和） | 10 ms 任务连跑 94 s / 9373 拍，无撕裂 |
| M6 | 周期 Flash 事件记录（页对齐写） | 写入后回读校验通过 |
| M7 | HMI 参数下发通道（双页 A/B + CRC + 回执） | 下发 → 掉电 → 重上电保持 |
| 长稳 | 5.34 h 连续挂机 | 9577 次心跳、0 次重启、读写计数逐拍相等 |
| 基准 | 梯形图语义的单梯级执行 | 原始 313 µs → 指令级优化 137 µs（2.29×） |

> “嵌套内核”的选型、踩坑与实测数据见 [内核选型论证](01_文档/02_内核/) 与 [内核启动验证记录](01_文档/02_内核/PHM-32A_内核启动验证记录_V1.0_20251207.md)。

---

## 硬件架构

**两块板**（立创 EDA Pro 工程 `02_硬件/PCB/PHM-32A/PHM-32A.eprj3`）：

| 板卡 | 型号 | 主要电路 |
|---|---|---|
| 主控 / HMI 板 | `PHM-32A-MB` | RP2350B（QFN‑80）+ 16 MB QSPI Flash + 12 MHz 晶振；24 V→5 V→3.3 V 电源；USB‑C 含 ESD；24C16 EEPROM；键盘 74HC165（8 键）；ADXL345 振动（SPI1）；ADS1220 24‑bit 模拟前端（SPI1）+ NTC×2 / 母线电压 / 电流；RS485（自动方向）、CAN（MCP2515 + SN65HVD230）；蜂鸣器、状态 LED、调试接口 |
| IO 板 | `PHM-32A-IOx` | 8 路光耦隔离数字输入（XI‑0…7 → 74HC165 → `DI_QH`）；8 路继电器输出（74HC595 → ULN2803 → 继电器 → Y0…7）；24 V 配电与端子排 |

- 主控板 **4 层板**（L1 信号 / L2 完整 GND / L3 电源 / L4 信号+大电流），100×80 mm；
- 设计规范、接口定义、器件选型与逐页画法见 [01_文档](01_文档/)。

---

## 仓库结构

```
01_文档/          设计文档（Markdown）
  01_方案/        总体方案与接口契约、分板与板间接口定义、原理图重排
  02_内核/        双核架构与可行性论证、内核选型论证、启动验证记录、构建环境说明
  03_原理图/      原理图设计说明书、主控板补画网表
02_硬件/          立创 EDA Pro 工程（原理图 + PCB，JSON 可读）
03_固件/          固件源码
  公共/           共享页、环形缓冲、DSP、PLC、Modbus、告警、记录
  target/nested/  Core0 (Zephyr) + Core1 (FreeRTOS) 嵌套内核与验证
04_工具脚本/      构建、验证、文档生成的 Python / PowerShell 脚本
06_交付/          仿真、设计说明书（Markdown）
```

---

## 复用与构建

### 固件

- 平台：Raspberry Pi **Pico SDK 2.x** + **Zephyr 4.1** + **FreeRTOS‑Kernel**（RP2350 SMP 端口）
- 工具链：GCC `arm-none-eabi`（14.2）、CMake + Ninja
- 两种镜像分别链接（Zephyr 的 `picolibc`、FreeRTOS 侧的 `newlib`），通过 `make_uf2.py` 打包为**单个 UF2**（两个段：`0x10000000` / `0x10100000`）
- 环境变量、逐条踩坑与构建命令：见 [内核构建环境说明](01_文档/02_内核/PHM-32A_内核构建环境说明_V1.0_20251207.md)
- 上板：按住 BOOTSEL 上电 → 出现 `RPI-RP2` / `RP2350` U 盘 → 复制 `.uf2` → 串口 115200 查看 `PHM-32A nested kernel` 启动日志

### 固件主机侧测试（CI）

不依赖硬件的三套测试，GitHub Actions 在每次改动 `03_固件/**` 时自动运行（`.github/workflows/ci.yml`）：

| 套件 | 脚本 | 内容 |
|---|---|---|
| 公共层 | `03_固件/公共/build_test.ps1` | `phm_test` 单元测试（256 项）+ `phm_test_app` 业务闭环集成测试 + `phm_test_prog` 软 PLC 镜像/VM 测试（148 项） |
| 平台层 | `03_固件/平台层/build_test.ps1` | `phm_runner` 调度：10 ms scan / 80 ms vib / 100 ms temp / 长按 2 s，14 s 假板全链路 |

平台层把「毫秒时基 + `phm_board_t` 回调」翻译成 `phm_app` 的 on_* 调用；上板时只需用真实驱动填满 9 个回调，`phm_app` 与 `phm_runner` 不改。详见 `03_固件/平台层/README.md`。

### 软 PLC 在线下载（主机侧已实现，上板未做）

设计方案见 [PLC 程序在线下载设计方案 V1.1](01_文档/04_软件/PHM-32A_PLC程序在线下载_设计方案_V1.1_20251227.md)。已实现：PHM-PRG 镜像校验（CRC32/静态校验）、15 条指令的位逻辑 VM（TON/CTU）、IL 汇编器/打包/反汇编。

```powershell
python 04_工具脚本/plc_dl.py asm 04_工具脚本/plc_demo.il --image 04_工具脚本/demo.prg --build-id 1234 --prog-ver 2
python 04_工具脚本/plc_dl.py validate 04_工具脚本/demo.prg
python 04_工具脚本/verify/test_plc_dl.py
```

D3–D7（程序槽 Flash 存储、Modbus 下载窗口、CDC 成帧、上板验证）尚未实现。

### 文档

文档（原始 Word/PDF）由 `04_工具脚本/` 下的脚本从内容模块自动生成；公开版仅保留 Markdown 正文与生成器源码。

```powershell
# 依赖：Python 3.10+、python-docx、matplotlib（见各脚本头部说明）
python 04_工具脚本/build_all.py
```

### 引脚表与网表校验

```powershell
python 04_工具脚本/pinmap.py            # 引脚预算表
python 04_工具脚本/check_pins.py        # 引脚/网络一致性检查
python 04_工具脚本/eda_extract_netlist2.py   # 从立创 EDA JSON 提取网表
```

---

## 设计准则（摘）

1. **三表对齐** —— 引脚分配表、连接器定义、固件映射表，改一处当天同步另两处。
2. **一次只改一处** —— 调不通时只改一个变量，改完立即验证。
3. **每步留记录** —— 实验数据与失败原因均留存备查，报告中的数字可追溯到具体某次上板。
4. **硬实时边界** —— Core 0 只做“采—算—判—喂狗”，Core 1 只做“画—通—存—受命”，两侧不互相等待。

---

## 已知限制

- 硬件为**原型阶段**，PCB 尚在收尾，未打样验证。
- 显示屏改用 4.0″ 480×320 SPI 模组（原 4.3″ RGB 屏因 RP2350 无帧缓冲能力而弃用，论证见 `01_文档/01_方案/PHM-32A_显示屏选型说明_*.md`）。
- 隔离：RS485 与模拟前端**未采用隔离**，属与任务书指标的有意取舍，已记入偏离表并需指导教师确认。
- 未实现 WiFi / 以太网；OpenPLC Editor 适配排在硬件定型之后。
- 写片内 Flash（参数保存/日志）时 XIP 关闭、Core 1 停核。参数保存已改为扇区内 256 B 槽位追加写：上板实测一次 total=637 µs（prog 492 / flush 75）、同拍 jit_max=481 µs（改造前 33 ms / 25660 µs）；16 槽写满后擦另一扇区的那次仍是 ~33 ms 级（未单独实测）。

---

## 许可

- 代码（`03_固件/`、`04_工具脚本/`）：**MIT**，见 [LICENSE](LICENSE)
- 文档、图片与硬件设计文件（`01_文档/`、`02_硬件/`、`06_交付/`）：**CC BY 4.0**

## 致谢

本项目为本科毕业设计作品，硬件打样与调试在指导教师与实验室支持下完成。
