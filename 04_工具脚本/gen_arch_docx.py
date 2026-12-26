# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""生成《PLC-HMI 一体化终端双核架构与可行性论证 v1.0》."""
import re
from docx import Document
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_TAB_ALIGNMENT
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_ALIGN_VERTICAL
from docx.oxml.ns import qn
from docx.oxml import OxmlElement

OUT = _REPO + r"\01_文档\02_内核\PHM-32A_双核架构与可行性论证_V1.0_20251205.docx"
FIG1 = _REPO + r"\04_工具脚本\figs\fig1_arch.png"
FIG2 = _REPO + r"\04_工具脚本\figs\fig2_timeline.png"

HEI, SONG, KAI, MONO = "黑体", "宋体", "楷体", "Consolas"
TEXT_W = 15.8
TBLPR_ORDER = ["tblStyle", "tblpPr", "tblOverlap", "bidiVisual", "tblStyleRowBandSize",
               "tblStyleColBandSize", "tblW", "jc", "tblCellSpacing", "tblInd", "tblBorders",
               "shd", "tblLayout", "tblCellMar", "tblLook", "tblCaption", "tblDescription"]

doc = Document()
sec = doc.sections[0]
sec.page_height, sec.page_width = Cm(29.7), Cm(21.0)
sec.top_margin, sec.bottom_margin = Cm(2.54), Cm(2.54)
sec.left_margin, sec.right_margin = Cm(2.8), Cm(2.4)


def set_style_font(style, cn=SONG, en="Times New Roman", size=12, bold=False, color=(0, 0, 0)):
    f = style.font
    f.name, f.size, f.bold = en, Pt(size), bold
    f.color.rgb = RGBColor(*color)
    rpr = style.element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts"); rpr.append(rfonts)
    for a in ("w:asciiTheme", "w:hAnsiTheme", "w:eastAsiaTheme", "w:cstheme"):
        if rfonts.get(qn(a)) is not None:
            del rfonts.attrib[qn(a)]
    rfonts.set(qn("w:ascii"), en); rfonts.set(qn("w:hAnsi"), en)
    rfonts.set(qn("w:eastAsia"), cn); rfonts.set(qn("w:cs"), en)


def run_font(run, cn=SONG, en="Times New Roman", size=12, bold=False, color=(0, 0, 0), italic=False):
    run.font.name, run.font.size = en, Pt(size)
    run.bold, run.italic = bold, italic
    run.font.color.rgb = RGBColor(*color)
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts"); rpr.append(rfonts)
    rfonts.set(qn("w:ascii"), en); rfonts.set(qn("w:hAnsi"), en)
    rfonts.set(qn("w:eastAsia"), cn)


def add_rich(p, text, cn=SONG, en="Times New Roman", size=12, color=(0, 0, 0), base_bold=False):
    for tok in re.split(r"(\*\*.+?\*\*|`.+?`)", text):
        if not tok:
            continue
        if tok.startswith("**") and tok.endswith("**"):
            run_font(p.add_run(tok[2:-2]), cn=HEI, en=en, size=size, bold=True, color=color)
        elif tok.startswith("`") and tok.endswith("`"):
            run_font(p.add_run(tok[1:-1]), cn=cn, en=MONO, size=size - 1, color=(0x9B, 0x1C, 0x1C))
        else:
            run_font(p.add_run(tok), cn=cn, en=en, size=size, bold=base_bold, color=color)
    return p


def body(text, indent=True, size=12, space_after=6, line=1.5, align=WD_ALIGN_PARAGRAPH.JUSTIFY):
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.first_line_indent = Pt(size * 2) if indent else Pt(0)
    pf.space_before, pf.space_after = Pt(0), Pt(space_after)
    pf.line_spacing = line
    p.alignment = align
    add_rich(p, text, size=size)
    return p


def clause(text, size=12):
    return body(text, indent=True, size=size, space_after=3)


def bullet(text, size=11):
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.left_indent = Cm(0.95); pf.first_line_indent = Cm(-0.55)
    pf.space_before, pf.space_after = Pt(0), Pt(3)
    pf.line_spacing = 1.4
    p.alignment = WD_ALIGN_PARAGRAPH.JUSTIFY
    add_rich(p, "· " + text, size=size)
    return p


def heading(text, level=1, newpage=False):
    p = doc.add_paragraph(style=f"Heading {level}")
    pf = p.paragraph_format
    pf.space_before = Pt(18 if level == 1 else 12)
    pf.space_after = Pt(10 if level == 1 else 6)
    pf.line_spacing = 1.5
    pf.keep_with_next = True
    if newpage:
        pf.page_break_before = True
    r = p.add_run(text)
    run_font(r, cn=HEI, en="Times New Roman", size=16 if level == 1 else 13.5, bold=True)
    return p


def caption(text):
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.space_before, pf.space_after = Pt(8), Pt(3)
    pf.line_spacing = 1.2
    pf.keep_with_next = True
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    r = p.add_run(text)
    run_font(r, cn=HEI, en="Times New Roman", size=10.5, bold=True)
    return p


