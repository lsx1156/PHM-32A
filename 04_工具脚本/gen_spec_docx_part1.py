# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""生成《PHM-32A 设备状态监测与故障预警终端　架构设计规范 (v0.1)》Word 文档 —— 骨架部分。"""
import re
from docx import Document
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_TAB_ALIGNMENT
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_ALIGN_VERTICAL
from docx.oxml.ns import qn
from docx.oxml import OxmlElement

OUT = _REPO + r"\01_文档\00_规范\PHM-32A_架构设计规范_V0.3_20251206.docx"

HEI = "黑体"
SONG = "宋体"
KAI = "楷体"
MONO = "Consolas"

TEXT_W = 15.8  # cm，正文可用宽度


# ---------------------------------------------------------------- 字体
def set_style_font(style, cn=SONG, en="Times New Roman", size=12, bold=False, color=(0, 0, 0)):
    f = style.font
    f.name = en
    f.size = Pt(size)
    f.bold = bold
    f.color.rgb = RGBColor(*color)
    rpr = style.element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.append(rfonts)
    for attr in ("w:asciiTheme", "w:hAnsiTheme", "w:eastAsiaTheme", "w:cstheme"):
        if rfonts.get(qn(attr)) is not None:
            del rfonts.attrib[qn(attr)]
    rfonts.set(qn("w:ascii"), en)
    rfonts.set(qn("w:hAnsi"), en)
    rfonts.set(qn("w:eastAsia"), cn)
    rfonts.set(qn("w:cs"), en)


def run_font(run, cn=SONG, en="Times New Roman", size=12, bold=False, color=(0, 0, 0), italic=False):
    run.font.name = en
    run.font.size = Pt(size)
    run.bold = bold
    run.italic = italic
    run.font.color.rgb = RGBColor(*color)
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.append(rfonts)
    rfonts.set(qn("w:ascii"), en)
    rfonts.set(qn("w:hAnsi"), en)
    rfonts.set(qn("w:eastAsia"), cn)


def add_rich(p, text, cn=SONG, en="Times New Roman", size=12, color=(0, 0, 0), base_bold=False):
    """支持 **加粗** 与 `等宽` 两种行内标记。"""
    for tok in re.split(r"(\*\*.+?\*\*|`.+?`)", text):
        if not tok:
            continue
        if tok.startswith("**") and tok.endswith("**"):
            r = p.add_run(tok[2:-2])
            run_font(r, cn=HEI, en=en, size=size, bold=True, color=color)
        elif tok.startswith("`") and tok.endswith("`"):
            r = p.add_run(tok[1:-1])
            run_font(r, cn=cn, en=MONO, size=size - 1, color=(0x9B, 0x1C, 0x1C))
        else:
            r = p.add_run(tok)
            run_font(r, cn=cn, en=en, size=size, bold=base_bold, color=color)
    return p


# ---------------------------------------------------------------- 段落
def body(text, indent=True, size=12, space_after=6, line=1.5, align=WD_ALIGN_PARAGRAPH.JUSTIFY, bold=False):
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.first_line_indent = Pt(size * 2) if indent else Pt(0)
    pf.space_before = Pt(0)
    pf.space_after = Pt(space_after)
    pf.line_spacing = line
    p.alignment = align
    add_rich(p, text, size=size, base_bold=bold)
    return p


def clause(text, size=12):
    return body(text, indent=True, size=size, space_after=3)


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
    size = {1: 16, 2: 14, 3: 12}[level]
    run_font(r, cn=HEI, en="Times New Roman", size=size, bold=True)
    return p


def caption(text):
    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(4)
    p.paragraph_format.space_after = Pt(3)
    p.paragraph_format.keep_with_next = True
    r = p.add_run(text)
    run_font(r, cn=HEI, en="Times New Roman", size=10.5, bold=True)
    return p


def blank(n=1, size=12):
    for _ in range(n):
        p = doc.add_paragraph()
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(0)
        p.paragraph_format.line_spacing = 1.0
        r = p.add_run("")
        run_font(r, size=size)


# ---------------------------------------------------------------- 表格
def shade(cell, hexcolor):
    tcPr = cell._tc.get_or_add_tcPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), hexcolor)
    tcPr.append(shd)


def cell_borders(cell, bottom=True, color="808080", sz="6"):
    tcPr = cell._tc.get_or_add_tcPr()
    borders = OxmlElement("w:tcBorders")
    for name in ("top", "left", "bottom", "right"):
        el = OxmlElement(f"w:{name}")
        if name == "bottom" and bottom:
            el.set(qn("w:val"), "single")
            el.set(qn("w:sz"), sz)
            el.set(qn("w:space"), "0")
            el.set(qn("w:color"), color)
        else:
            el.set(qn("w:val"), "nil")
        borders.append(el)
    tcPr.append(borders)


