# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""生成《双核架构方案与可行性论证》插图（按最终排版尺寸 6.2 in 设计，保证字够大）。"""
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch
import matplotlib.font_manager as fm

for name in ("Microsoft YaHei", "SimHei"):
    try:
        fm.findfont(fm.FontProperties(family=name), fallback_to_default=False)
        plt.rcParams["font.sans-serif"] = [name]
        break
    except Exception:
        continue
plt.rcParams["axes.unicode_minus"] = False

OUT1 = _REPO + r"\04_工具脚本\figs\fig1_arch.png"
OUT2 = _REPO + r"\04_工具脚本\figs\fig2_timeline.png"

C0, C0E = "#DCE9F7", "#2F5C8F"
C1, C1E = "#FBE6D4", "#A9631E"
CS, CSE = "#E7F3E3", "#3F7A34"
CG, CGE = "#FFFFFF", "#8C8C8C"


def box(ax, x, y, w, h, text, fc=CG, ec=CGE, fs=8, bold=False, lw=1.0):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.04,rounding_size=0.10",
                                linewidth=lw, edgecolor=ec, facecolor=fc, zorder=2))
    ax.text(x + w / 2, y + h / 2, text, ha="center", va="center", fontsize=fs,
            color="#1a1a1a", zorder=3, linespacing=1.45,
            fontweight="bold" if bold else "normal")


def arrow(ax, p1, p2, color="#404040", style="-|>", lw=1.0, ls="-"):
    ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle=style, mutation_scale=9, color=color,
                                 linewidth=lw, linestyle=ls, zorder=1, shrinkA=1.5, shrinkB=1.5))


# ------------------------------------------------------------------ 图 1
fig, ax = plt.subplots(figsize=(6.3, 4.35), dpi=400)
ax.set_xlim(0, 16); ax.set_ylim(0, 11); ax.axis("off")
ax.text(8, 10.55, "RP2350B 双核任务分配", ha="center", fontsize=9.5, fontweight="bold")

# 输入
box(ax, 0.15, 7.6, 3.05, 2.25, "", "none", CGE)
ax.text(1.68, 9.62, "传感与接口", ha="center", fontsize=7.6, color="#444444")
box(ax, 0.3, 8.55, 2.75, 0.72, "ADXL345（SPI0）", CG, CGE, fs=7.4)
box(ax, 0.3, 7.78, 2.75, 0.72, "NTC / DI×4 / DO×4", CG, CGE, fs=7.4)

# Core 0
box(ax, 3.75, 7.6, 5.6, 2.25, "", C0, C0E, lw=1.2)
ax.text(6.55, 9.62, "Core 0　实时域", ha="center", fontsize=8.4, fontweight="bold", color=C0E)
box(ax, 3.9, 8.62, 2.6, 0.62, "振动采集 + FFT", C0, C0E, fs=7.2)
box(ax, 6.6, 8.62, 2.6, 0.62, "PLC 扫描 10 ms", C0, C0E, fs=7.2)
box(ax, 3.9, 7.78, 2.6, 0.62, "判据 + 报警状态机", C0, C0E, fs=7.2)
box(ax, 6.6, 7.78, 2.6, 0.62, "看门狗", C0, C0E, fs=7.2)

# Core 1
box(ax, 3.75, 3.55, 5.6, 2.25, "", C1, C1E, lw=1.2)
ax.text(6.55, 5.57, "Core 1　交互域", ha="center", fontsize=8.4, fontweight="bold", color=C1E)
box(ax, 3.9, 4.57, 2.6, 0.62, "LVGL 渲染", C1, C1E, fs=7.2)
box(ax, 6.6, 4.57, 2.6, 0.62, "Modbus RTU", C1, C1E, fs=7.2)
box(ax, 3.9, 3.73, 2.6, 0.62, "Flash 记录", C1, C1E, fs=7.2)
box(ax, 6.6, 3.73, 2.6, 0.62, "参数 / 报警确认", C1, C1E, fs=7.2)

# 输出
box(ax, 10.6, 7.6, 3.25, 2.25, "", "none", CGE)
ax.text(12.22, 9.62, "现场执行（Core 0）", ha="center", fontsize=7.6, color="#444444")
box(ax, 10.75, 8.55, 2.95, 0.72, "继电器 DO×4", CG, CGE, fs=7.4)
box(ax, 10.75, 7.78, 2.95, 0.72, "蜂鸣器 / LED", CG, CGE, fs=7.4)

box(ax, 10.6, 3.55, 3.25, 2.25, "", "none", CGE)
ax.text(12.22, 5.57, "人机与通信（Core 1）", ha="center", fontsize=7.6, color="#444444")
box(ax, 10.75, 4.55, 2.95, 0.68, "触摸屏 800×480", CG, CGE, fs=7.4)
box(ax, 10.75, 3.75, 2.95, 0.68, "RS485 → 上位机", CG, CGE, fs=7.4)