def blank(n=1, size=12):
    for _ in range(n):
        p = doc.add_paragraph()
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(0)
        p.paragraph_format.line_spacing = 1.0
        run_font(p.add_run(""), size=size)


def _insert_tblpr(tblPr, el):
    tag = el.tag.split("}")[-1]
    idx = TBLPR_ORDER.index(tag)
    for child in tblPr:
        ct = child.tag.split("}")[-1]
        if ct in TBLPR_ORDER and TBLPR_ORDER.index(ct) > idx:
            child.addprevious(el)
            return
    tblPr.append(el)


def _cell_borders(cell, bottom=True, color="808080", sz=6):
    tcPr = cell._tc.get_or_add_tcPr()
    borders = OxmlElement("w:tcBorders")
    for edge in ("top", "left", "bottom", "right"):
        e = OxmlElement(f"w:{edge}")
        if edge == "bottom" and bottom:
            e.set(qn("w:val"), "single"); e.set(qn("w:sz"), str(sz))
            e.set(qn("w:space"), "0"); e.set(qn("w:color"), color)
        else:
            e.set(qn("w:val"), "single"); e.set(qn("w:sz"), "6")
            e.set(qn("w:space"), "0"); e.set(qn("w:color"), "BFBFBF")
        borders.append(e)
    tcPr.append(borders)


def table(header, rows, widths, size=10, align_center=(), first_col_bold=False):
    total = sum(widths)
    widths = [w * TEXT_W / total for w in widths]
    t = doc.add_table(rows=1 + len(rows), cols=len(header))
    t.alignment = WD_TABLE_ALIGNMENT.CENTER
    t.autofit = False

    tblPr = t._tbl.tblPr
    el = OxmlElement("w:tblW"); el.set(qn("w:type"), "dxa")
    el.set(qn("w:w"), str(int(TEXT_W * 567))); _insert_tblpr(tblPr, el)
    el = OxmlElement("w:tblCellMar")
    for side, val in (("top", 28), ("left", 85), ("bottom", 28), ("right", 85)):
        e = OxmlElement(f"w:{side}"); e.set(qn("w:w"), str(val)); e.set(qn("w:type"), "dxa")
        el.append(e)
    _insert_tblpr(tblPr, el)

    for i, w in enumerate(widths):
        t.columns[i].width = Cm(w)

    def fill(cell, text, bold=False, center=False, fs=None):
        cell.width = Cm(widths[cell_idx])
        cell.vertical_alignment = WD_ALIGN_VERTICAL.CENTER
        p = cell.paragraphs[0]
        pf = p.paragraph_format
        pf.space_before, pf.space_after = Pt(0.5), Pt(0.5)
        pf.line_spacing = 1.0
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER if center else WD_ALIGN_PARAGRAPH.LEFT
        add_rich(p, str(text), size=fs or size, base_bold=bold)

    # 表头
    for cell_idx, txt in enumerate(header):
        cell = t.rows[0].cells[cell_idx]
        fill(cell, txt, bold=True, center=True)
        tcPr = cell._tc.get_or_add_tcPr()
        shd = OxmlElement("w:shd")
        shd.set(qn("w:val"), "clear"); shd.set(qn("w:color"), "auto")
        shd.set(qn("w:fill"), "E8EEF7")
        tcPr.append(shd)
    trPr = t.rows[0]._tr.get_or_add_trPr()
    th = OxmlElement("w:tblHeader"); trPr.append(th)

    for r_i, row in enumerate(rows, start=1):
        for cell_idx, val in enumerate(row):
            cell = t.rows[r_i].cells[cell_idx]
            fill(cell, val, bold=(first_col_bold and cell_idx == 0),
                 center=(cell_idx in align_center))

    for r in t.rows:
        for c in r.cells:
            _cell_borders(c)
        trp = r._tr.get_or_add_trPr()
        cs = OxmlElement("w:cantSplit")
        trp.insert(0, cs)

    if len(rows) <= 8:
        for r_ in t.rows[:-1]:
            for c_ in r_.cells:
                for p_ in c_.paragraphs:
                    p_.paragraph_format.keep_with_next = True

    sp = doc.add_paragraph()
    sp.paragraph_format.space_before = Pt(0)
    sp.paragraph_format.space_after = Pt(4)
    sp.paragraph_format.line_spacing = 1.0
    run_font(sp.add_run(""), size=1)
    return t


def figure(path, width_cm=15.6, cap=None):
    p = doc.add_paragraph()
    p.paragraph_format.space_before = Pt(6)
    p.paragraph_format.space_after = Pt(2)
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.keep_with_next = True
    p.add_run().add_picture(path, width=Cm(width_cm))
    if cap:
        c = doc.add_paragraph()
        c.paragraph_format.space_before = Pt(2)
        c.paragraph_format.space_after = Pt(8)
        c.paragraph_format.line_spacing = 1.2
        c.alignment = WD_ALIGN_PARAGRAPH.CENTER
        run_font(c.add_run(cap), cn=HEI, size=10.5, bold=True)