TBLPR_ORDER = ["tblStyle", "tblpPr", "tblOverlap", "bidiVisual", "tblStyleRowBandSize",
               "tblStyleColBandSize", "tblW", "jc", "tblCellSpacing", "tblInd", "tblBorders",
               "shd", "tblLayout", "tblCellMar", "tblLook", "tblCaption", "tblDescription"]


def insert_tblpr(tblPr, el):
    """按 OOXML schema 顺序插入 tblPr 子元素，避免被渲染器忽略。"""
    tag = el.tag.split("}")[-1]
    idx = TBLPR_ORDER.index(tag)
    for child in list(tblPr):
        ctag = child.tag.split("}")[-1]
        if ctag in TBLPR_ORDER and TBLPR_ORDER.index(ctag) > idx:
            child.addprevious(el)
            return el
    tblPr.append(el)
    return el


def table_borders(t, color="808080", sz="4", only_bottom=False):
    tblPr = t._tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    names = ("bottom",) if only_bottom else ("top", "left", "bottom", "right", "insideH", "insideV")
    for name in ("top", "left", "bottom", "right", "insideH", "insideV"):
        el = OxmlElement(f"w:{name}")
        if name in names:
            el.set(qn("w:val"), "single")
            el.set(qn("w:sz"), sz)
            el.set(qn("w:space"), "0")
            el.set(qn("w:color"), color)
        else:
            el.set(qn("w:val"), "none")
            el.set(qn("w:sz"), "0")
            el.set(qn("w:space"), "0")
            el.set(qn("w:color"), "auto")
        borders.append(el)
    insert_tblpr(tblPr, borders)


def table(headers, rows, widths=None, size=10.5, header_fill="D9E2F3", align_center=None):
    t = doc.add_table(rows=1, cols=len(headers))
    t.style = "Table Grid"
    t.alignment = WD_TABLE_ALIGNMENT.CENTER
    t.autofit = False

    # 固定布局（autofit=False 已写入 tblLayout fixed）
    tblPr = t._tbl.tblPr
    mar = OxmlElement("w:tblCellMar")
    for name, val in (("top", 40), ("left", 90), ("bottom", 40), ("right", 90)):
        el = OxmlElement(f"w:{name}")
        el.set(qn("w:w"), str(val))
        el.set(qn("w:type"), "dxa")
        mar.append(el)
    insert_tblpr(tblPr, mar)

    # 宽度归一化到正文宽度
    if not widths:
        widths = [TEXT_W / len(headers)] * len(headers)
    total = sum(widths)
    widths = [w * TEXT_W / total for w in widths]
    for i, w in enumerate(widths):
        t.columns[i].width = Cm(w)

    hdr = t.rows[0].cells
    for i, h in enumerate(headers):
        hdr[i].width = Cm(widths[i])
        hdr[i].vertical_alignment = WD_ALIGN_VERTICAL.CENTER
        hdr[i].text = ""
        p = hdr[i].paragraphs[0]
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        p.paragraph_format.space_before = Pt(0.5)
        p.paragraph_format.space_after = Pt(0.5)
        p.paragraph_format.line_spacing = 1.0
        r = p.add_run(h)
        run_font(r, cn=HEI, en="Times New Roman", size=size, bold=True)
        shade(hdr[i], header_fill)
    trPr = t.rows[0]._tr.get_or_add_trPr()
    trPr.insert(0, OxmlElement("w:cantSplit"))
    th = OxmlElement("w:tblHeader")
    th.set(qn("w:val"), "true")
    trPr.append(th)

    for row in rows:
        cells = t.add_row().cells
        t.rows[-1]._tr.get_or_add_trPr().insert(0, OxmlElement("w:cantSplit"))
        for i, val in enumerate(row):
            cells[i].width = Cm(widths[i])
            cells[i].vertical_alignment = WD_ALIGN_VERTICAL.CENTER
            cells[i].text = ""
            p = cells[i].paragraphs[0]
            p.paragraph_format.space_before = Pt(0.5)
            p.paragraph_format.space_after = Pt(0.5)
            p.paragraph_format.line_spacing = 1.0
            if align_center and i in align_center:
                p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            add_rich(p, str(val), size=size)

    # 小表整体不跨页：除最后一行外，各单元格段落设置“与下段同页”
    if len(rows) <= 8:
        for r_ in t.rows[:-1]:
            for c_ in r_.cells:
                for p_ in c_.paragraphs:
                    p_.paragraph_format.keep_with_next = True

    sp = doc.add_paragraph()
    sp.paragraph_format.space_before = Pt(0)
    sp.paragraph_format.space_after = Pt(3)
    sp.paragraph_format.line_spacing = Pt(1)
    run_font(sp.add_run(""), size=1)
    return t


