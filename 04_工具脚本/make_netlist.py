# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""生成 PHM-32A 主控板补画网表（Markdown + CSV）。"""
import csv
import io
import os

OUT = _REPO + r"\01_文档\03_原理图"
MD = os.path.join(OUT, "PHM-32A_主控板_补画网表_V1.0_20251220.md")
CSV = os.path.join(OUT, "PHM-32A_主控板_补画网表_V1.0_20251220.csv")

# (网络, 连接点, 备注)
ROWS = []
RB = {}
CURRENT = ["A"]


def net(name, nodes, note=""):
    for n in nodes:
        ROWS.append((name, n.strip(), note))
        RB.setdefault(CURRENT[0], []).append((name, n.strip(), note))


# ---------------- A 24V 入口 + 24->5V ----------------
net("24V_IN", ["J30.1", "F30.1"], "端子→保险丝")
net("24V_FUSED", ["F30.2", "D30.A"], "保险丝后；D30=PDS760 阳极")
net("24V_CLAMP", ["D30.K", "TVS30.K", "L30.1"], "D30 阴极、TVS(SMBJ36A)阴极、共模电感第一绕组")
net("24V", ["L30.2", "C30.+", "U30.VIN", "U30.EN", "R17.1"], "板内 24V 主轨（R17.1 为已画的低压检测上端）")
net("24V_GND", ["J30.2", "L30.3", "TVS30.A"], "回流侧：端子 2、共模电感第二绕组入端、TVS 阳极")
net("GND", ["L30.4", "C30.-", "U30.GND", "D31.A", "C31.-", "C32.-"], "共模电感第二绕组出端；D31 阳极、输出电容负")
net("24V_SW", ["U30.SW", "L31.1", "D31.K"], "开关节点（铜皮最小）")
net("5V", ["L31.2", "C31.+", "C32.+", "U30.FB"], "输出；已画的 U3.VIN、U4.1、USB1.VBUS、C22/C23 同在此网")

CURRENT[0] = "B"
# ---------------- B 屏外围 ----------------
net("SCK*", ["U1.GPIO2", "R30.1"], "MCU 侧（原接 U4.7 改走 SCK_T）")
net("SCK_T", ["R30.2", "U4.7"], "屏座侧")
net("SDI*", ["U1.GPIO3", "R31.1"], "MCU 侧（原接 U4.6 改走 SDI_T）")
net("SDI_T", ["R31.2", "U4.6"], "")
net("SDO*", ["U1.GPIO0", "R32.1"], "MCU 侧（原接 U4.9 改走 SDO_T）")
net("SDO_T", ["R32.2", "U4.9"], "")
net("CS*", ["U1.GPIO1", "R33.1"], "MCU 侧（原接 U4.3 改走 CS_T）")
net("CS_T", ["R33.2", "U4.3", "R35.1"], "R35 上拉 10k 到 3.3V")
net("RESET*", ["U1.GPIO5", "R34.1"], "MCU 侧（原接 U4.4 改走 RESET_T）")
net("RESET_T", ["R34.2", "U4.4", "R36.1"], "R36 上拉 10k 到 3.3V")
net("3.3V", ["R35.2", "R36.2"], "上拉另一头（已画的 3.3V 网）")
net("DC*", ["U1.GPIO4", "U4.5"], "直连，不串阻")
net("LED*", ["U1.GPIO6", "R37.1"], "背光方案 A（低边开关）时")
net("BL_BASE", ["R37.2", "Q30.B"], "背光开关基极")
net("BL_N", ["Q30.C", "U4.8"], "背光阴极（低边开关）")
net("GND", ["Q30.E", "C33.-", "C34.-"], "背光开关发射极地")
net("5V", ["C33.+", "C34.+"], "屏用电容：C33 22µF、C34 100nF，靠 U4.1 放")