# ---------------------------------------------------------------- 样式
sec.different_first_page_header_footer = True
set_style_font(doc.styles["Normal"], cn=SONG, size=12)
for lvl, sz in ((1, 16), (2, 13.5)):
    set_style_font(doc.styles[f"Heading {lvl}"], cn=HEI, size=sz, bold=True)

# 页眉
hp = sec.header.paragraphs[0]
hp.paragraph_format.space_after = Pt(2)
hp.paragraph_format.tab_stops.add_tab_stop(Cm(TEXT_W), WD_TAB_ALIGNMENT.RIGHT)
r = hp.add_run("PHM-32A 设备状态监测与故障预警终端　双核架构与可行性论证")
run_font(r, cn=SONG, size=9, color=(0x40, 0x40, 0x40))
r = hp.add_run("\tv1.0")
run_font(r, cn=SONG, size=9, color=(0x40, 0x40, 0x40))
pPr = hp._p.get_or_add_pPr()
pbdr = OxmlElement("w:pBdr")
bt = OxmlElement("w:bottom")
bt.set(qn("w:val"), "single"); bt.set(qn("w:sz"), "6")
bt.set(qn("w:space"), "1"); bt.set(qn("w:color"), "8080A0")
pbdr.append(bt); pPr.append(pbdr)

# 页脚
fp = sec.footer.paragraphs[0]
fp.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = fp.add_run("第 "); run_font(r, cn=SONG, size=9)
fld = OxmlElement("w:fldSimple"); fld.set(qn("w:instr"), "PAGE")
r2 = OxmlElement("w:r"); t2 = OxmlElement("w:t"); t2.text = "1"
r2.append(t2); fld.append(r2); fp._p.append(fld)
r = fp.add_run(" 页　共 "); run_font(r, cn=SONG, size=9)
fld2 = OxmlElement("w:fldSimple"); fld2.set(qn("w:instr"), "NUMPAGES")
r3 = OxmlElement("w:r"); t3 = OxmlElement("w:t"); t3.text = "1"
r3.append(t3); fld2.append(r3); fp._p.append(fld2)
r = fp.add_run(" 页"); run_font(r, cn=SONG, size=9)

# ---------------------------------------------------------------- 封面
blank(2)
p = doc.add_paragraph(); p.alignment = WD_ALIGN_PARAGRAPH.CENTER
run_font(p.add_run("基于 RP2350B 的生产设备状态监测与故障预警终端"), cn=KAI, size=13,
         color=(0x44, 0x44, 0x44))
blank(1)
p = doc.add_paragraph(); p.alignment = WD_ALIGN_PARAGRAPH.CENTER
run_font(p.add_run("双核架构与可行性论证"), cn=HEI, size=30, bold=True)
blank(1)
p = doc.add_paragraph(); p.alignment = WD_ALIGN_PARAGRAPH.CENTER
run_font(p.add_run("Dual-Core Architecture & Feasibility Study"), cn=SONG, size=12,
         color=(0x60, 0x60, 0x60))
blank(3)
for label, val in (("文件编号", "PHM-32A-ARCH-002"), ("版　　本", "V1.0"),
                   ("编　　制", "PHM 项目组　（学号略）"), ("指导教师", "指导教师")):
    p = doc.add_paragraph()
    p.paragraph_format.tab_stops.add_tab_stop(Cm(6.4), WD_TAB_ALIGNMENT.RIGHT)
    p.paragraph_format.space_after = Pt(6)
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    run_font(p.add_run(f"{label}　　{val}"), cn=SONG, size=11)
blank(3)
p = doc.add_paragraph(); p.alignment = WD_ALIGN_PARAGRAPH.CENTER
run_font(p.add_run("2025 年 12 月"), cn=SONG, size=11)

# ---------------------------------------------------------------- 正文
heading("一、结论先行", 1, newpage=True)
body("本文件回答一个问题：在**不使用任何未经上游合并的内核补丁**的前提下，RP2350B 能否真正跑起"
     "“Core 0 硬实时 + Core 1 交互”的双核架构？结论是可以，但路线要从 Zephyr 换成 **FreeRTOS（Raspberry Pi 官方 SMP 移植）**。")

heading("1.1　选型结论", 2)
clause("（1）内核采用 FreeRTOS-Kernel（`raspberrypi/FreeRTOS-Kernel` 分支）的 RP2350 移植，"
       "配置 `configNUMBER_OF_CORES = 2` 启用 SMP，用任务亲和（`vTaskCoreAffinitySet`）把任务钉死在指定核上，"
       "从而得到“L4 代码的 SMP + L5 行为的 AMP”。")
