# PHM-32A 原理图重排：分板 · 分页 · 网络划分 V1.0

日期：2026-12-20　｜　配套：《分板与板间接口定义 V1.0》《原理图设计说明书 V1.1》
本文件取代 2026-12-19 的单页大图（Board1、A1 一张）。重新按「**一块板一个文件 → 一页一个功能 → 页间只靠网络名相连**」重画。

---

## 0　三条铁律

1. **一块板一个原理图工程**：`PHM-32A-MB`（主控/HMI）、`PHM-32A-IO`（数字量板）、`PHM-32A-AI4`（模拟采集板）。不混页、不跨板连线。
2. **一页一个功能**：每页只做一类事（电源、最小系统、屏、按键……），页内可以多块电路，但不塞两种功能。图页名写进标题栏。
3. **页间只靠网络名（Net Label）相连**：同一页内才画导线；跨页/跨板一律用网络标签，**网络名逐字等于引脚表**（`LCD_SCK` 不是 `SCK*`）。改网名 = 改三表。

每页固定结构：**左进右出**（输入信号在左、输出在右）；页顶一行「本页边界网表」；页角一行「本页电源/地」。

---

## 1　分板总览

| 工程 | 板名 | 页数 | 核心器件 | 对外连接 |
|---|---|---|---|---|
| PHM-32A-MB | 主控 / HMI 板 | 9 | RP2350B、W25Q128、24C16、74HC165、ADXL345 座、ADM2483、MCP2515、SN65HVD230 | J1（→IO 板）、J2（→模拟板）、J2A 24V、SWD、USB-C、屏 U37 |
| PHM-32A-IO | 数字量板（8 进 8 出） | 3 | 74HC595、74HC165、ULN2803、8 继电器、8 光耦、24V 端子 | J1（→主控板）、现场端子 XI/ICOM、Y/OCOM |
| PHM-32A-AI4 | 模拟采集板（4 路） | 3 | ADS1220、ISO7741、B0303S-1W、4 路前端 | J2（→主控板）、J2A 24V、传感器端子 |

合计 **15 页**。

---

## 2　主控 / HMI 板（PHM-32A-MB）—— 9 页

