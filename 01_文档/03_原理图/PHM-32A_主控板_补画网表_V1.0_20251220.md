# PHM-32A 主控板 · 网表式补画连线清单 V1.0

日期：2025-12-20　适用：主控 / HMI 板（PHM-32A-MB）　配套：原理图设计说明书 V1.3 §2.10

## 怎么用

- 每一行是一个**网络**：把“连接点”一列里出现的**所有**引脚连在一起，并给这根线起成该网络名。
- **没有列出的引脚就是 nc，不要连**（例如 J5.8、U4.10–14）。
- 网名照抄：带 `*` 的（`SCK*`、`CS*`…）是屏线旧名，星号不能丢；`+5V_ISO`、`GND_ISO`、`3V3_SENS`、`24V_SW` 等是新增网名。
- 已画好的 MCU 端网络（例如 GPIO 引脚上的标签）不用改，只要补上新增的元件端。

## 0. 补画元件位号表（不与已画图冲突）

| 位号 | 器件 / 参数 | 位置 |
|---|---|---|
| J30 | KF128-2P，24 V 输入端子 | S1 |
| F30 | 5×20 保险丝座，T2A | S1 |
| D30 | PDS760-13（反接保护） | S1 |
| TVS30 | SMBJ36A | S1 |
| L30 | 共模电感 100 µH / 1 A（两绕组） | S1 |
| C30 | 680 µF / 35 V 低 ESR | S1 |
| U30 | AP1501A-50K5G-13（TO-263-5，24→5 V） | S1 |
| L31 | 22 µH 屏蔽功率电感（饱和 ≥3 A） | S1 |
| D31 | SS34（续流） | S1 |
| C31 / C32 | 220 µF / 100 nF（5 V 输出） | S1 |
| R30–R34 | 22 Ω（SCK / SDI / SDO / CS / RESET 串阻） | S3 |
| R35 / R36 | 10 kΩ（CS_T、RESET_T 上拉） | S3 |
| R37 | 1 kΩ（背光三极管基极） | S3 |
| Q30 | S8050（背光低边开关，可选） | S3 |
| C33 / C34 | 22 µF / 100 nF（屏 5 V 退耦） | S3 |
| TP1–TP6 | 测试点 Ø1.0 mm | S3 |
| FB1 | 磁珠 600 Ω@100 MHz | S7 |
| R38 / R39 | 10 kΩ（ADXL_CS、ADXL_INT 上拉） | S7 |
| C35 / C36 | 100 nF / 1 µF（传感器电源退耦） | S7 |
| J5 / J6 | 1×8 排针（ADXL345）/ 1×5 兼容焊盘 | S7 |
| U40 | ADM2483BRWZ（隔离 RS485） | S8 |
| U41 | B0505S-1W（5 V 隔离 DC-DC） | S8 |
| D40 | SM712（RS485 TVS） | S8 |
| PTC1 / PTC2 | PTC 0.05 A / 60 V | S8 |
| R40 | 120 Ω（RS485 终端） | S8 |
| R41 / R42 | 10 kΩ（A 上拉 / B 下拉） | S8 |
| J7 | KF128-3P（A / B / GND_ISO） | S8 |
| C40 / C41 / C42 | 100 nF（5V 侧）/ 100 nF（ISO 侧）/ 10 µF（ISO 侧） | S8 |
| U42 | MCP2515-I/SO（SPI→CAN） | S8 |
| U43 | SN65HVD230（3.3 V CAN 收发器） | S8 |
| Y2 / C43 / C44 | 8 MHz 晶振 / 22 pF ×2 | S8 |
| D41 | PESD1CAN | S8 |
| R43 | 120 Ω（CAN 终端） | S8 |
| J9 | KF128-3P（CANH / CANL / GND） | S8 |
| J1 | 2×12 牛角（板间连接器） | S9 |

> 说明：V1.2 表 S1-1 里的 U4 已被屏座占了，所以 AP1501A 这里用 **U30**；R30 起、C30 起、U40 起都是空号。
> 屏背光有两种接法，二选一：**方案 A（低边开关，本网表以此为准）** 用 R37+Q30+BL_N；**方案 B（模组 LED 脚为限流阳极，3.3 V 直驱）** 不装 R37/Q30/BL_N，`LED*` 直接连 `U4.8`。
> 若**不加 5 颗 22 Ω 串阻**：删掉 R30–R36 那几行，把 U4.3/4/5/6/7/8/9 的网络名改回带星号的 `CS*/RESET*/DC*/SDI*/SCK*/LED*/SDO*` 即可（与 MCU 引脚同名直连）。