clause("（2）Core 0 只跑实时链（采样、FFT、PLC 扫描、判据、喂狗），Core 1 只跑交互链"
       "（LVGL、Modbus、Flash 记录、参数下发），两核之间只通过三条明确通道交换数据，互不阻塞。")
clause("（3）任务书写的是“Zephyr RTOS 线程划分、Core 0 硬实时、Core 1 LVGL”。"
       "Zephyr 在 RP2350 上目前只支持单核（官方板级文档与社区确认），要双核只能等未合并的 AMP 补丁。"
       "本方案选择“真双核 + 换内核”，并把这一偏差写成书面说明请导师签字——这是**取舍**，不是隐瞒。")

heading("1.2　必须请导师确认的三处偏差", 2)
caption("表 1-1　与任务书指标的偏差及理由")
table(
    ["序号", "任务书原文", "本方案", "理由与依据"],
    [
        ["1", "Zephyr RTOS 线程划分，Core 0 / Core 1 双核分工",
         "FreeRTOS SMP，双核 + 任务亲和",
         "Zephyr 对 RP2350 仅单核；AMP 补丁（PR #90922、#94502）未合并。FreeRTOS SMP 移植随 Pico SDK 提供"],
        ["2", "振动采样建议 12.8 kS/s",
         "3.2 kS/s（512 点、50% 重叠、Hann 窗）",
         "ADXL345 的 ODR 上限 3200 Hz，物理上做不到 12.8 kS/s；任务书允许按实验室条件调整"],
        ["3", "分析频带 0–2 kHz",
         "0–1.6 kHz",
         "由 3.2 kS/s 按奈奎斯特准则决定；坚持 2 kHz 须换 ICM-42688-P 或模拟链路（已留焊盘）"],
    ],
    widths=[1.1, 4.2, 3.8, 6.7],
    size=9,
    align_center={0},
)

heading("二、需求与可计算约束", 1)
body("把任务书里的“形容词指标”翻译成 CPU 能算的量，是可行性论证的第一步。下表只保留会消耗 CPU 时间的条目。")
caption("表 2-1　指标 → 可计算约束")
table(
    ["指标", "任务书要求", "换算成工程量", "对 CPU 的含义"],
    [
        ["PLC 扫描", "≤10 ms", "10 ms 一个节拍，全部逻辑在节拍内完成", "每 10 ms 必须交出约 1.9 ms，抖动 <10 µs"],
        ["阈值报警", "≤1 s", "从超限到 DO 动作", "判据在扫描节拍内完成即可，余量充足"],
        ["趋势预警", "≤10 s", "滑动窗口统计", "由 1 Hz 的温度/特征序列计算，可放低优先级"],
        ["振动分析", "0–2 kHz、512 点、50% 重叠", "每 80 ms 出一帧特征", "12.5 帧/s × 约 1 ms = 1.3% CPU"],
        ["HMI", "800×480、LVGL", "30 fps 局部刷新", "每帧约 3 ms，占 9% CPU（核 1）"],
        ["通信", "Modbus RTU 从站", "115200 8N1，一次事务 ≈5.5 ms", "100 ms 一轮，占 5.5% CPU（核 1）"],
        ["报警历史", "≥10000 条", "48 B/条 → 480 KB", "写 Flash 8 ms/次，500 ms 一次，占 1.6% CPU"],
    ],
    widths=[2.2, 4.4, 4.6, 4.6],
    size=9,
    align_center={0},
)

heading("三、候选路线论证", 1, newpage=True)
body("“双核”在 RP2350 上至少有四条落地路径，代价差别很大。以下逐条给出证据与判定。")

heading("3.1　四条路线", 2)
clause("**路线 A：Zephyr AMP（上游补丁）**。给两颗 M33 各编一个镜像，CPU0 启动 CPU1，核间用 mailbox。"
       "功能上最贴近任务书，但补丁（PR #90922、#94502）至今未合并，意味着要自己维护内核补丁分支；"
       "毕设周期内一旦上游重构，问题不可控。**判定：不可取。**")
clause("**路线 B：Zephyr 单核 + 逻辑域**。一层调度器里用优先级域模拟两核分工。实现最省事，也能满足 ≤10 ms 与 ≤1 s，"
       "但核心指标“双核分工”名存实亡，答辩时无法展示两核并行。**判定：保底方案，不作为首选。**")
clause("**路线 C：FreeRTOS SMP（官方移植）**。`configNUMBER_OF_CORES = 2` 后内核在两个核上对称调度，"
       "`vTaskCoreAffinitySet()` 把任务钉死在某核，行为退化为 AMP，而同步原语（队列、信号量、任务通知）依旧由内核统一提供。"
       "该移植由 Raspberry Pi 维护、随 Pico SDK 发布。**判定：首选。**")
clause("**路线 D：Pico SDK 裸机双核**。Core 0 一个 10 ms 循环，Core 1 一个 LVGL 循环，核间用 SIO 硬件 FIFO。"
       "确定性最好、代码最少，但没有 RTOS 语义（任务、队列、超时），与任务书“RTOS 线程划分”差距最大。"
       "**判定：最终回退方案。**")

