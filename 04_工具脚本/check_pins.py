# -*- coding: utf-8 -*-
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


def check_legal():
    for gpio, net, _dir, _use in pinmap.PINS:
        func = pinmap.REQUIRED.get(net)
        if not func:
            continue
        legal = pinmap.LEGAL[func]
        if gpio not in legal:
            FAIL.append(
                "%s 要求复用功能 %s，合法脚 %s，实际落在 GPIO%d"
                % (net, func, sorted(legal), gpio)
            )


def check_unique():
    seen = {}
    for gpio, net, _dir, _use in pinmap.PINS:
        if gpio in seen:
            FAIL.append("GPIO%d 被 %s 与 %s 同时占用" % (gpio, seen[gpio], net))
        seen[gpio] = net
        if gpio < 0 or gpio > 47:
            FAIL.append("%s 用了不存在的 GPIO%d" % (net, gpio))


def check_adc():
    for gpio, net, _dir, _use in pinmap.PINS:
        if _dir != "ain":
            continue
        if not (pinmap.ADC_BASE <= gpio <= 47):
            FAIL.append("%s 是模拟输入，但 GPIO%d 不在 ADC 脚范围 40-47" % (net, gpio))
        else:
            WARN.append("%s = GPIO%d = ADC%d" % (net, gpio, gpio - pinmap.ADC_BASE))


def check_docs():
    """文档里的 GPIO 号必须与权威表一致。

    支持两种写法：
      1. `NET`=GPIO12        （点对点）
      2. `A`/`B`/`C` 接 GPIO1/2/3 （并列三四个网络，数字按顺序对应）
    """
    targets = [
        r"<REPO>\04_工具脚本\content_sch.py",
        r"<REPO>\01_文档\01_方案\PHM-32A_分板与板间接口定义_V0.8_20251206.md",
    ]
    want = {net: gpio for gpio, net, _d, _u in pinmap.PINS}

    def report(path, net, got):
        if net in want and got != want[net]:
            FAIL.append(
                "%s 里 %s 写成了 GPIO%d，权威值是 GPIO%d"
                % (path.split("\\")[-1], net, got, want[net])
            )

    for path in targets:
        try:
            text = io.open(path, encoding="utf-8").read()
        except OSError:
            WARN.append("跳过不存在的文件 %s" % path)
            continue

        # 写法 1：NET=GPIOxx（右侧不是斜杠列表时才当点对点）
        for m in re.finditer(r"`?([A-Z][A-Z0-9_]{2,})`?\s*=\s*GPIO(\d+)(?![\d/])", text):
            report(path, m.group(1), int(m.group(2)))

        # 写法 2/3：A/B/C 接 GPIOx/y/z  或  A/B/C=GPIOx/y/z
        for m in re.finditer(
            r"((?:`[A-Z][A-Z0-9_]+`\s*/\s*)+`[A-Z][A-Z0-9_]+`)\s*(?:分别)?\s*[接=]\s*GPIO([\d/]+)",
            text,
        ):
            nets = re.findall(r"`([A-Z][A-Z0-9_]+)`", m.group(1))
            nums = [int(n) for n in m.group(2).split("/") if n.strip().isdigit()]
            if len(nets) != len(nums):
                WARN.append(
                    "%s 中并列写法数量不匹配：%s vs %s"
                    % (path.split("\\")[-1], nets, nums)
                )
                continue
            for net, got in zip(nets, nums):
                report(path, net, got)


def main():
    check_legal()
    check_unique()
    check_adc()
    check_docs()

    used = len(pinmap.PINS)
    print("引脚表体检")
    print("  已定义 %d 脚，空闲 %d 脚：%s" % (used, len(pinmap.FREE), pinmap.FREE))
    for w in WARN:
        print("  [i] %s" % w)
    if FAIL:
        print("")
        for f in FAIL:
            print("  [X] %s" % f)
        print("\n结论：%d 处不合格" % len(FAIL))
        return 1
    print("\n结论：全部通过（复用合法、无重复占用、文档与权威表一致）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