## 一、MB-S1：24 V 入口与 24→5 V（AP1501A-50）

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `24V_IN` | J30.1，F30.1 | 端子→保险丝 |
| `24V_FUSED` | F30.2，D30.A | 保险丝后；D30=PDS760 阳极 |
| `24V_CLAMP` | D30.K，TVS30.K，L30.1 | D30 阴极、TVS(SMBJ36A)阴极、共模电感第一绕组 |
| `24V` | L30.2，C30.+，U30.VIN，U30.EN，R17.1 | 板内 24V 主轨（R17.1 为已画的低压检测上端） |
| `24V_GND` | J30.2，L30.3，TVS30.A | 回流侧：端子 2、共模电感第二绕组入端、TVS 阳极 |
| `GND` | L30.4，C30.-，U30.GND，D31.A，C31.-，C32.- | 共模电感第二绕组出端；D31 阳极、输出电容负 |
| `24V_SW` | U30.SW，L31.1，D31.K | 开关节点（铜皮最小） |
| `5V` | L31.2，C31.+，C32.+，U30.FB | 输出；已画的 U3.VIN、U4.1、USB1.VBUS、C22/C23 同在此网 |

## 二、MB-S3：屏接口外围（22 Ω 串阻、上拉、背光）

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `SCK*` | U1.GPIO2，R30.1 | MCU 侧（原接 U4.7 改走 SCK_T） |
| `SCK_T` | R30.2，U4.7 | 屏座侧 |
| `SDI*` | U1.GPIO3，R31.1 | MCU 侧（原接 U4.6 改走 SDI_T） |
| `SDI_T` | R31.2，U4.6 |  |
| `SDO*` | U1.GPIO0，R32.1 | MCU 侧（原接 U4.9 改走 SDO_T） |
| `SDO_T` | R32.2，U4.9 |  |
| `CS*` | U1.GPIO1，R33.1 | MCU 侧（原接 U4.3 改走 CS_T） |
| `CS_T` | R33.2，U4.3，R35.1 | R35 上拉 10k 到 3.3V |
| `RESET*` | U1.GPIO5，R34.1 | MCU 侧（原接 U4.4 改走 RESET_T） |
| `RESET_T` | R34.2，U4.4，R36.1 | R36 上拉 10k 到 3.3V |
| `3.3V` | R35.2，R36.2 | 上拉另一头（已画的 3.3V 网） |
| `DC*` | U1.GPIO4，U4.5 | 直连，不串阻 |
| `LED*` | U1.GPIO6，R37.1 | 背光方案 A（低边开关）时 |
| `BL_BASE` | R37.2，Q30.B | 背光开关基极 |
| `BL_N` | Q30.C，U4.8 | 背光阴极（低边开关） |
| `GND` | Q30.E，C33.-，C34.- | 背光开关发射极地 |
| `5V` | C33.+，C34.+ | 屏用电容：C33 22µF、C34 100nF，靠 U4.1 放 |

## 三、MB-S7：ADXL345 接口

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `3.3V` | FB1.1，R38.2，R39.2 | 磁珠入端；上拉另一头 |
| `3V3_SENS` | FB1.2，J5.1，J6.1，C35.1，C36.1 | 传感器电源（磁珠后） |
| `GND` | J5.2，J6.2，C35.2，C36.2 |  |
| `ADXL_CS` | U1.GPIO9，J5.3，J6.3，R38.1 | 已有 MCU 端 |
| `SPI1_SCK` | U1.GPIO10，J5.4，J6.4 | 已有 MCU 端 |
| `SPI1_MOSI` | U1.GPIO11，J5.5，J6.5 | 已有 MCU 端 |
| `SPI1_MISO` | U1.GPIO8，J5.6 | 已有 MCU 端 |
| `ADXL_INT` | U1.GPIO14，J5.7，R39.1 | 已有 MCU 端 |