heading("3.2　对比", 2)
caption("表 3-1　四条路线对比")
table(
    ["维度", "A  Zephyr AMP", "B  Zephyr 单核", "C  FreeRTOS SMP", "D  裸机双核"],
    [
        ["真双核并行", "是", "否", "是", "是"],
        ["上游支持", "未合并补丁", "官方支持", "官方移植（随 Pico SDK）", "官方（Pico SDK）"],
        ["RTOS 语义", "完整", "完整", "完整（队列/信号量/通知）", "无"],
        ["实时性可控度", "高（但补丁不稳）", "高", "高（临界区略长）", "最高"],
        ["跨核通信", "mailbox 补丁", "不涉及", "内核队列 + 硬件 FIFO", "SIO FIFO + 自建环形缓冲"],
        ["学习成本", "高", "中", "中", "低"],
        ["毕设风险", "高（上游变动）", "低但指标不符", "中低", "低但偏离任务书"],
        ["结论", "排除", "保底", "采用", "回退"],
    ],
    widths=[2.6, 3.2, 3.0, 3.6, 3.4],
    size=8.5,
    align_center={1, 2, 3, 4},
    first_col_bold=True,
)

heading("3.3　为什么 FreeRTOS SMP 在 RP2350 上“够硬”", 2)
clause("（1）两颗 Cortex-M33 完全对称，共享 520 KB SRAM、外设与 32 个硬件自旋锁，"
       "SMP 是这颗芯片的原生用法，不是硬凑。")
clause("（2）RP2350 的 SRAM 直通 CPU，跨核共享数据不存在 Cache 一致性问题，"
       "只需注意编译器的内存序（用 `atomic_*` 与 `__dmb()`），这比带 Cache 的 MCU 简单一个数量级。")
clause("（3）`heap_3`（包装 newlib malloc）在双核下存在跨核自旋锁死锁的公开报告"
       "（pico-sdk issue #1646）。规避手段明确——用 `heap_4`、运行期不做动态分配、所有任务栈与队列在编译期静态分配。")
clause("（4）M33 的 NVIC 中断延迟 12 个周期（150 MHz 下 80 ns），"
       "SMP 临界区额外开销是几十纳秒级的自旋；10 ms 周期、10 µs 抖动目标留有两个数量级余量。")

heading("四、选定架构", 1, newpage=True)
heading("4.1　任务与核分配", 2)
figure(FIG1, 15.4, "图 4-1　双核任务分配与数据流")

caption("表 4-1　任务表（红色为实时链，必须在 Core 0）")
table(
    ["任务", "所属核", "优先级", "周期 / 事件", "最坏执行时间", "栈", "职责"],
    [
        ["`t_plc_scan`", "Core 0", "24（最高）", "10 ms 定时", "1.9 ms", "2 KB", "输入刷新 → 虚拟机 → 输出 → 判据 → 喂狗"],
        ["`t_vib_acq`", "Core 0", "20", "80 ms（512 点 / 50% 重叠）", "1.0 ms（DMA 期间不占 CPU）", "4 KB", "SPI-DMA 取数、Hann 窗、RFFT、特征提取"],
        ["`t_temp`", "Core 0", "12", "100 ms", "0.05 ms", "1 KB", "ADC 采样、滑动平均、超限初判"],
        ["`t_lvgl`", "Core 1", "8", "5 ms 轮询 / 30 fps", "3 ms", "12 KB", "`lv_timer_handler`、页面切换、触摸响应"],
        ["`t_modbus`", "Core 1", "6", "事件（UART 中断唤醒）", "5.5 ms", "3 KB", "Modbus RTU 从站、寄存器映射"],
        ["`t_log`", "Core 1", "4", "500 ms 或事件", "8 ms", "2 KB", "报警/事件写 Flash 环形区、磨损均衡"],
        ["`t_wd`", "Core 1", "2", "50 ms", "0.1 ms", "1 KB", "检查 Core 0 心跳、超时置安全态、喂硬件狗"],
        ["`t_idle`", "两核", "0", "空闲", "—", "1 KB", "低功耗/统计"],
    ],
    widths=[2.4, 1.4, 1.5, 3.2, 3.0, 1.5, 5.2],
    size=8.5,
    align_center={1, 2, 5},
)

heading("4.2　并行时序", 2)
body("下图是一个 200 ms 窗口内两核的实际占用。关键点：Core 0 的振动帧（DMA 5.5 ms + FFT 0.7 ms）与 Core 1 的 LVGL、"
     "Modbus 完全错开，两核没有互相等待的时刻。")
figure(FIG2, 15.6, "图 4-2　双核并行时序（200 ms 窗口）")