CURRENT[0] = "C"
# ---------------- C ADXL345 ----------------
net("3.3V", ["FB1.1"], "磁珠入端")
net("3V3_SENS", ["FB1.2", "J5.1", "J6.1", "C35.1", "C36.1"], "传感器电源（磁珠后）")
net("GND", ["J5.2", "J6.2", "C35.2", "C36.2"], "")
net("ADXL_CS", ["U1.GPIO9", "J5.3", "J6.3", "R38.1"], "已有 MCU 端")
net("3.3V", ["R38.2", "R39.2"], "上拉另一头")
net("SPI1_SCK", ["U1.GPIO10", "J5.4", "J6.4"], "已有 MCU 端")
net("SPI1_MOSI", ["U1.GPIO11", "J5.5", "J6.5"], "已有 MCU 端")
net("SPI1_MISO", ["U1.GPIO8", "J5.6"], "已有 MCU 端")
net("ADXL_INT", ["U1.GPIO14", "J5.7", "R39.1"], "已有 MCU 端")

CURRENT[0] = "D"
# ---------------- D RS485 ----------------
net("3.3V", ["U40.VDD1"], "ADM2483 逻辑侧")
net("GND", ["U40.GND1", "U40./RE", "U41.Vin-", "C40.2"], "U40 /RE 接地=常接收")
net("UART0_RX", ["U40.RXD"], "收到 MCU 的 GPIO29")
net("UART0_TX", ["U40.TXD"], "MCU 的 GPIO28 发出")
net("RS485_DE", ["U40.DE"], "MCU 的 GPIO27")
net("5V", ["U41.Vin+", "C40.1"], "B0505S-1W 输入侧")
net("+5V_ISO", ["U41.+Vout", "U40.VDD2", "C41.1", "C42.1", "R41.1"], "隔离 5V（新的网名）")
net("GND_ISO", ["U41.-Vout", "U40.GND2", "J7.3", "D40.3", "C41.2", "C42.2", "R42.2"], "隔离地（新的网名）")
net("RS485_A", ["U40.A", "PTC1.1", "R40.1", "R41.2"], "芯片侧 A")
net("RS485_B", ["U40.B", "PTC2.1", "R40.2", "R42.1"], "芯片侧 B")
net("RS485_A_EXT", ["PTC1.2", "D40.1", "J7.1"], "端子侧 A（经 PTC 后）")
net("RS485_B_EXT", ["PTC2.2", "D40.2", "J7.2"], "端子侧 B")

CURRENT[0] = "E"
# ---------------- E CAN ----------------
net("3.3V", ["U42.VDD", "U42.RESET#", "U43.VCC"], "MCP2515 与 SN65HVD230")
net("GND", ["U42.VSS", "U43.GND", "U43.RS", "C43.2", "C44.2", "D41.3", "J9.3"], "RS 接地=高速模式")
net("SPI1_SCK", ["U42.SCK"], "")
net("SPI1_MOSI", ["U42.SI"], "")
net("SPI1_MISO", ["U42.SO"], "")
net("CAN_CS", ["U42.CS#"], "MCU 的 GPIO13")
net("CAN_INT", ["U42.INT#"], "MCU 的 GPIO16")
net("CAN_XTAL1", ["U42.OSC1", "Y2.1", "C43.1"], "8 MHz 晶振")
net("CAN_XTAL2", ["U42.OSC2", "Y2.2", "C44.1"], "")
net("CAN_TXD", ["U42.TXCAN", "U43.TXD"], "MCP2515 → 收发器（SN65HVD230 第 1 脚）")
net("CAN_RXD", ["U43.RXD", "U42.RXCAN"], "收发器 → MCP2515（SN65HVD230 第 4 脚）")
net("CANH", ["U43.CANH", "R43.1", "D41.1", "J9.1"], "SN65HVD230 第 7 脚")
net("CANL", ["U43.CANL", "R43.2", "D41.2", "J9.2"], "SN65HVD230 第 6 脚")

CURRENT[0] = "F"
# ---------------- F J1 ----------------
J1 = [("DO_SER", 1), ("DO_SRCLK", 3), ("DO_RCLK", 5), ("DO_EN", 7), ("DI_PL_N", 9), ("DI_CP", 11),
      ("DI_QH", 13), ("SPI1_SCK", 15), ("SPI1_MOSI", 17), ("SPI1_MISO", 19), ("ADC_CS", 21), ("ADC_DRDY", 23)]
for name, pin in J1:
    net(name, ["J1.%d" % pin], "J1 信号脚（另一头在 MCU，已画）")
for pin in range(2, 25, 2):
    net("GND", ["J1.%d" % pin], "J1 偶数脚全接地")