## 四、MB-S8：隔离 RS485

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `3.3V` | U40.VDD1 | ADM2483 逻辑侧 |
| `GND` | U40.GND1，U40./RE，U41.Vin-，C40.2 | U40 /RE 接地=常接收 |
| `UART0_RX` | U40.RXD | 收到 MCU 的 GPIO29 |
| `UART0_TX` | U40.TXD | MCU 的 GPIO28 发出 |
| `RS485_DE` | U40.DE | MCU 的 GPIO27 |
| `5V` | U41.Vin+，C40.1 | B0505S-1W 输入侧 |
| `+5V_ISO` | U41.+Vout，U40.VDD2，C41.1，C42.1，R41.1 | 隔离 5V（新的网名） |
| `GND_ISO` | U41.-Vout，U40.GND2，J7.3，D40.3，C41.2，C42.2，R42.2 | 隔离地（新的网名） |
| `RS485_A` | U40.A，PTC1.1，R40.1，R41.2 | 芯片侧 A |
| `RS485_B` | U40.B，PTC2.1，R40.2，R42.1 | 芯片侧 B |
| `RS485_A_EXT` | PTC1.2，D40.1，J7.1 | 端子侧 A（经 PTC 后） |
| `RS485_B_EXT` | PTC2.2，D40.2，J7.2 | 端子侧 B |

## 五、MB-S8：CAN

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `3.3V` | U42.VDD，U42.RESET#，U43.VCC | MCP2515 与 SN65HVD230 |
| `GND` | U42.VSS，U43.GND，U43.RS，C43.2，C44.2，D41.3，J9.3 | RS 接地=高速模式 |
| `SPI1_SCK` | U42.SCK |  |
| `SPI1_MOSI` | U42.SI |  |
| `SPI1_MISO` | U42.SO |  |
| `CAN_CS` | U42.CS# | MCU 的 GPIO13 |
| `CAN_INT` | U42.INT# | MCU 的 GPIO16 |
| `CAN_XTAL1` | U42.OSC1，Y2.1，C43.1 | 8 MHz 晶振 |
| `CAN_XTAL2` | U42.OSC2，Y2.2，C44.1 |  |
| `CAN_TXD` | U42.TXCAN，U43.TXD | MCP2515 → 收发器（SN65HVD230 第 1 脚） |
| `CAN_RXD` | U43.RXD，U42.RXCAN | 收发器 → MCP2515（SN65HVD230 第 4 脚） |
| `CANH` | U43.CANH，R43.1，D41.1，J9.1 | SN65HVD230 第 7 脚 |
| `CANL` | U43.CANL，R43.2，D41.2，J9.2 | SN65HVD230 第 6 脚 |

## 六、MB-S9：J1 板间连接器（2×12）

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `DO_SER` | J1.1 | J1 信号脚（另一头在 MCU，已画） |
| `DO_SRCLK` | J1.3 | J1 信号脚（另一头在 MCU，已画） |
| `DO_RCLK` | J1.5 | J1 信号脚（另一头在 MCU，已画） |
| `DO_EN` | J1.7 | J1 信号脚（另一头在 MCU，已画） |
| `DI_PL_N` | J1.9 | J1 信号脚（另一头在 MCU，已画） |
| `DI_CP` | J1.11 | J1 信号脚（另一头在 MCU，已画） |
| `DI_QH` | J1.13 | J1 信号脚（另一头在 MCU，已画） |
| `SPI1_SCK` | J1.15 | J1 信号脚（另一头在 MCU，已画） |
| `SPI1_MOSI` | J1.17 | J1 信号脚（另一头在 MCU，已画） |
| `SPI1_MISO` | J1.19 | J1 信号脚（另一头在 MCU，已画） |
| `ADC_CS` | J1.21 | J1 信号脚（另一头在 MCU，已画） |
| `ADC_DRDY` | J1.23 | J1 信号脚（另一头在 MCU，已画） |
| `GND` | J1.2，J1.4，J1.6，J1.8，J1.10，J1.12，J1.14，J1.16，J1.18，J1.20，J1.22，J1.24 | J1 偶数脚全接地 |

## 七、测试点

| 网络名 | 连接点 | 备注 |
|---|---|---|
| `SCK*` | TP1 | 测试点 |
| `SDI*` | TP2 | 测试点 |
| `CS_T` | TP3 | 测试点 |
| `DC*` | TP4 | 测试点 |
| `RESET_T` | TP5 | 测试点 |
| `LED*` | TP6 | 测试点 |

## 八、网名修正（必做，与补画同行）