heading("五、可行性量化论证", 1)
heading("5.1　CPU 时间预算", 2)
caption("表 5-1　每核 CPU 占用（最坏情况）")
table(
    ["核", "构成", "每周期耗时", "周期", "占用率"],
    [
        ["Core 0", "PLC 扫描（输入/虚拟机/输出/判据/喂狗）", "1.9 ms", "10 ms", "19.0%"],
        ["Core 0", "振动采集 + FFT + 特征（12.5 帧/s）", "1.0 ms", "80 ms", "1.3%"],
        ["Core 0", "温度采样 + 滑动平均", "0.05 ms", "100 ms", "0.05%"],
        ["Core 0", "合计（含中断开销 0.5%）", "—", "—", "**≈21%**"],
        ["Core 1", "LVGL 渲染（30 fps）", "3 ms", "33 ms", "9.1%"],
        ["Core 1", "Modbus 事务", "5.5 ms", "100 ms", "5.5%"],
        ["Core 1", "Flash 记录", "8 ms", "500 ms", "1.6%"],
        ["Core 1", "看门狗 + 空闲统计", "0.1 ms", "50 ms", "0.2%"],
        ["Core 1", "合计（含 DMA 与协议栈开销）", "—", "—", "**≈18%**"],
    ],
    widths=[1.8, 7.0, 2.4, 2.2, 2.4],
    size=9,
    align_center={0, 2, 3, 4},
)
body("两核合计不到 40%，余量足以吸收 LVGL 的全屏重绘（15.4 ms）与 Modbus 长帧。剩下的余量留给后期加功能，"
     "不需要再优化。")

heading("5.2　内存预算", 2)
caption("表 5-2　SRAM 分配（520 KB）")
table(
    ["用途", "大小", "说明"],
    [
        ["FreeRTOS 堆（`heap_4`）", "96 KB", "任务栈与内核对象全部静态分配，运行期不 malloc"],
        ["LVGL 双缓冲", "102 KB", "2 × 800×32 px × 2 B"],
        ["采样环形缓冲", "24 KB", "8 帧 × 512 点 × 6 B（原始三轴）"],
        ["FFT 与特征工作区", "10 KB", "512 点 float32 + 复数缓冲 + 窗表"],
        ["应用与驱动", "110 KB", "协议栈、Flash 写缓冲、Modbus 寄存器镜像"],
        ["余量", "**178 KB（34%）**", "留给调试与后续功能"],
    ],
    widths=[4.6, 2.6, 8.6],
    size=9,
    align_center={1},
)

heading("5.3　显示带宽核算", 2)
body("8080 并口 16 位，`LCD_WR` 周期 40 ns（25 MHz）时每像素 40 ns：全屏 800×480 = 384 000 px → 15.4 ms；"
     "LVGL 单次刷 800×32 = 25 600 px → 1.0 ms。30 fps 下屏幕刷新只占 Core 1 的 9%，且由 PIO + DMA 搬运，"
     "CPU 只在填缓冲时介入。**结论：屏幕不是瓶颈。**")

heading("5.4　抖动来源与对策", 2)
caption("表 5-3　10 µs 抖动目标的威胁与对策")
table(
    ["威胁", "量级", "对策"],
    [
        ["中断响应延迟", "80 ns（12 周期）", "实时中断优先级设为最高，ISR 只清标志"],
        ["SMP 自旋锁临界区", "几十 ns ~ 数 µs", "Core 0 不用互斥量/队列阻塞；共享数据用无锁环形缓冲"],
        ["Flash XIP 取指等待", "可达数十 µs（Cache 未命中）", "实时链代码放 RAM（`__time_critical_func` / 复制到 SRAM）"],
        ["DMA 抢总线", "与 CPU 争 SRAM 端口", "振动 DMA 用乒乓缓冲，避开 10 ms 扫描边界"],
        ["动态内存分配", "不可预测", "运行期禁止 malloc/free，全部静态分配"],
    ],
    widths=[4.4, 4.6, 6.8],
    size=9,
)

heading("六、跨核通信与一致性", 1)
caption("表 6-1　三条数据通道")
table(
    ["通道", "方向", "实现", "数据粒度", "为什么这样做"],
    [
        ["采样块", "Core 0 → Core 0（同核流水）", "无锁 SPSC 环形缓冲", "512 点 × 6 B", "采集与 FFT 在同核，用环形缓冲解耦 DMA 与计算"],
        ["特征快照", "Core 0 → Core 1", "双缓冲 + 序号（seqlock）", "约 64 B 结构体", "HMI 读特征只读不阻塞，读失败重试，绝不加锁"],
        ["事件 / 命令", "双向", "FreeRTOS 队列（`xQueueSend` / 任务通知）", "定长消息", "低频、允许阻塞，交给内核处理跨核唤醒"],
    ],
    widths=[2.6, 3.6, 4.6, 2.6, 5.0],
    size=8.5,
    align_center={0},
)
body("一致性只靠两条纪律：**单写者原则**（一块数据只有一个核写）与**序号校验**（读者校验前后序号一致，不一致就重读）。"
     "RP2350 无数据 Cache，因此不需要任何 Cache 维护指令，这是双核方案在这颗芯片上最省心的地方。")

