# -*- coding: utf-8 -*-
"""
PHM-32A 在板验证（一条龙）：采集 → 判据 → 报告。

用法：
    python run_verify.py --seconds 60
    python run_verify.py --port COM10 --seconds 300 --tag 长稳

产物（05_记录/验证/）：
    PHM-32A_验证报告_<时间戳>.md     人读的报告
    PHM-32A_验证报告_<时间戳>.json   原始样本，可回放

判据来自《架构设计规范》与《双核架构与可行性论证》：
    C1 心跳节律  相邻 hb 间隔 2.0 s ± 0.2 s
    C2 计数对齐  snap_seen == pushed == ticks == runs，且单调不减
    C3 周期抖动  jit_max ≤ 200 µs（现场目标 10 µs，启动瞬态允许 200 µs）
    C4 无故障    不出现 error=0x… / FAULT / HardFault
    C5 长稳速率  拍数增长 100 ± 2 拍/秒（10 ms 周期）
"""
import argparse
import os as _os
_REPO = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__))))
import datetime as dt
import json
import os
import re
import sys
import time

import serial

ROOT = _REPO + r""
OUTDIR = os.path.join(ROOT, "05_记录", "验证")

HB = re.compile(
    r"\[hb\]\s+snap_seen=(\d+)\s+pushed=(\d+)\s+torn=(\d+)\s+ticks=(\d+)\s+"
    r"runs=(\d+)\s+jit_min=(\d+)\s+jit_max=(\d+)\s+uptime=(\d+)"
)


def collect(port: str, seconds: int):
    samples, raw = [], []
    sp = serial.Serial(port, 115200, timeout=0.2)
    sp.dtr = True
    sp.rts = True
    t0 = time.time()
    while time.time() - t0 < seconds:
        line = sp.readline().decode("utf-8", "replace").strip()
        if not line:
            continue
        raw.append(line)
        m = HB.search(line)
        if m:
            v = list(map(int, m.groups()))
            samples.append(
                {
                    "t": round(time.time() - t0, 3),
                    "snap_seen": v[0],
                    "pushed": v[1],
                    "torn": v[2],
                    "ticks": v[3],
                    "runs": v[4],
                    "jit_min": v[5],
                    "jit_max": v[6],
                    "uptime": v[7],
                }
            )
    sp.close()
    return samples, raw


def judge(samples, raw):
    res = []

    def add(cid, name, ok, detail):
        res.append({"id": cid, "name": name, "ok": bool(ok), "detail": detail})

    if len(samples) < 3:
        add("C0", "样本数量", False, f"只收到 {len(samples)} 条 hb，无法判定")
        return res

    # C1 心跳节律
    gaps = [b["t"] - a["t"] for a, b in zip(samples, samples[1:])]
    worst = max(abs(g - 2.0) for g in gaps)
    add("C1", "心跳节律", worst <= 0.2,
        f"{len(gaps)} 个间隔，最大偏差 {worst*1000:.0f} ms（判据 ≤200 ms）")

    # C2 计数对齐
    bad = [s for s in samples
           if not (s["snap_seen"] == s["pushed"] == s["ticks"] == s["runs"])]
    mono = all(b["ticks"] >= a["ticks"] for a, b in zip(samples, samples[1:]))
    add("C2", "四计数逐拍对齐", not bad and mono,
        f"不对齐 {len(bad)} 拍，单调性 {'OK' if mono else '破坏'}")

    # C3 抖动
    jmax = max(s["jit_max"] for s in samples)
    add("C3", "周期抖动", jmax <= 200,
        f"jit_max={jmax} µs、jit_min={samples[-1]['jit_min']} µs（判据 ≤200 µs）")

    # C4 故障
    faults = [l for l in raw if re.search(r"error=0x|FAULT|HardFault|ASSERT", l)]
    add("C4", "无故障输出", not faults, f"命中 {len(faults)} 行：{faults[:2]}")

    # C5 长稳速率
    dur = samples[-1]["t"] - samples[0]["t"]
    rate = (samples[-1]["ticks"] - samples[0]["ticks"]) / dur if dur > 0 else 0
    add("C5", "拍数增长速率", abs(rate - 100) <= 2,
        f"{rate:.1f} 拍/秒（判据 100±2）")

    return res


def report(port, seconds, samples, res, tag):
    ts = dt.datetime.now().strftime("%Y%m%d_%H%M")
    os.makedirs(OUTDIR, exist_ok=True)
    base = f"PHM-32A_验证报告_{ts}"
    passed = sum(1 for r in res if r["ok"])

    md = [f"# PHM-32A 在板验证报告（{tag}）", "",
          f"- 时间：{dt.datetime.now().strftime('%Y-%m-%d %H:%M:%S')}",
          f"- 串口：{port}，采集 {seconds} s，收到 {len(samples)} 条心跳",
          f"- 结论：**{passed}/{len(res)} 项通过**", "",
          "| 用例 | 项目 | 结果 | 实测 |", "|---|---|---|---|"]
    for r in res:
        md.append(f"| {r['id']} | {r['name']} | {'PASS' if r['ok'] else '**FAIL**'} | {r['detail']} |")

    if samples:
        last = samples[-1]
        md += ["", "## 末次快照", "",
               f"- uptime={last['uptime']}、ticks={last['ticks']}、"
               f"snap_seen={last['snap_seen']}、pushed={last['pushed']}",
               f"- torn={last['torn']}（seqlock 撕裂次数）",
               f"- jit_min={last['jit_min']} µs、jit_max={last['jit_max']} µs", ""]

    md += ["## 说明", "",
           "本报告由 `04_工具脚本/verify/run_verify.py` 自动生成，原始样本见同名 .json。",
           "判据与指标来源：《PHM-32A 架构设计规范 V0.3》§5、《双核架构与可行性论证》§五。",
           "复跑：`python run_verify.py --seconds 300 --tag 长稳`。"]

    mdp = os.path.join(OUTDIR, base + ".md")
    with open(mdp, "w", encoding="utf-8") as fp:
        fp.write("\n".join(md))
    with open(os.path.join(OUTDIR, base + ".json"), "w", encoding="utf-8") as fp:
        json.dump({"port": port, "seconds": seconds, "samples": samples,
                   "cases": res}, fp, ensure_ascii=False, indent=1)
    return mdp, passed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM10")
    ap.add_argument("--seconds", type=int, default=60)
    ap.add_argument("--tag", default="回归")
    a = ap.parse_args()

    print(f"采集 {a.seconds}s @ {a.port} ...")
    samples, raw = collect(a.port, a.seconds)
    res = judge(samples, raw)
    mdp, passed = report(a.port, a.seconds, samples, res, a.tag)
    for r in res:
        print(f"  {r['id']} {r['name']}: {'PASS' if r['ok'] else 'FAIL'} — {r['detail']}")
    print(f"{passed}/{len(res)} 通过 -> {mdp}")
    return 0 if passed == len(res) else 1


if __name__ == "__main__":
    sys.exit(main())
