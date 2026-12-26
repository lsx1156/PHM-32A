# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""内核选型论证用图：雷达图 + 三种权重情景下的加权得分（含 C' 双内核 AMP）。"""
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import matplotlib.font_manager as fm

for name in ("Microsoft YaHei", "SimHei"):
    try:
        fm.findfont(fm.FontProperties(family=name), fallback_to_default=False)
        plt.rcParams["font.sans-serif"] = [name]
        break
    except Exception:
        continue
plt.rcParams["axes.unicode_minus"] = False

OUT = _REPO + r"\04_工具脚本\figs\fig3_kernel.png"

dims = ["双核能力", "外设/显示\n驱动", "实时性", "内存占用", "开发效率", "任务书一致性"]
labels = [d.replace("\n", "") for d in dims]

zephyr = [1, 4, 4, 2, 3, 5]
freertos = [5, 3, 4, 5, 4, 2]
amp = [5, 3, 4, 3, 2, 4]
hybrid = [4, 3, 3, 2, 2, 3]

SERIES = (
    (zephyr,   "Zephyr 单核",        "#2F5C8F", "-"),
    (freertos, "FreeRTOS SMP",       "#A9631E", "-"),
    (amp,      "Zephyr+迷你FreeRTOS", "#6B4E8F", "-."),
    (hybrid,   "Zephyr+裸机核1",      "#3F7A34", "--"),
)

N = len(dims)
ang = np.linspace(0, 2 * np.pi, N, endpoint=False).tolist()
ang += ang[:1]

fig = plt.figure(figsize=(6.3, 3.05), dpi=400)
gs = fig.add_gridspec(1, 2, width_ratios=[1.05, 1.0], wspace=0.30)

# ---------------- 雷达
ax = fig.add_subplot(gs[0, 0], polar=True)
for vals, lab, col, ls in SERIES:
    v = vals + vals[:1]
    ax.plot(ang, v, color=col, linewidth=1.1, linestyle=ls, label=lab)
    ax.fill(ang, v, color=col, alpha=0.07)
ax.set_xticks(ang[:-1])
ax.set_xticklabels(labels, fontsize=6.0)
ax.set_yticks([1, 3, 5])
ax.set_yticklabels(["1", "3", "5"], fontsize=5.4, color="#666666")
ax.set_ylim(0, 5.4)
ax.tick_params(pad=1.0)
ax.grid(color="#CCCCCC", linewidth=0.5)
ax.set_title("六维评分（1–5 分，越大越好）", fontsize=7.4, pad=9)
ax.legend(loc="lower center", bbox_to_anchor=(0.5, -0.34), ncol=1,
          fontsize=5.4, frameon=False, handlelength=1.3)

# ---------------- 加权得分
ax2 = fig.add_subplot(gs[0, 1])
scen = ["均衡\n(默认)", "合规优先", "工程优先"]
W = {
    "均衡\n(默认)": [0.25, 0.25, 0.15, 0.10, 0.10, 0.15],
    "合规优先": [0.15, 0.20, 0.15, 0.10, 0.10, 0.30],
    "工程优先": [0.40, 0.25, 0.15, 0.10, 0.05, 0.05],
}
res = {}
for k, w in W.items():
    res[k] = [np.dot(np.array(s), np.array(w)) for s, *_ in SERIES]

x = np.arange(len(scen))
w_ = 0.20
for i, (_, lab, col, _ls) in enumerate(SERIES):
    short = {"Zephyr 单核": "Zephyr", "FreeRTOS SMP": "FreeRTOS",
             "Zephyr+迷你FreeRTOS": "Zephyr+迷你\nFreeRTOS",
             "Zephyr+裸机核1": "Zephyr+裸机"}[lab]
    ys = [res[s][i] for s in scen]
    bars = ax2.bar(x + (i - 1.5) * w_, ys, w_, label=short, color=col, alpha=0.85,
                   edgecolor=col, linewidth=0.5)
    for b, y in zip(bars, ys):
        ax2.text(b.get_x() + b.get_width() / 2, y + 0.05, f"{y:.2f}",
                 ha="center", va="bottom", fontsize=5.2, color="#333333")
ax2.set_xticks(x)
ax2.set_xticklabels(scen, fontsize=6.2)
ax2.set_ylim(0, 5.0)
ax2.set_ylabel("加权得分", fontsize=6.4)
ax2.tick_params(labelsize=5.8)
ax2.set_title("三种权重情景下的结论", fontsize=7.4, pad=5)
ax2.grid(axis="y", linestyle=":", color="#CCCCCC", linewidth=0.5)
ax2.set_axisbelow(True)
for s in ("top", "right"):
    ax2.spines[s].set_visible(False)
ax2.legend(fontsize=5.0, frameon=False, loc="upper left", handlelength=1.0,
           labelspacing=0.25)

plt.tight_layout(pad=0.4)
plt.savefig(OUT, facecolor="white", bbox_inches="tight")
print("ok", OUT)