heading("七、启动、看门狗与失效处理", 1)
clause("（1）`main()` 首先初始化时钟、GPIO、外设 → 创建全部任务与队列（静态）→ `vTaskStartScheduler()`。"
       "SMP 移植层在启动调度器时拉起 Core 1，应用不必自己调用 `multicore_launch_core1()`。")
clause("（2）`t_plc_scan` 每次扫描结束把 `g_scan_tick` 加一（`atomic_uint`）。")
clause("（3）`t_wd` 每 50 ms 检查一次，若连续 3 次发现 `g_scan_tick` 未变化（>30 ms 未扫描），"
       "立即把所有 DO 置安全态、蜂鸣器长鸣、写事件日志，并停止喂硬件狗，让系统复位。")
clause("（4）硬件看门狗超时 500 ms，只在 `t_wd` 判定正常时喂。Core 1 自己卡死时，`t_wd` 不喂狗，硬件复位兜底。")
clause("（5）复位后 DO 全断开、继电器不吸合，直到人工确认。这条与《设计规范》3.4 条一致。")

heading("八、验证计划与判据", 1, newpage=True)
body("可行性不靠论证靠实测。下面四个里程碑按顺序做，每个都有可测量的通过判据；任何一项不达标，就按第九章回退。")
caption("表 8-1　里程碑与通过判据")
table(
    ["阶段", "内容", "通过判据", "工具", "预计"],
    [
        ["M1", "双核最小系统：两核各自点灯、SIO FIFO 互发计数", "两核计数独立递增、通信无丢包", "逻辑分析仪", "1 天"],
        ["M2", "10 ms 扫描 + GPIO 打点，测周期与抖动", "周期 10 ms ±10 µs，连续 1 h 无异常", "示波器", "2 天"],
        ["M3", "ADXL345 → 环形缓冲 → FFT → 特征 → 屏幕显示", "特征值随振动强度单调变化，无丢帧", "振动台 / 手摇", "3 天"],
        ["M4", "注入阶跃超限信号 → DO 动作", "端到端 ≤1 s（目标 300 ms）", "信号源 + 示波器双通道", "2 天"],
    ],
    widths=[1.2, 6.4, 5.0, 3.4, 1.6],
    size=9,
    align_center={0, 4},
)
body("M2 是整份论证的“生死线”：只要 10 µs 抖动达标，其余指标都是宽松的。若 M2 不达标，先按表 5-3 逐项排查，"
     "仍不达标则启用第九章的回退路径。")

heading("九、风险与回退", 1)
caption("表 9-1　主要风险")
table(
    ["风险", "触发条件", "影响", "回退动作"],
    [
        ["SMP 抖动超标", "M2 实测 >10 µs", "PLC 扫描周期不可信", "关掉 SMP（`configNUMBER_OF_CORES=1`），Core 1 改裸机循环，代码结构不变"],
        ["FreeRTOS 双核死锁", "运行期出现互等", "系统假死", "禁用 `heap_3`、改 `heap_4`、禁止运行期 malloc；仍复现则退路线 D"],
        ["LVGL 占用过高", "Core 1 占用 >60%", "界面卡顿、Modbus 超时", "降帧率至 20 fps、缩小脏矩形、改用单缓冲"],
        ["ADXL345 带宽不足", "测不到 1 kHz 以上故障特征", "频域判据失效", "换 ICM-42688-P（ODR 32 kHz），硬件预留焊盘"],
        ["Flash 写入阻塞界", "写 8 ms 期间掉帧", "HMI 顿挫", "写操作拆成 2 KB 分片、放到最低优先级"],
    ],
    widths=[3.2, 4.4, 3.6, 4.6],
    size=8.5,
)

heading("十、下一步：原理图怎么画", 1)
body("本文件通过后进入原理图设计。分工是：我出电路与连线（画法说明 + 网表），你在 EDA 里落图并做 PCB。"
     "下面这张分页规划就是“图纸目录”，先定页再定器件，避免画到一半发现少一页。")