| 页 | 图页名 | 功能 | 关键器件 | 本页对外网络（边界） |
|---|---|---|---|---|
| MB-S1 | 电源入口与监控 | 24V→5V→3.3V；掉电/低压检测 | AP1501A-50（U4）、L1 22µH、D2 PDS760、C26 680µF、ME6217C33（U3）、R17 20k/R20 3.3k、Q2、D4 | 入：`PWR_24V`、`GND`；出：`+5V`、`+3V3`、`PWR_LOW_N` |
| MB-S2 | 主控最小系统 | RP2350B + QSPI + 晶振 + 复位/BOOT + SWD + USB | U1 RP2350B、U2 W25Q128JVPIQ、X1 12 MHz（C3/C4 10 pF）、L1 3.3µH、C1/C2 22µF、C5–C18 100 nF、RST/BOT 按键、H5（SWD）、USB1 Type-C、D1 USBLC6-2SC6、R1/R2 27Ω、R7/R8 5.1 kΩ | 入：`+3V3`；出：`+1V1`、`RUN`、`SS`、`SWCLK`、`SWDIO`、`QSPI_SS/SD0–3/SCLK`、`USB_DP/DN`、`XIN/XOUT` |
| MB-S3 | 显示屏接口 | 4.0″ 480×320 SPI 模组（无触摸） | U37（1×14 排座）、背光开关管 + 限流电阻 | 入：`+5V`；出：`LCD_MISO`、`LCD_CS`、`LCD_SCK`、`LCD_MOSI`、`LCD_DC`、`LCD_RST`、`LCD_BL`；触摸 `T_CLK/T_CS/T_DIN/T_DO/T_IRQ` 悬空留测试点 |
| MB-S4 | 按键接口 | 8 只按键，74HC165 并入串出 | U31 74HC165DR、KEY_0–7（TS665WS ×8）、R13/R14/R16/R18/R19/R21/R25/R26 10 kΩ 上拉、R27/R28 4.7 kΩ、H2 5 pin | 入：`+3V3`；出：`KEY_SHLD`、`KEY_CLK`、`KEY_QH`；页内：`KEY_0..KEY_7` |
| MB-S5 | 配置存储 | 24C16 EEPROM，I2C0 | U5 24C16、R11/R12 4.7 kΩ 上拉、C27 100 nF | 出：`I2C_SDA`（GPIO20）、`I2C_SCL`（GPIO21）；A0–A2 接地 → 0x50，WP 接地 可写 |
| MB-S6 | 人机指示 | 蜂鸣器 + 状态 LED | Q1 8050、R22 1 kΩ、R23 10 kΩ、R24 1 kΩ、BR1 3.3 V 蜂鸣器；R5 1 kΩ、LED（NCD0603R1） | 出：`BUZZ_DRV`（GPIO42）、`LED_STAT`（GPIO25） |
| MB-S7 | 振动传感（SPI1 从机 1） | ADXL345 模块座 + 5 pin 兼容焊盘 | ADXL345 模块座（1×8 排针）、备选 ICM-42688 焊盘、CS 上拉 10 kΩ | 入：`SPI1_SCK/MISO/MOSI`、`+3V3`；出：`ADXL_CS`（GPIO9）、`ADXL_INT`（GPIO14） |
| MB-S8 | 隔离 RS485 + CAN | 两路现场通信（RS485 隔离；CAN 不隔离） | U5t ADM2483BRWZ + B0505S-1W + SM712 + PTC 0.05 A×2 + 120 Ω；U7 MCP2515-I/SO + 8 MHz 晶振 + U8 SN65HVD230 + PESD1CAN + 120 Ω | 出：`RS485_DE`（27）、`UART0_TX`（28）、`UART0_RX`（29）、`CAN_CS`（13）、`CAN_INT`（16）；场侧：`RS485_A`、`RS485_B`、`GND_ISO`、`CANH`、`CANL` |
| MB-S9 | 板间接口与测试点 | J1（→IO 板）、J2（→模拟板）、J2A（24 V）、测试点 | J1 2×10 牛角、J2 2×8 牛角、J2A 2 pin 端子、Ø1.0 mm 测试点 | 入/出：见 §5 板间；测试点：+3V3、+5V、GND、`LCD_SCK`、`LCD_MOSI`、`SPI1_SCK`、`SPI1_MOSI`、`RS485_A/B`、`CANH/CANL`、`DO_SER`、`DI_QH`、`BUZZ_DRV`、`PWR_LOW_N` |

### 2.1　各页画法要点

**MB-S1 电源入口与监控**
- 顺序：端子 `PWR_24V` → 保险丝 → 反接保护 D2 → TVS（钳位低于后端耐压）→ 共模电感 → AP1501A-50 → `+5V` → ME6217C33 → `+3V3`。
- 低压检测：`PWR_24V` 经 R17 20 kΩ / R20 3.3 kΩ 分压 → Q2 比较 → 开漏输出 `PWR_LOW_N`（**上拉 10 kΩ 到 3V3**，接 GPIO43）。原网络名 `SHDOW` 改为 `PWR_LOW_N`。
- 5V 与 3V3 的退耦电容紧贴引脚；AP1501A 的 SW 节点铜皮要小。

**MB-S2 主控最小系统**
- 只放"芯片活下来"的最小件：RP2350B、QSPI Flash、12 MHz 晶振、去耦、复位/BOOT、SWD、USB-C。不放任何外设接口。
- 电源脚全列：IOVDD ×多、DVDD、1V1（VREG 输出 L1 3.3 µH + C1 22 µF）、VREG_VIN=3V3、ADC_AVDD=3V3（经 10 Ω + 1 µF + 10 nF）、USB_OTP_VDD、QSPI_IOVDD。
- 晶振两根线两侧包地、≤10 mm；QSPI 四线等长。
- `RUN` 按键（RST）拉低复位；`SS`（QSPI_SS）按键经 R4 1 kΩ 接地 = BOOTSEL。