| 位置 | 现在 | 改成 |
|---|---|---|
| 屏座 U4 的 3/4/6/7/9 脚 | CS / RESET / SDI / SCK / SDO（无星号） | 按本网表：CS_T / RESET_T / SDI_T / SCK_T / SDO_T（不加串阻则改回 CS* / RESET* / SDI* / SCK* / SDO*） |
| 屏座 U4 的 5、8 脚 | DC、LED（无星号） | DC*、LED*（方案 A 时 8 脚改接 BL_N） |
| 键盘 74HC165 那一块 | CLK / SH/LD / QH | KEY_CLK / KEY_SHLD / KEY_QH |
| 蜂鸣器块 | WARNING | BUZZ_DRV |
| MCU 27 脚（GPIO26） | LED_STAT | 删掉这个标签（LED 走 26 脚的 IO25） |
| LDO 输出、QFLASH 的 VCC | 3V3 | 3.3V（与 MCU、24C16、低压检测统一） |

## 九、单网络纯文本版（可复制）

```
24V_IN       J30.1  F30.1
24V_FUSED    F30.2  D30.A
24V_CLAMP    D30.K  TVS30.K  L30.1
24V          L30.2  C30.+  U30.VIN  U30.EN  R17.1
24V_GND      J30.2  L30.3  TVS30.A
GND          L30.4  C30.-  U30.GND  D31.A  C31.-  C32.-  Q30.E  C33.-  C34.-  J5.2  J6.2  C35.2  C36.2  U40.GND1  U40./RE  U41.Vin-  C40.2  U42.VSS  U43.GND  U43.RS  C43.2  C44.2  D41.3  J9.3  J1.2  J1.4  J1.6  J1.8  J1.10  J1.12  J1.14  J1.16  J1.18  J1.20  J1.22  J1.24
24V_SW       U30.SW  L31.1  D31.K
5V           L31.2  C31.+  C32.+  U30.FB  C33.+  C34.+  U41.Vin+  C40.1
SCK*         U1.GPIO2  R30.1  TP1
SCK_T        R30.2  U4.7
SDI*         U1.GPIO3  R31.1  TP2
SDI_T        R31.2  U4.6
SDO*         U1.GPIO0  R32.1
SDO_T        R32.2  U4.9
CS*          U1.GPIO1  R33.1
CS_T         R33.2  U4.3  R35.1  TP3
RESET*       U1.GPIO5  R34.1
RESET_T      R34.2  U4.4  R36.1  TP5
3.3V         R35.2  R36.2  FB1.1  R38.2  R39.2  U40.VDD1  U42.VDD  U42.RESET#  U43.VCC
DC*          U1.GPIO4  U4.5  TP4
LED*         U1.GPIO6  R37.1  TP6
BL_BASE      R37.2  Q30.B
BL_N         Q30.C  U4.8
3V3_SENS     FB1.2  J5.1  J6.1  C35.1  C36.1
ADXL_CS      U1.GPIO9  J5.3  J6.3  R38.1
SPI1_SCK     U1.GPIO10  J5.4  J6.4  U42.SCK  J1.15
SPI1_MOSI    U1.GPIO11  J5.5  J6.5  U42.SI  J1.17
SPI1_MISO    U1.GPIO8  J5.6  U42.SO  J1.19
ADXL_INT     U1.GPIO14  J5.7  R39.1
UART0_RX     U40.RXD
UART0_TX     U40.TXD
RS485_DE     U40.DE
+5V_ISO      U41.+Vout  U40.VDD2  C41.1  C42.1  R41.1
GND_ISO      U41.-Vout  U40.GND2  J7.3  D40.3  C41.2  C42.2  R42.2
RS485_A      U40.A  PTC1.1  R40.1  R41.2
RS485_B      U40.B  PTC2.1  R40.2  R42.1
RS485_A_EXT  PTC1.2  D40.1  J7.1
RS485_B_EXT  PTC2.2  D40.2  J7.2
CAN_CS       U42.CS#
CAN_INT      U42.INT#
CAN_XTAL1    U42.OSC1  Y2.1  C43.1
CAN_XTAL2    U42.OSC2  Y2.2  C44.1
CAN_TXD      U42.TXCAN  U43.TXD
CAN_RXD      U43.RXD  U42.RXCAN
CANH         U43.CANH  R43.1  D41.1  J9.1
CANL         U43.CANL  R43.2  D41.2  J9.2
DO_SER       J1.1
DO_SRCLK     J1.3
DO_RCLK      J1.5
DO_EN        J1.7
DI_PL_N      J1.9
DI_CP        J1.11
DI_QH        J1.13
ADC_CS       J1.21
ADC_DRDY     J1.23
```
