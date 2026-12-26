# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""写 BENCH-1 双版本对比结果并提交。用法：bench_result.py "<bench 行>" "<bench2 行>" """
import io
import os
import re
import subprocess
import sys
from datetime import datetime

ROOT = _REPO + r""
OUT = os.path.join(ROOT, r"05_记录\实验数据\bench_AB_result.md")

b1 = sys.argv[1] if len(sys.argv) > 1 else ""
b2 = sys.argv[2] if len(sys.argv) > 2 else ""


def pick(line, key):
    m = re.search(key + r"=(\d+)", line or "")
    return int(m.group(1)) if m else None


us1, us2 = pick(b1, "us"), pick(b2, "us")
chk2 = pick(b2, "chk")

ratio = ""
if us1 and us2:
    ratio = "%.2f" % (us1 / float(us2))

lines = [
    "# BENCH-1 原始版 / 优化版 同镜像对比",
    "",
    "- 采集时间：%s" % datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
    "- 固件：`phm_bench_ab.uf2`（同一次启动内先后执行两版，避免跨次测量误差）",
    "",
    "| 版本 | 原始串口行 |",
    "|---|---|",
    "| 原始（volatile + 函数调用） | `%s` |" % b1,
    "| 优化（局部变量 + 内联） | `%s` |" % b2,
    "",
    "| 指标 | 原始 | 优化 | 比值 |",
    "|---|---|---|---|",
    "| 十次总时长 | %s µs | %s µs | %s× |" % (us1, us2, ratio),
    "| 单次扫描 | %s µs | %s µs | %s× |" % (
        (us1 // 10) if us1 else None, (us2 // 10) if us2 else None, ratio),
    "",
    "`chk=%s`（仅优化版打印）。两版负载等价性以计算结果的最终状态一致为准；"
    "若后续给原始版也加 chk 且两者不等，本表作废重测。" % chk2,
    "",
]
with io.open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
print("written", OUT)

subprocess.call(["git", "-C", ROOT, "add", "-A"])
subprocess.call(["git", "-C", ROOT, "-c", "user.name=PHM-32A",
                 "-c", "user.email=dev@phm32a.local", "commit", "-q", "-m",
                 "test(bench): BENCH-1 original vs optimized, same image"])
print(subprocess.check_output(["git", "-C", ROOT, "log", "--oneline", "-1"]).decode("utf-8", "replace").strip())