def add_field(paragraph, instr, placeholder="", size=9):
    r = paragraph.add_run()
    fc = OxmlElement("w:fldChar")
    fc.set(qn("w:fldCharType"), "begin")
    r._r.append(fc)
    r2 = paragraph.add_run()
    it = OxmlElement("w:instrText")
    it.set(qn("xml:space"), "preserve")
    it.text = instr
    r2._r.append(it)
    r3 = paragraph.add_run()
    fs = OxmlElement("w:fldChar")
    fs.set(qn("w:fldCharType"), "separate")
    r3._r.append(fs)
    r4 = paragraph.add_run(placeholder)
    r5 = paragraph.add_run()
    fe = OxmlElement("w:fldChar")
    fe.set(qn("w:fldCharType"), "end")
    r5._r.append(fe)
    for rr in (r, r2, r3, r4, r5):
        run_font(rr, size=size)
    return [r, r2, r3, r4, r5]


# ---------------------------------------------------------------- 文档骨架
doc = Document()

sec = doc.sections[0]
sec.page_width = Cm(21.0)
sec.page_height = Cm(29.7)
sec.top_margin = Cm(2.54)
sec.bottom_margin = Cm(2.54)
sec.left_margin = Cm(2.8)
sec.right_margin = Cm(2.4)
sec.header_distance = Cm(1.4)
sec.footer_distance = Cm(1.4)
sec.different_first_page_header_footer = True

set_style_font(doc.styles["Normal"], cn=SONG, size=12)
doc.styles["Normal"].paragraph_format.line_spacing = 1.5
for lvl, sz in ((1, 16), (2, 14), (3, 12)):
    try:
        set_style_font(doc.styles[f"Heading {lvl}"], cn=HEI, size=sz, bold=True)
    except KeyError:
        pass

# ---- 页眉：单段落 + 右对齐制表位 + 段落下边线（不用表格，避免渲染器套用默认边框）
hdr = sec.header
hp = hdr.paragraphs[0]
hp.text = ""
hp.paragraph_format.space_before = Pt(0)
hp.paragraph_format.space_after = Pt(2)
hp.paragraph_format.line_spacing = 1.0
hp.paragraph_format.tab_stops.add_tab_stop(Cm(TEXT_W), WD_TAB_ALIGNMENT.RIGHT)
r = hp.add_run("PHM-32A 设备状态监测与故障预警终端　架构设计规范")
run_font(r, cn=SONG, en="Times New Roman", size=9)
r = hp.add_run("\t")
run_font(r, cn=SONG, en="Times New Roman", size=9)
r = hp.add_run("V0.3（草案）")
run_font(r, cn=SONG, en="Times New Roman", size=9)
pPr = hp._p.get_or_add_pPr()
pbdr = OxmlElement("w:pBdr")
bottom = OxmlElement("w:bottom")
bottom.set(qn("w:val"), "single")
bottom.set(qn("w:sz"), "6")
bottom.set(qn("w:space"), "1")
bottom.set(qn("w:color"), "808080")
pbdr.append(bottom)
pPr.append(pbdr)

# ---- 页脚：第 X 页 共 Y 页
fp = sec.footer.paragraphs[0]
fp.alignment = WD_ALIGN_PARAGRAPH.CENTER
fp.text = ""
r = fp.add_run("第 ")
run_font(r, size=9)
add_field(fp, " PAGE ", "1")
r = fp.add_run(" 页　共 ")
run_font(r, size=9)
add_field(fp, " NUMPAGES ", "1")
r = fp.add_run(" 页")
run_font(r, size=9)

# ---------------------------------------------------------------- 封面
blank(3)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("兰 州 信 息 科 技 学 院")
run_font(r, cn=HEI, en="Times New Roman", size=22, bold=True)

p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
p.paragraph_format.space_before = Pt(6)
r = p.add_run("智能装备学院 · 电气工程及其自动化")
run_font(r, cn=KAI, en="Times New Roman", size=14)

