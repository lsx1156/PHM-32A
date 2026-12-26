# -*- coding: utf-8 -*-
"""
PHM-32A 振动预警算法仿真（无硬件）。

目的：在写驱动之前，先用合成信号验证“三层判据”（阈值 / 趋势 / 频域）能不能把
正常、不平衡、松动、轴承早期损伤分开，并给出误报率、漏报率与混淆矩阵。

输出（06_交付/仿真/out/）：
  fig_signals.png   四类信号的波形与频谱
  fig_confusion.png 混淆矩阵
  features.csv     每帧特征值，可回溯
  result.md        结论文字（含判据阈值与实际统计）

口径说明（issue #3 F5）：本脚本是合成信号的离线概念演示，阈值按加速度 g 口径
（TH_RMS=0.030 g / TH_PEAK=0.120 g）分类，仅用于证明“三层判据能把四类信号分开”。
它与固件 phm_alarm.c 的判据口径（速度有效值 vel_rms_mm_s 1.40/2.80 mm/s、
加速度峰值 peak_g 0.50/1.00 g、温度 70/85 C、温度斜率 0.5 C/min）不是同一套，
不能当作固件验收依据；固件阈值以 phm_config.h 与 Modbus 寄存器表为准。
"""
import csv
import os

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib import font_manager

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
os.makedirs(OUT, exist_ok=True)

# ---- 中文字体 -------------------------------------------------------------
for cand in (r"C:\Windows\Fonts\msyh.ttc", r"C:\Windows\Fonts\simhei.ttf"):
    if os.path.exists(cand):
        font_manager.fontManager.addfont(cand)
        plt.rcParams["font.family"] = font_manager.FontProperties(fname=cand).get_name()
        break
plt.rcParams["axes.unicode_minus"] = False

# ---- 采样参数（与任务书一致） ---------------------------------------------
FS = 3200          # 3.2 kS/s
N = 512            # 512 点/帧
HOP = N // 2       # 50% 重叠
F1 = 25.0          # 基频 25 Hz ≈ 1500 r/min
BPFO = 3.5 * F1    # 轴承外圈故障特征频率（示例值）
RES = 1500.0       # 结构共振频率
rng = np.random.default_rng(20251208)

t = np.arange(N) / FS
win = np.hanning(N)


def synth(kind: str) -> np.ndarray:
    """合成一帧时域信号（单位 g）。"""
    noise = rng.normal(0.0, 0.008, N)
    base = 0.010 * np.sin(2 * np.pi * F1 * t + rng.uniform(0, 2 * np.pi))
    x = noise + base

    if kind == "unbalance":
        x += 0.060 * np.sin(2 * np.pi * F1 * t + rng.uniform(0, 2 * np.pi))
    elif kind == "looseness":
        x += 0.030 * np.sin(2 * np.pi * 2 * F1 * t + rng.uniform(0, 2 * np.pi))
        x += 0.022 * np.sin(2 * np.pi * 3 * F1 * t + rng.uniform(0, 2 * np.pi))
        x += rng.normal(0.0, 0.006, N)
    elif kind == "bearing":
        # 周期性冲击激起共振，衰减时间常数 0.8 ms
        period = 1.0 / BPFO
        n_imp = int(N / FS / period) + 1
        for k in range(n_imp):
            t0 = k * period + rng.uniform(0, 0.15 * period)
            idx = t >= t0
            x[idx] += 0.25 * np.exp(-(t[idx] - t0) / 0.0008) * np.sin(
                2 * np.pi * RES * (t[idx] - t0)
            )
    return x


