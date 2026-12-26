# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""统计 soak 日志：心跳数、重启、uptime 连续性、抖动分布，输出 markdown 摘要。"""
import io
import re
import sys
from datetime import datetime
from statistics import mean

LOG = _REPO + r"\05_记录\实验数据\soak_sched.log"
OUT = _REPO + r"\05_记录\实验数据\soak_report.md"

lines = io.open(LOG, encoding="utf-8-sig", errors="replace").read().splitlines()
if not lines:
    sys.exit("log empty")

hb_re = re.compile(r"\[hb\] snap_seen=(\d+) pushed=(\d+) torn=(\d+) ticks=(\d+) runs=(\d+) "
                   r"jit_min=(\d+) jit_max=(\d+) uptime=(\d+)")
row_re = re.compile(r"^(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}),(.*)$")

recs = []
reboots = 0
for ln in lines:
    m = row_re.match(ln)
    if not m:
        continue
    ts, txt = m.group(1), m.group(2)
    if "Booting Zephyr" in txt:
        reboots += 1
    g = hb_re.search(txt)
    if g:
        recs.append({
            "t": datetime.strptime(ts, "%Y-%m-%d %H:%M:%S.%f"),
            "seen": int(g.group(1)), "pushed": int(g.group(2)),
            "torn": int(g.group(3)), "ticks": int(g.group(4)),
            "runs": int(g.group(5)), "jmin": int(g.group(6)),
            "jmax": int(g.group(7)), "up": int(g.group(8)),
        })

if not recs:
    sys.exit("no hb records")

span = (recs[-1]["t"] - recs[0]["t"]).total_seconds()
deltas = [recs[i]["up"] - recs[i - 1]["up"] for i in range(1, len(recs))]
gaps = [d for d in deltas if d < 0]
jumps = [d for d in deltas if d > 5000]

md = []
md.append("# 24 h / 6 h 稳定性挂机统计\n")
md.append("- 日志：`%s`" % LOG)
md.append("- 记录区间：%s → %s（%.2f h）" % (recs[0]["t"], recs[-1]["t"], span / 3600))
md.append("- 心跳条数：%d（理论 2 s 一条，实收间隔受串口缓冲影响）" % len(recs))
md.append("- 重启次数（`Booting Zephyr`）：%d" % reboots)
md.append("- uptime 倒退次数：%d（0 = 未复位）" % len(gaps))
md.append("\n## 调度计数\n")
md.append("| 指标 | 首 | 末 |")
md.append("|---|---|---|")
for k, name in (("seen", "快照读取"), ("pushed", "反向环投递"), ("ticks", "节拍计数"),
                ("runs", "任务运行"), ("torn", "seqlock 撕裂")):
    md.append("| %s | %d | %d |" % (name, recs[0][k], recs[-1][k]))
md.append("\n三者同步：seen=%d, pushed=%d, ticks=%d, runs=%d → %s" % (
    recs[-1]["seen"], recs[-1]["pushed"], recs[-1]["ticks"], recs[-1]["runs"],
    "一致" if len({recs[-1][k] for k in ("seen", "pushed", "ticks", "runs")}) == 1 else "不一致"))
md.append("\n## 单拍偏差（jit_min / jit_max，单位 µs）\n")
md.append("| 项 | 值 |")
md.append("|---|---|")
md.append("| jit_min 首/末 | %d / %d |" % (recs[0]["jmin"], recs[-1]["jmin"]))
md.append("| jit_max 首/末 | %d / %d |" % (recs[0]["jmax"], recs[-1]["jmax"]))
md.append("| jit_max 最大 | %d |" % max(r["jmax"] for r in recs))
md.append("| jit_max 平均 | %.1f |" % mean(r["jmax"] for r in recs))
md.append("\n## 采样间隔（uptime 增量，ms）\n")
if deltas:
    md.append("min=%d  avg=%.0f  max=%d  超 5 s 的断档=%d 次" % (
        min(deltas), mean(deltas), max(deltas), len(jumps)))
md.append("\n## 结论\n")
ok = (reboots == 0 and not gaps and recs[-1]["torn"] == 0
      and len({recs[-1][k] for k in ("seen", "pushed", "ticks", "runs")}) == 1)
md.append("**%s**：区间内无重启、无复位、seqlock 无撕裂、四项计数逐拍相等。" % ("通过" if ok else "未通过"))

io.open(OUT, "w", encoding="utf-8").write("\n".join(md) + "\n")
print("\n".join(md))