# 共享区
box(ax, 3.75, 1.6, 5.6, 1.15, "共享数据区\nring_buf ｜ 特征双缓冲 ｜ 事件队列", CS, CSE, fs=7.2)
box(ax, 0.15, 1.6, 3.05, 1.15, "16MB QSPI Flash\n事件环形区", CG, CGE, fs=7.2)
box(ax, 10.6, 1.6, 3.25, 1.15, "SWD + USB CDC\n（不参与实时）", CG, CGE, fs=7.2)

arrow(ax, (3.05, 8.9), (3.78, 8.9), C0E)
arrow(ax, (3.05, 8.15), (3.78, 8.15), C0E)
arrow(ax, (9.4, 8.9), (10.6, 8.9), C0E)
arrow(ax, (9.4, 8.15), (10.6, 8.15), C0E)
arrow(ax, (9.4, 4.9), (10.6, 4.9), C1E)
arrow(ax, (9.4, 4.1), (10.6, 4.1), C1E)
arrow(ax, (6.55, 7.55), (6.55, 5.25), CSE, style="<|-|>", ls="--")
arrow(ax, (6.55, 3.5), (6.55, 2.8), CSE, style="<|-|>", ls="--")
arrow(ax, (3.2, 2.17), (3.72, 2.17), CSE, style="<|-|>", ls="--")

ax.text(8, 1.05, "两核共享 520 KB SRAM 与硬件自旋锁；无数据 Cache，跨核共享不需刷新",
        ha="center", fontsize=6.8, color="#555555")
ax.text(8, 0.55, "Core 0 只做「采—算—判—喂狗」，Core 1 只做「画—通—存—受命」",
        ha="center", fontsize=6.8, color="#555555")

plt.tight_layout(pad=0.2)
plt.savefig(OUT1, facecolor="white")
plt.close(fig)

# ------------------------------------------------------------------ 图 2
fig, ax = plt.subplots(figsize=(6.3, 2.5), dpi=400)
ax.set_xlim(0, 200); ax.set_ylim(0, 4.6)
ax.set_yticks([3.05, 1.55])
ax.set_yticklabels(["Core 0", "Core 1"], fontsize=7.6)
ax.set_xlabel("时间 / ms", fontsize=7.6)
ax.set_title("200 ms 窗口内两核并行时序", fontsize=8.6, fontweight="bold", pad=4)
ax.tick_params(labelsize=7)
ax.grid(axis="x", linestyle=":", color="#BBBBBB", linewidth=0.6)
ax.set_axisbelow(True)

for t in range(0, 200, 10):
    ax.broken_barh([(t, 1.9)], (2.7, 0.7), facecolors=C0, edgecolors=C0E, linewidth=0.6)
for t in (0, 160):
    ax.broken_barh([(t, 5.5)], (2.7, 0.7), facecolors="#B9CFE8", edgecolors=C0E,
                   hatch="///", linewidth=0.6)
    ax.broken_barh([(t + 5.5, 0.7)], (2.7, 0.7), facecolors=C0E, edgecolors=C0E, linewidth=0.6)
for t in range(0, 200, 33):
    ax.broken_barh([(t, 3.0)], (1.2, 0.7), facecolors=C1, edgecolors=C1E, linewidth=0.6)
for t in (20, 120):
    ax.broken_barh([(t, 5.5)], (1.2, 0.7), facecolors="#F3CDA6", edgecolors=C1E,
                   hatch="...", linewidth=0.6)

ax.annotate("PLC 扫描 1.9 ms", xy=(32, 3.4), xytext=(30, 4.1), fontsize=7,
            arrowprops=dict(arrowstyle="-", color="#555555", lw=0.6))
ax.annotate("振动帧 DMA 5.5 + FFT 0.7 ms", xy=(166, 3.4), xytext=(74, 4.1), fontsize=7,
            arrowprops=dict(arrowstyle="-", color="#555555", lw=0.6))
ax.annotate("LVGL 3 ms / 33 ms", xy=(36, 1.9), xytext=(16, 0.35), fontsize=7,
            arrowprops=dict(arrowstyle="-", color="#555555", lw=0.6))
ax.annotate("Modbus 5.5 ms / 100 ms", xy=(123, 1.9), xytext=(104, 0.35), fontsize=7,
            arrowprops=dict(arrowstyle="-", color="#555555", lw=0.6))

plt.tight_layout(pad=0.3)
plt.savefig(OUT2, facecolor="white")
plt.close(fig)
print("ok")