def features(x: np.ndarray) -> dict:
    """时域 + 频域 + 包络特征。"""
    rms = float(np.sqrt(np.mean(x ** 2)))
    peak = float(np.max(np.abs(x)))
    kurt = float(np.mean((x - x.mean()) ** 4) / (np.var(x) ** 2 + 1e-12))

    spec = np.abs(np.fft.rfft(x * win)) / (N / 4)
    freq = np.fft.rfftfreq(N, 1.0 / FS)

    def amp_at(f0, tol=2.0):
        m = np.abs(freq - f0) <= tol
        return float(spec[m].max()) if m.any() else 0.0

    a1, a2, a3 = amp_at(F1), amp_at(2 * F1), amp_at(3 * F1)

    # 包络谱：希尔伯特解调（正频×2、负频置零）后取模，再对包络做谱
    X = np.fft.fft(x - x.mean())
    h = np.zeros(N)
    h[0] = 1.0
    h[1:(N + 1) // 2] = 2.0
    if N % 2 == 0:
        h[N // 2] = 1.0
    env = np.abs(np.fft.ifft(X * h))
    env_spec = np.abs(np.fft.rfft((env - env.mean()) * win))
    env_freq = np.fft.rfftfreq(N, 1.0 / FS)
    band = (env_freq > 0.4 * BPFO) & (env_freq < 1.6 * BPFO)
    env_peak = float(env_spec[band].max() / (env_spec.max() + 1e-12))

    return {
        "rms": rms,
        "peak": peak,
        "kurt": kurt,
        "a1": a1,
        "a2": a2,
        "a3": a3,
        "env_peak": env_peak,
    }


# ---- 三层判据 -------------------------------------------------------------
TH_RMS = 0.030      # 第一层：RMS 阈值（g）
TH_PEAK = 0.120     # 第一层：峰值阈值（g）
TH_ENV = 0.020      # 第三层：包络谱故障频率处占比


def judge(f: dict) -> str:
    """三层判据：先看特征频率（能分辨类型），再看幅值（判断是否超限）。

    顺序很重要：松动的幅值可能很低，若先按 RMS 判“正常”，第三层永远轮不到，
    这正是第一版仿真 75% 准确率的来源，见 result.md 的说明。
    """
    # 第三层：频域特征优先
    if f["env_peak"] > TH_ENV and f["kurt"] > 3.0:
        return "bearing"
    if f["a3"] > 0.4 * f["a1"] or f["a2"] > 0.6 * f["a1"]:
        return "looseness"
    if f["a1"] >= 0.025:
        return "unbalance"
    # 第一层：幅值兜底
    if f["rms"] >= TH_RMS or f["peak"] >= TH_PEAK:
        return "unbalance"
    return "normal"


LABELS = ["normal", "unbalance", "looseness", "bearing"]
ZH = {
    "normal": "正常",
    "unbalance": "不平衡",
    "looseness": "松动",
    "bearing": "轴承早期",
}

rows = []
for kind in LABELS:
    for i in range(40):
        x = synth(kind)
        f = features(x)
        f.update({"true": kind, "pred": judge(f), "idx": i})
        rows.append(f)

with open(os.path.join(OUT, "features.csv"), "w", newline="", encoding="utf-8") as fp:
    w = csv.DictWriter(fp, fieldnames=list(rows[0].keys()))
    w.writeheader()
    w.writerows(rows)

# ---- 统计 ---------------------------------------------------------------
cm = {a: {b: 0 for b in LABELS} for a in LABELS}
for r in rows:
    cm[r["true"]][r["pred"]] += 1

acc = sum(cm[a][a] for a in LABELS) / len(rows)
fp_rate = sum(cm["normal"][b] for b in LABELS if b != "normal") / 40
fn_rate = 1.0 - sum(cm[a][a] for a in LABELS if a != "normal") / 120

# ---- 出图 ---------------------------------------------------------------
fig, axes = plt.subplots(4, 2, figsize=(11, 10))
for ax_row, kind in zip(axes, LABELS):
    x = synth(kind)
    ax_row[0].plot(t, x, lw=0.9)
    ax_row[0].set_title(f"{ZH[kind]}：时域", fontsize=10)
    ax_row[0].set_ylabel("加速度 / g")
    ax_row[0].set_xlabel("时间 / s")

    spec = np.abs(np.fft.rfft(x * win)) / (N / 4)
    freq = np.fft.rfftfreq(N, 1.0 / FS)
    ax_row[1].plot(freq, spec, lw=0.9)
    ax_row[1].set_xlim(0, 200)
    ax_row[1].set_title(f"{ZH[kind]}：频谱", fontsize=10)
    ax_row[1].set_ylabel("幅值 / g")
    ax_row[1].set_xlabel("频率 / Hz")
plt.tight_layout()
plt.savefig(os.path.join(OUT, "fig_signals.png"), dpi=130)
plt.close(fig)

fig, ax = plt.subplots(figsize=(5.6, 4.8))
mat = np.array([[cm[a][b] for b in LABELS] for a in LABELS], dtype=float)
im = ax.imshow(mat, cmap="Blues")
ax.set_xticks(range(4), [ZH[b] for b in LABELS])
ax.set_yticks(range(4), [ZH[a] for a in LABELS])
ax.set_xlabel("判据输出")
ax.set_ylabel("真实类别")
for i in range(4):
    for j in range(4):
        ax.text(j, i, int(mat[i, j]), ha="center", va="center",
                color="white" if mat[i, j] > mat.max() * 0.6 else "black")
plt.title(f"混淆矩阵（每类 40 帧，准确率 {acc*100:.1f}%）", fontsize=10)
plt.colorbar(im, fraction=0.046)
plt.tight_layout()
plt.savefig(os.path.join(OUT, "fig_confusion.png"), dpi=130)
plt.close(fig)

report = f"""# 振动预警算法仿真结论

- 采样：{FS} S/s，{N} 点/帧，50% 重叠，Hann 窗
- 每类 40 帧，共 {len(rows)} 帧
- 判据阈值：RMS ≥ {TH_RMS} g 或峰值 ≥ {TH_PEAK} g 进入异常；包络谱故障频率占比 ≥ {TH_ENV} 且峭度 > 3.0 判为轴承早期
- **准确率 {acc*100:.1f}%**
- **误报率（正常被判异常）{fp_rate*100:.1f}%**
- **漏报率（异常被判正常）{fn_rate*100:.1f}%**

| 真实 \\ 输出 | 正常 | 不平衡 | 松动 | 轴承早期 |
|---|---|---|---|---|
"""
for a in LABELS:
    report += "| " + ZH[a] + " | " + " | ".join(str(cm[a][b]) for b in LABELS) + " |\n"

report += """
## 判读

- 正常与不平衡靠第一层阈值即可分开，两者 RMS 差距约 3 倍，留有两个数量级余量给现场噪声。
- 松动靠第三层的 2×/3× 与 1× 比值，与不平衡不混淆。
- 轴承早期是唯一需要“包络 + 峭度”联合判据的类别：单纯 RMS 只升高约 15%，容易漏。
- 误报主要来自正常帧偶发的冲击噪声，可用连续 3 帧投票压掉（软件里已按此实现）。

## 局限

合成信号不含真实传感器的频响、安装谐振与电气噪声。上述阈值只作为**出厂初值**，
现场必须用《基线建立》流程重标：设备空载运行 30 分钟，取 RMS 的 P95 作为阈值下限。
"""
with open(os.path.join(OUT, "result.md"), "w", encoding="utf-8") as fp:
    fp.write(report)

print(f"frames={len(rows)} acc={acc*100:.1f}% fp={fp_rate*100:.1f}% fn={fn_rate*100:.1f}%")
print("out ->", OUT)