**MB-S3 显示屏接口**
- U37 pin：1 `+5V`、2 `GND`、3 `LCD_CS`、4 `LCD_RST`、5 `LCD_DC`、6 `LCD_MOSI`、7 `LCD_SCK`、8 `LCD_BL`、9 `LCD_MISO`、10–14 触摸 `T_CLK/T_CS/T_DIN/T_DO/T_IRQ`（**不接，留测试点**）。
- `LCD_BL`：GPIO6（PWM3A）→ NPN/NMOS 低边开关 → 屏 LED* 脚；串联限流电阻按模组背光电流定（先量再定值）。
- 屏的 5V 走 1 mm 铜、单独从 C26 后取，不从 3V3 过。

**MB-S4 按键接口（74HC165）**
- U31 pin：1 SH/LD=`KEY_SHLD`、2 CLK=`KEY_CLK`、9 QH=`KEY_QH`；10 SER 接 GND、15 CLK INH 接 GND、16 VCC=+3V3、8 GND。
- 11–14、3–6 = `KEY_0..KEY_7`，每键 10 kΩ 上拉到 VCC，按下接地（低有效）。
- `KEY_SHLD`、`KEY_CLK` 各 4.7 kΩ 上拉（R27/R28）。
- 8 个按键全部用：上、下、OK、返回、静音、确认复位、预留 ×2（留 KEY_6/KEY_7 空焊，丝印标）。

**MB-S5 24C16**
- SDA=GPIO20、SCL=GPIO21（I2C0 合法对）；R11/R12 4.7 kΩ 上拉到 +3V3；A0/A1/A2 接地；WP 接地；VCC=+3V3，C27 100 nF。
- 总线最长 15 cm，SDA/SCL 并排走，两侧包地。

**MB-S6 人机指示**
- 蜂鸣器：`BUZZ_DRV`（GPIO42）→ R22 1 kΩ → Q1 8050 基极，R23 10 kΩ 下拉、R24 1 kΩ 限流，BR1 3.3 V 蜂鸣器由 3.3V 供电。原网络名 `WARNING` 改 `BUZZ_DRV`。
- LED：`LED_STAT`（GPIO25）→ R5 1 kΩ → LED → GND（高有效）。

**MB-S7 ADXL345**
- 模块座 1×8：VCC/GND/CS/SCLK/MOSI/MISO/INT1/INT2；`ADXL_CS`=GPIO9，`ADXL_INT`=GPIO14，挂 SPI1（8/10/11）。
- 旁放 5 pin 兼容焊盘给 ICM-42688（后续升级不换板）。
- SPI1 走线 ≤50 mm，远离 LCD_SCK。

**MB-S8 隔离 RS485 + CAN**
- RS485：ADM2483 + B0505S-1W 隔离电源；`UART0_TX`=28→DI、`UART0_RX`=29←RO、`RS485_DE`=27；A/B 各串 PTC + 并 SM712 + 120 Ω 终端（跳线）、偏置 10 kΩ；隔离地网名 `GND_ISO`，隔离带 ≥8 mm，隔离带下方所有层挖空。
- CAN：MCP2515（`CAN_CS`=13、`CAN_INT`=16、8 MHz 晶振）+ SN65HVD230 + PESD1CAN + 120 Ω（跳线）；`CANH`/`CANL` 到 3 pin 端子；CAN 不隔离（与 RS485 同等 TVS 口径）。
- 两者同一页，但保持"左 MCU 侧、右 端子侧"的布局，隔离带在 RS485 中间留白。

