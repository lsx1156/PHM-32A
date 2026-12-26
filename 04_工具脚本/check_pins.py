# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""引脚表体检：复用合法性、重复占用、ADC 通道、文档一致性。

用法：python check_pins.py
退出码 0 = 全过；1 = 有问题。
"""
import io
import re
import sys

import pinmap

FAIL = []
WARN = []

DOCS = [
    _REPO + r"\04_工具脚本\content_sch.py",
    _REPO + r"\01_文档\01_方案\PHM-32A_分板与板间接口定义_V0.9_20251207.md",
]


def check_legal():
    for gpio, net, _dir, _use in pinmap.PINS:
        func = pinmap.REQUIRED.get(net)
        if not func:
            continue
        legal = pinmap.LEGAL[func]
        if gpio not in legal:
            FAIL.append(
                "%s requires %s (legal pins %s) but sits on GPIO%d"
                % (net, func, sorted(legal), gpio)
            )


def check_unique():
    seen = {}
    for gpio, net, _dir, _use in pinmap.PINS:
        if gpio in seen:
            FAIL.append("GPIO%d used by both %s and %s" % (gpio, seen[gpio], net))
        seen[gpio] = net
        if gpio < 0 or gpio > 47:
            FAIL.append("%s uses non-existent GPIO%d" % (net, gpio))


def check_adc():
    for gpio, net, direction, _use in pinmap.PINS:
        if direction != "ain":
            continue
        if not (pinmap.ADC_BASE <= gpio <= 47):
            FAIL.append("%s is analog but GPIO%d is outside ADC range 40-47" % (net, gpio))
        else:
            WARN.append("%s = GPIO%d = ADC%d" % (net, gpio, gpio - pinmap.ADC_BASE))


def check_docs():
    """Documented GPIO numbers must match the authoritative table.

    Accepted forms:
      1. NET=GPIO12
      2. `A`/`B`/`C` 接 GPIO1/2/3   (or = instead of 接)
    """
    want = {net: gpio for gpio, net, _d, _u in pinmap.PINS}

    def report(path, net, got):
        if net in want and got != want[net]:
            FAIL.append(
                "%s: %s documented as GPIO%d, authoritative is GPIO%d"
                % (path.split("\\")[-1], net, got, want[net])
            )

    for path in DOCS:
        try:
            text = io.open(path, encoding="utf-8").read()
        except OSError:
            FAIL.append("cannot read %s" % path)
            continue

        for m in re.finditer(r"`?([A-Z][A-Z0-9_]{2,})`?\s*=\s*GPIO(\d+)(?![\d/])", text):
            report(path, m.group(1), int(m.group(2)))

        for m in re.finditer(
            r"((?:`[A-Z][A-Z0-9_]+`\s*/\s*)+`[A-Z][A-Z0-9_]+`)\s*(?:\S{0,8})?\s*[接=]\s*GPIO([\d/]+)",
            text,
        ):
            nets = re.findall(r"`([A-Z][A-Z0-9_]+)`", m.group(1))
            nums = [int(n) for n in m.group(2).split("/") if n.strip().isdigit()]
            if len(nets) != len(nums):
                WARN.append("count mismatch in %s: %s vs %s" % (path.split("\\")[-1], nets, nums))
                continue
            for net, got in zip(nets, nums):
                report(path, net, got)


def main():
    check_legal()
    check_unique()
    check_adc()
    check_docs()

    print("pin table check")
    print("  defined %d, free %d: %s" % (len(pinmap.PINS), len(pinmap.FREE), pinmap.FREE))
    for w in WARN:
        print("  [i] %s" % w)
    if FAIL:
        print("")
        for f in FAIL:
            print("  [X] %s" % f)
        print("\nRESULT: %d problem(s)" % len(FAIL))
        return 1
    print("\nRESULT: PASS (legal mux, no duplicates, docs match table)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