CURRENT[0] = "G"
# ---------------- 测试点 TP1..TP6 ----------------
TP = [("SCK*", "TP1"), ("SDI*", "TP2"), ("CS_T", "TP3"), ("DC*", "TP4"), ("RESET_T", "TP5"), ("LED*", "TP6")]
for name, tp in TP:
    net(name, [tp], "测试点")

# ---------------- 写 CSV ----------------
with io.open(CSV, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.writer(f)
    w.writerow(["网络名", "连接点", "备注"])
    for r in ROWS:
        w.writerow(list(r))

# ---------------- 按块分组写 MD ----------------
blocks = [
    ("A", "一、MB-S1：24 V 入口与 24→5 V（AP1501A-50）"),
    ("B", "二、MB-S3：屏接口外围（22 Ω 串阻、上拉、背光）"),
    ("C", "三、MB-S7：ADXL345 接口"),
    ("D", "四、MB-S8：隔离 RS485"),
    ("E", "五、MB-S8：CAN"),
    ("F", "六、MB-S9：J1 板间连接器（2×12）"),
    ("G", "七、测试点"),
]

from collections import OrderedDict
byname = OrderedDict()
for n, node, note in ROWS:
    byname.setdefault(n, []).append((node, note))

md = []
md.append("# PHM-32A 主控板 · 网表式补画连线清单 V1.0")
md.append("")
md.append("日期：2025-12-20　适用：主控 / HMI 板（PHM-32A-MB）　配套：原理图设计说明书 V1.3 §2.10")
md.append("")
md.append("## 怎么用")
md.append("")
md.append("- 每一行是一个**网络**：把“连接点”一列里出现的**所有**引脚连在一起，并给这根线起成该网络名。")
md.append("- **没有列出的引脚就是 nc，不要连**（例如 J5.8、U4.10–14）。")
md.append("- 网名照抄：带 `*` 的（`SCK*`、`CS*`…）是屏线旧名，星号不能丢；`+5V_ISO`、`GND_ISO`、`3V3_SENS`、`24V_SW` 等是新增网名。")
md.append("- 已画好的 MCU 端网络（例如 GPIO 引脚上的标签）不用改，只要补上新增的元件端。")
md.append("")
md.append("## 0. 补画元件位号表（不与已画图冲突）")
md.append("")
md.append("| 位号 | 器件 / 参数 | 位置 |")
md.append("|---|---|---|")
md.append("| J30 | KF128-2P，24 V 输入端子 | S1 |")
md.append("| F30 | 5×20 保险丝座，T2A | S1 |")
md.append("| D30 | PDS760-13（反接保护） | S1 |")
md.append("| TVS30 | SMBJ36A | S1 |")
md.append("| L30 | 共模电感 100 µH / 1 A（两绕组） | S1 |")
md.append("| C30 | 680 µF / 35 V 低 ESR | S1 |")
md.append("| U30 | AP1501A-50K5G-13（TO-263-5，24→5 V） | S1 |")
md.append("| L31 | 22 µH 屏蔽功率电感（饱和 ≥3 A） | S1 |")
md.append("| D31 | SS34（续流） | S1 |")
md.append("| C31 / C32 | 220 µF / 100 nF（5 V 输出） | S1 |")
md.append("| R30–R34 | 22 Ω（SCK / SDI / SDO / CS / RESET 串阻） | S3 |")
md.append("| R35 / R36 | 10 kΩ（CS_T、RESET_T 上拉） | S3 |")
md.append("| R37 | 1 kΩ（背光三极管基极） | S3 |")
md.append("| Q30 | S8050（背光低边开关，可选） | S3 |")
md.append("| C33 / C34 | 22 µF / 100 nF（屏 5 V 退耦） | S3 |")
md.append("| TP1–TP6 | 测试点 Ø1.0 mm | S3 |")
md.append("| FB1 | 磁珠 600 Ω@100 MHz | S7 |")
md.append("| R38 / R39 | 10 kΩ（ADXL_CS、ADXL_INT 上拉） | S7 |")
md.append("| C35 / C36 | 100 nF / 1 µF（传感器电源退耦） | S7 |")
md.append("| J5 / J6 | 1×8 排针（ADXL345）/ 1×5 兼容焊盘 | S7 |")
md.append("| U40 | ADM2483BRWZ（隔离 RS485） | S8 |")
md.append("| U41 | B0505S-1W（5 V 隔离 DC-DC） | S8 |")
md.append("| D40 | SM712（RS485 TVS） | S8 |")
md.append("| PTC1 / PTC2 | PTC 0.05 A / 60 V | S8 |")
md.append("| R40 | 120 Ω（RS485 终端） | S8 |")
md.append("| R41 / R42 | 10 kΩ（A 上拉 / B 下拉） | S8 |")
md.append("| J7 | KF128-3P（A / B / GND_ISO） | S8 |")
md.append("| C40 / C41 / C42 | 100 nF（5V 侧）/ 100 nF（ISO 侧）/ 10 µF（ISO 侧） | S8 |")
md.append("| U42 | MCP2515-I/SO（SPI→CAN） | S8 |")
md.append("| U43 | SN65HVD230（3.3 V CAN 收发器） | S8 |")
md.append("| Y2 / C43 / C44 | 8 MHz 晶振 / 22 pF ×2 | S8 |")
md.append("| D41 | PESD1CAN | S8 |")
md.append("| R43 | 120 Ω（CAN 终端） | S8 |")
md.append("| J9 | KF128-3P（CANH / CANL / GND） | S8 |")
md.append("| J1 | 2×12 牛角（板间连接器） | S9 |")
md.append("")
md.append("> 说明：V1.2 表 S1-1 里的 U4 已被屏座占了，所以 AP1501A 这里用 **U30**；R30 起、C30 起、U40 起都是空号。")
md.append("> 屏背光有两种接法，二选一：**方案 A（低边开关，本网表以此为准）** 用 R37+Q30+BL_N；"
          "**方案 B（模组 LED 脚为限流阳极，3.3 V 直驱）** 不装 R37/Q30/BL_N，`LED*` 直接连 `U4.8`。")
md.append("> 若**不加 5 颗 22 Ω 串阻**：删掉 R30–R36 那几行，把 U4.3/4/5/6/7/8/9 的网络名改回带星号的 "
          "`CS*/RESET*/DC*/SDI*/SCK*/LED*/SDO*` 即可（与 MCU 引脚同名直连）。")
md.append("")

for bid, title in blocks:
    md.append("## " + title)
    md.append("")
    md.append("| 网络名 | 连接点 | 备注 |")
    md.append("|---|---|---|")
    ob = OrderedDict()
    for nm, node, note in RB.get(bid, []):
        ob.setdefault(nm, []).append((node, note))
    for nm, nodes in ob.items():
        seen = []
        for node, note in nodes:
            if note and note not in seen:
                seen.append(note)
        md.append("| `%s` | %s | %s |" % (nm, "，".join(n for n, _ in nodes), "；".join(seen)))
    md.append("")

md.append("## 八、网名修正（必做，与补画同行）")
md.append("")
md.append("| 位置 | 现在 | 改成 |")
md.append("|---|---|---|")
md.append("| 屏座 U4 的 3/4/6/7/9 脚 | CS / RESET / SDI / SCK / SDO（无星号） | 按本网表：CS_T / RESET_T / SDI_T / SCK_T / SDO_T（不加串阻则改回 CS* / RESET* / SDI* / SCK* / SDO*） |")
md.append("| 屏座 U4 的 5、8 脚 | DC、LED（无星号） | DC*、LED*（方案 A 时 8 脚改接 BL_N） |")
md.append("| 键盘 74HC165 那一块 | CLK / SH/LD / QH | KEY_CLK / KEY_SHLD / KEY_QH |")
md.append("| 蜂鸣器块 | WARNING | BUZZ_DRV |")
md.append("| MCU 27 脚（GPIO26） | LED_STAT | 删掉这个标签（LED 走 26 脚的 IO25） |")
md.append("| LDO 输出、QFLASH 的 VCC | 3V3 | 3.3V（与 MCU、24C16、低压检测统一） |")
md.append("")

md.append("## 九、单网络纯文本版（可复制）")
md.append("")
md.append("```")
for nm in byname:
    nodes = [n for n, _ in byname[nm]]
    md.append("%-12s %s" % (nm, "  ".join(nodes)))
md.append("```")
md.append("")

io.open(MD, "w", encoding="utf-8").write("\n".join(md))
print("wrote", MD, len(ROWS), "rows")
print("wrote", CSV)