**MB-S9 板间接口与测试点**
- J1（2×10 牛角，→ 数字量板）：奇数信号、偶数地：1 `DO_SER`、3 `DO_SRCLK`、5 `DO_RCLK`、7 `DO_EN`、9 `DI_PL_N`、11 `DI_CP`、13 `DI_QH`、15 `+3V3`；2–16 偶数全 `GND`；17–20 预留。
- J2（2×8 牛角，→ 模拟板）：1 `SPI1_SCK_ISO`、2 `SPI1_MOSI_ISO`、3 `SPI1_MISO_ISO`、4 `ADC_CS_ISO`、5 `ADC_DRDY_ISO`、6 `3V3_ISO`、7–8 `GND_ISO`；9–16 预留。
- J2A 2 pin：`PWR_24V`、`GND_PWR`。
- 测试点（Ø1.0 mm 裸铜）：见上表，每个旁边写网络名。

---

## 3　数字量板（PHM-32A-IO）—— 3 页

| 页 | 图页名 | 功能 | 关键器件 | 本页对外网络 |
|---|---|---|---|---|
| IO-S1 | 8 路隔离数字输入 | 现场开关量 → 光耦 → 74HC165 | U7 10 pin 端子（XI-0..7、ICOM0/1）、R61–R68 10 kΩ、LED19–LED24、光耦 U23–U30、RN13–RN16 4.7 kΩ 上拉、**U165 74HC165** | 入：`XI-0..XI-7`、`ICOM0/1`；出：`DI_PL_N`（34）、`DI_CP`（35）、`DI_QH`（36） |
| IO-S2 | 8 路继电器输出 | 74HC595 → ULN2803 → 继电器 | **U595 74HC595**、RN17/RN18 2 kΩ、U12 ULN2803、继电器 K0–K7、LED45–（K0–K7 状态灯，10 kΩ）、端子 J17–J24、OCOM0/1 | 入：`DO_SER`（30）、`DO_SRCLK`（31）、`DO_RCLK`（32）、`DO_EN`（33）；出：`Y0–Y7`、`OCOM0`、`OCOM1` |
| IO-S3 | 板间接口与供电 | J1 + 24 V 入口 + 3.3 V 入口 | J1 2×10 牛角、24V 端子、保险丝、TVS、退耦（无降压芯片） | 入：J1 的 7 根信号 + `+3V3`（15 脚）；`PWR_24V`、`GND_PWR`（现场） |

### 3.1　画法要点

**IO-S1**
- 每通道：端子 XI-x → 10 kΩ → LED → 光耦发光管 → ICOM；光耦输出侧（`IC-0..IC-7`）4.7 kΩ 上拉到 3.3V。
- 光耦输出 → U165 的 A–H；U165：SH/LD=`DI_PL_N`、CLK=`DI_CP`、QH=`DI_QH`、CLK INH=GND、SER=GND、VCC=3.3V。
- 端子 10 pin：`XI-0..XI-7` + `ICOM0`、`ICOM1`（分两组共阴/共阳）。

**IO-S2**
- U595：DS=`DO_SER`、SH_CP=`DO_SRCLK`、ST_CP=`DO_RCLK`、/OE = `DO_EN` 经反相（上电默认高阻，DO 全断）、/SRCLR=3.3V、VCC=3.3V，C38 100 nF、C39 10 µF。
- Q0–Q7 → KA0–KA7（两片排阻 RN17/RN18 2 kΩ）→ ULN2803 1B–8B → 1C–8C → 继电器线圈 K0–K7（线圈另一端 +24V）。ULN2803 COM 接 +24V，E 接 GND。
- 继电器触点输出到端子：`Y0–Y7` + `OCOM0` + `OCOM1`（每 4 路一组公共端，J17–J24 对应 K0–K7；J21 对应 Y0..Y7）。
- 指示：K0–K7 经 10 kΩ 驱动 LED45–（24 V 侧指示）；`KO0–KO7` 3.3V 侧 470 Ω 上拉灯（RN19/RN20）可选。