blank(3)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("工业级 PLC-HMI 一体化设备")
run_font(r, cn=HEI, en="Times New Roman", size=26, bold=True)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("架构设计规范指导")
run_font(r, cn=HEI, en="Times New Roman", size=26, bold=True)

blank(1)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("—— 基于 RP2350B 的生产设备状态监测与故障预警终端 ——")
run_font(r, cn=KAI, en="Times New Roman", size=13)

blank(1)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("Design Specification  ·  Version 0.2  ·  Draft")
run_font(r, cn="Times New Roman", en="Times New Roman", size=11, color=(0x59, 0x59, 0x59))

blank(4)
info = doc.add_table(rows=4, cols=2)
info.alignment = WD_TABLE_ALIGNMENT.CENTER
info.autofit = False
table_borders(info, color="A6A6A6", sz="4")
info_tblPr = info._tbl.tblPr
lay = OxmlElement("w:tblLayout")
lay.set(qn("w:type"), "fixed")
insert_tblpr(info_tblPr, lay)
labels = ["文件编号", "版　　本", "编　　制", "指导教师"]
values = ["PHM-32A-SPEC-001", "V0.3（草案）", "PHM 项目组　（学号略）", "指导教师"]
for i, (a, b) in enumerate(zip(labels, values)):
    c0, c1 = info.rows[i].cells
    c0.width = Cm(4.0)
    c1.width = Cm(7.4)
    p0 = c0.paragraphs[0]
    p0.alignment = WD_ALIGN_PARAGRAPH.RIGHT
    rr = p0.add_run(a)
    run_font(rr, cn=HEI, en="Times New Roman", size=11)
    p1 = c1.paragraphs[0]
    p1.paragraph_format.left_indent = Pt(8)
    rr = p1.add_run(b)
    run_font(rr, cn=SONG, en="Times New Roman", size=11)

blank(3)
p = doc.add_paragraph()
p.alignment = WD_ALIGN_PARAGRAPH.CENTER
r = p.add_run("2025 年 12 月")
run_font(r, cn=SONG, en="Times New Roman", size=12)

def front_title(text, newpage=True):
    """前置部分标题（修订记录/目录）：外观同一级标题，但不进入目录域。"""
    p = doc.add_paragraph()
    pf = p.paragraph_format
    pf.space_before = Pt(0)
    pf.space_after = Pt(10)
    pf.line_spacing = 1.5
    pf.keep_with_next = True
    if newpage:
        pf.page_break_before = True
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    r = p.add_run(text)
    run_font(r, cn=HEI, en="Times New Roman", size=16, bold=True)
    pPr = p._p.get_or_add_pPr()
    ol = OxmlElement("w:outlineLvl")
    ol.set(qn("w:val"), "9")
    pPr.append(ol)
    return p


# ---------------------------------------------------------------- 修订记录
p = front_title("修 订 记 录", newpage=True)
caption("表 0-1　版本修订记录")
table(
    ["版本", "日期", "修订内容", "编制", "审核"],
    [
        ["V0.3", "2025-12-06",
         "补入引用标准依据：2.1 节隔离间距改按 IEC 60664-1 加强绝缘取值并以 IPC-2221 表 6-1 校核，"
         "2.2 节载流计算口径注明与 IPC-2221 一致；新增附录 C 引用标准；第二章条款改写为书面语表述",
         "PHM 项目组", "待定"],
        ["V0.2", "2025-12-06",
         "按技术复核修订 12 处：任务优先级与节拍机制、跨上下文队列选型、4 层板层叠与模拟地、"
         "线宽按电流、连接器分类、低有效网络名、TVS 钳位与后级耐压对齐、安装孔与外壳公差；新增附录 B",
         "PHM 项目组", "待定"],
        ["V0.1", "2025-12-05", "首次发布，建立工程管理、硬件、软件、结构、验收五部分规范框架", "PHM 项目组", "待定"],
        ["", "", "", "", ""],
    ],
    widths=[1.6, 2.4, 8.0, 2.2, 1.6],
    align_center={0, 1, 3, 4},
)

# ---------------------------------------------------------------- 目录
p = front_title("目　　录", newpage=True)
ptoc = doc.add_paragraph()
add_field(ptoc, r'TOC \o "1-2" \h \z \u', "")
pnote = doc.add_paragraph()
pnote.paragraph_format.space_before = Pt(12)
r = pnote.add_run("（提示：在 Word / WPS 中全选后按 F9 即可生成带页码的目录，随后可删除本行）")
run_font(r, cn=KAI, en="Times New Roman", size=9, color=(0x80, 0x80, 0x80))