caption("表 10-1　原理图分页规划（A3，共 8 页）")
table(
    ["页", "内容", "关键器件", "这一页最容易错的地方"],
    [
        ["S1", "电源入口与隔离", "保险丝、SMBJ36A、共模电感、隔离 DC-DC、3.3 V LDO",
         "24 V 与 GND_ISO 的隔离带要留 ≥8 mm，跨带处不得走线"],
        ["S2", "主控最小系统", "RP2350B 核心板（或芯片 + 12 MHz 晶振 + QSPI Flash）",
         "BOOT/RUN 按键、SWD 排针、USB 6 pin FPC 一项都不能省"],
        ["S3", "显示与触摸", "40 pin FPC 座、背光升压（MP3302）、触摸 SPI 上拉",
         "LCD_D0–D15 必须连续接同一组 GPIO，DC/WR/CS/RST 单独成组"],
        ["S4", "振动与温度", "ADXL345 模块座 + 5 pin 兼容焊盘、NTC 分压 + RC",
         "SPI 走线短于 5 cm；NTC 分压中点加 100 nF 到 AGND"],
        ["S5", "隔离 RS485", "ADM2483、SM712、120 Ω 终端、隔离电源",
         "隔离侧地只能叫 GND_ISO；A/B 串 PTC 并 TVS"],
        ["S6", "DI / DO", "4 路光耦输入、4 路继电器驱动（ULN2003）、续流二极管",
         "DO 上电必须断开（安全态），驱动前加下拉"],
        ["S7", "人机与状态", "蜂鸣器、状态 LED、复位按键、调试串口",
         "蜂鸣器用三极管驱动，不要直连 GPIO"],
        ["S8", "连接器与丝印", "板间牛角座 J1/J1P、测试点、安装孔",
         "Pin 1 丝印、防呆缺口、板角“项目名 V1.0 + 日期”"],
    ],
    widths=[1.0, 3.4, 5.4, 6.0],
    size=8.5,
    align_center={0},
)

heading("10.1　你在 EDA 里按这个顺序画", 2)
clause("（1）先建工程与图纸框架：8 张图页、统一的图框与标题栏，页名与上表一致（S1…S8）。")
clause("（2）从 S1 开始：电源是整个系统的地基，先把 24 V→5 V→3.3 V 与隔离电源画通，再画别的。")
clause("（3）S2 只放接插件与去耦：如果买现成核心板，你只需要 4 组 2×8 排母 + 去耦电容；"
       "如果自己画最小系统，按 RP2350 数据手册的参考电路抄，QSPI 走线等长。")
clause("（4）S3–S6 每页只做一件事：一页一类接口，电源与地按页就近去耦，不让一条网络跨三页。")
clause("（5）命名一次到位：所有网络按《设计规范》1.1 条命名（`LCD_D0`、`LCD_WR`、`PWR_24V_ISO`），"
       "画完不要再改名——改名就是三表不一致的开始。")
clause("（6）每页画完立刻跑 ERC，把“未连接引脚”“电源引脚未驱动”清干净；最后导出 BOM 与网表，"
       "与《核心主控引脚分配表》逐行核对。")

heading("10.2　需要你先定的三件事", 2)
body("这三件事决定 S2 页怎么画，请在动手前给个答复：**① EDA 用哪个**（立创 EDA 专业版 / Altium / KiCad）；"
     "**② 主控用现成核心板还是自己画芯片级最小系统**（前者省两周，后者更像“自研板”）；"
     "**③ 板子外形限制**（是否要装进现成机箱、屏幕与主板的相对位置）。")

# ---------------------------------------------------------------- 附录
heading("附录 A　关键参数速查", 1, newpage=True)
caption("表 A-1　参数速查")
table(
    ["项目", "取值", "来源"],
    [
        ["内核 / 主频", "双 Cortex-M33 / 150 MHz", "RP2350 数据手册"],
        ["SRAM / Flash", "520 KB / 16 MB（QSPI）", "RP2350B 核心板"],
        ["FreeRTOS 版本", "V11.x（raspberrypi 分支）", "随 Pico SDK 2.x 提供"],
        ["内核配置", "`configNUMBER_OF_CORES=2`、`configUSE_CORE_AFFINITY=1`、`heap_4`", "本方案"],
        ["PLC 节拍", "10 ms（硬件定时器唤醒）", "任务书指标 7"],
        ["振动采样", "3.2 kS/s、512 点、50% 重叠、Hann", "任务书指标 5（已调整）"],
        ["FFT", "CMSIS-DSP `arm_rfft_fast_f32`，512 点", "Pico SDK 自带"],
        ["屏幕", "800×480，8080 16 位，25 MHz", "TK043F1536 / LG4573B"],
        ["LVGL", "v9.x，双缓冲 800×32", "—"],
    ],
    widths=[3.6, 7.4, 4.8],
    size=9,
    align_center={0},
)

heading("附录 B　依据与出处", 2)
bullet("Zephyr 板级文档对 RP2350 的说明：单核运行，“running code on the second core is not supported”；"
       "双核 AMP 补丁见 zephyrproject-rtos/zephyr PR #90922、#94502（均未合并）。")
bullet("FreeRTOS-Kernel（raspberrypi 分支）Release 2.0.0 说明：以 `configNUMBER_OF_CORES` 区分 SMP（=2）与非 SMP（=1），"
       "并支持“在任一核上运行 FreeRTOS”。")
bullet("pico-sdk issue #1646：`FreeRTOS-Kernel-Heap3` 在双核下存在跨核自旋锁死锁，建议避免 `heap_3`。")
bullet("RP2350 数据手册：双 Cortex-M33、520 KB SRAM、32 个硬件自旋锁、SIO FIFO、无数据 Cache。")

doc.save(OUT)
print("saved", OUT)