**IO-S3**
- J1 2×10：与 MB-S9 逐脚对应（奇数脚信号，偶数脚地；15 脚 `+3V3`）。
- 24 V 入口只给继电器线圈：端子 → 保险丝 → TVS → 线圈公共端，不在这块板做 5V/3.3V 降压。
- 595/165 的 VCC 取 J1-15 `+3V3`，就近 100 nF 退耦。
- **主板 ↔ IO 板之间只有 7 根信号 + 3.3V + 地，不送 24 V、不送 5V。**

---

## 4　模拟采集板（PHM-32A-AI4）—— 3 页

| 页 | 图页名 | 功能 | 关键器件 | 本页对外网络 |
|---|---|---|---|---|
| AI-S1 | 四路模拟前端 | 端子保护、量程选择、抗混叠 | 端子 J（4×2）、PTC 0.05 A、SMBJ5.0A、1/3 分压（0–10 V）或 100 Ω（4–20 mA）跳线、1 kΩ + 100 nF、10 kΩ 0.1 % 偏置（NTC） | 入：`AIN0–AIN3`（场侧端子）、`+3V3_ISO`、`GND_ISO` |
| AI-S2 | ADS1220 与数字隔离 | 24 位 ADC + 4 正 1 反隔离 | U1 ADS1220、U2 ISO7741、33 Ω×5、C 100 nF、L 600 Ω@100 MHz | 出：`SCLK/DIN/DOUT/CS`（→ ISO7741 → J2）、`DRDY`（反向）；`+3V3_ISO`、`GND_ISO` |
| AI-S3 | 隔离电源与 J2 | B0303S-1W 隔离电源 + J2 牛角 + 24 V | B0303S-1W、J2 2×8、J2A 2 pin、退耦 | 入：`PWR_24V`、`GND_PWR`；出：`3V3_ISO`、`GND_ISO`、`SPI1_SCK_ISO`、`SPI1_MOSI_ISO`、`SPI1_MISO_ISO`、`ADC_CS_ISO`、`ADC_DRDY_ISO` |

### 4.1　画法要点

- **AI-S1**：先保护后滤波（PTC → TVS → 分压/采样 → RC）。四路独立，不共用 RC。场侧一切地叫 `GND_ISO`。
- **AI-S2**：ADS1220 的 AVDD/DVDD=+3V3_ISO；REFP/N 接内部基准（2.048 V）；`CS/DIN/SPI1_SCK` 经 ISO7741 到主控；`DRDY` 走反向通道；`ADC_CS_ISO` 由 J2 进。
- **AI-S3**：B0303S-1W 由 +5V_ISO（或 24V 经降压）生成 3.3V 隔离电源？——按 V0.9 表用 24V 侧 DC-DC；J2 只走 5 根信号 + `3V3_ISO` + 2 根 `GND_ISO`。24 V 走 J2A 独立端子，不进 J2。

---

## 5　跨页网络清单（按前缀）

| 前缀 | 网络 | 源（页） | 宿（页） | 约束 |
|---|---|---|---|---|
| LCD_ | `LCD_MISO/CS/SCK/MOSI/DC/RST/BL` | MB-S2 脚 0–6 | MB-S3 | SPI0 组 0–3；CLK ≤ 40 MHz，走线等长 |
| SPI1_ | `SPI1_MISO/SCK/MOSI` | MB-S2 脚 8/10/11 | MB-S7、MB-S8、MB-S9→J2 | 三从机共用，≤ 8 MHz；同一时刻只选一片 |
| ADXL_ | `ADXL_CS`(9)、`ADXL_INT`(14) | MB-S2 | MB-S7 | 10 kΩ 上拉 |
| ADC_ | `ADC_CS`(12)、`ADC_DRDY`(15) | MB-S2 | MB-S8→J2 | 经隔离器 |
| CAN_ | `CAN_CS`(13)、`CAN_INT`(16) | MB-S2 | MB-S8 | 8 MHz 晶振，SPI ≤ 10 MHz |
| KEY_ | `KEY_SHLD`(17)、`KEY_CLK`(18)、`KEY_QH`(19) | MB-S2 | MB-S4 | 165 链；上拉 4.7 kΩ |
| I2C_ | `I2C_SDA`(20)、`I2C_SCL`(21) | MB-S2 | MB-S5 | I2C0；4.7 kΩ 上拉 |
| LED_STAT | (25) | MB-S2 | MB-S6 | 1 kΩ 串 LED |
| UART0_ | `UART0_TX`(28)、`UART0_RX`(29)、`RS485_DE`(27) | MB-S2 | MB-S8 | 隔离 RS485 |
| DO_ | `DO_SER`(30)/`DO_SRCLK`(31)/`DO_RCLK`(32)/`DO_EN`(33) | MB-S2 | MB-S9→J1→IO-S2 | 595 输出链 |
| DI_ | `DI_PL_N`(34)/`DI_CP`(35)/`DI_QH`(36) | MB-S2 | MB-S9→J1→IO-S1 | 165 输入链 |
| BUZZ_ | `BUZZ_DRV`(42) | MB-S2 | MB-S6 | 经 R22 到 Q1 |
| PWR_ | `PWR_LOW_N`(43) | MB-S2 | MB-S1 | 10 kΩ 上拉到 3V3 |
| 电源 | `PWR_24V`、`+5V`、`+3V3`、`+1V1`、`GND`、`3V3_ISO`、`GND_ISO` | MB-S1/S2、AI-S3 | 各页 | `+3V3` 经 J1-15 送 IO 板；见《规范》§2 线宽 |
| 场侧 | `XI-0..7`、`ICOM0/1`、`Y0–Y7`、`OCOM0/1`、`RS485_A/B`、`CANH/CANL`、`AIN0–3` | 现场端子 | 各板 | 24 V 间距 ≥1.5 mm，隔离带 ≥8 mm |

---

## 6　画图顺序（一块板一块板）

1. **主控板**：先 MB-S2（最小系统）→ MB-S1（电源）→ MB-S3 屏 → MB-S4 按键 → MB-S5 EEPROM → MB-S6 指示 → MB-S7 ADXL → MB-S8 RS485/CAN → MB-S9 接口。每页画完跑 ERC。
2. **数字量板**：IO-S1 → IO-S2 → IO-S3。只认 J1 的 7 根网络名。
3. **模拟板**：AI-S1 → AI-S2 → AI-S3。只认 J2 的 5 根网络名。
4. 全部完成：导出网表/ BOM，与《分板与板间接口定义 V1.0》逐条核对（三表对齐）。

---

## 7　重排时清掉的旧名（在图里搜到就改）

| 旧名 | 新名 |
|---|---|
| `CS*` / `SCK*` / `SDI*` / `SDO*` / `DC*` / `RESET*` / `LED*`（屏 U37） | `LCD_CS` / `LCD_SCK` / `LCD_MOSI` / `LCD_MISO` / `LCD_DC` / `LCD_RST` / `LCD_BL` |
| `WARNING`（蜂鸣器） | `BUZZ_DRV` |
| `SHDOW`（低电压检测） | `PWR_LOW_N` |
| `IO0…IO47`（MCU 脚上的通用名） | 按 §1 引脚表逐脚改：如 `IO0→LCD_MISO`、`IO1→LCD_CS` … |
| `O28…O32`（GPIO28–32 的笔误） | `UART0_TX`/`UART0_RX`/`DO_SER`/`DO_SRCLK`/`DO_RCLK`（GPIO28/29/30/31/32） |
| `SHLD`、`CLK`、`QH`（键盘 165） | `KEY_SHLD`、`KEY_CLK`、`KEY_QH` |
| `KO0–KO7`、`KA0–KA7` | 页内名，可保留（不跨页就不必改） |
