#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 UF2 烧到目标板（RP2350），并先确认卷确实是 RP2350。

用法:
    python flash_target.py <uf2路径>

判定逻辑:
  1. 扫描所有盘符，读 INFO_UF2.TXT，只有含 "RP2350" 的才是目标板的 BOOTSEL 卷；
  2. 写入前清掉卷上残留的 .uf2（bootloader 只会吃新文件）；
  3. 写完 fsync，然后等卷消失（消失 = bootrom 接受了镜像并重启）；
  4. 卷没消失 = 没吃（family 不符 / 不是 RP2350 / 写保护），直接报错退出。

退出码: 0 成功, 2 没找到 RP2350 BOOTSEL 卷, 3 写后卷未消失。
"""
import os
import shutil
import string
import sys
import time

RP2350_MARK = "RP2350"


def find_bootloader_volumes():
    """返回 [(盘符, INFO 内容)]，只扫当前挂载的可移动/固定盘。"""
    out = []
    for letter in string.ascii_uppercase:
        root = f"{letter}:\\"
        info = os.path.join(root, "INFO_UF2.TXT")
        if not os.path.exists(info):
            continue
        try:
            with open(info, "r", encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            continue
        out.append((root, text))
    return out


def pick_rp2350(volumes):
    for root, text in volumes:
        if RP2350_MARK in text:
            return root, text
    return None, None


def write_uf2(src, dst):
    data = open(src, "rb").read()
    f = open(dst, "wb")
    try:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    finally:
        f.close()
    return len(data)


def main():
    if len(sys.argv) < 2:
        print("用法: python flash_target.py <uf2>")
        return 1
    src = sys.argv[1]
    if not os.path.exists(src):
        print(f"UF2 不存在: {src}")
        return 1

    vols = find_bootloader_volumes()
    if not vols:
        print("没找到任何 BOOTSEL 卷（G: 之类）。请把目标板按住 BOOTSEL 插上。")
        return 2
    for root, text in vols:
        first = text.strip().splitlines()[0] if text.strip() else "(空)"
        mark = "  <-- RP2350" if RP2350_MARK in text else ""
        print(f"发现卷 {root}: {first}{mark}")

    root, text = pick_rp2350(vols)
    if root is None:
        print("!! 这些卷里没有 RP2350。当前插着的是 RP2040 或别的板子，")
        print("!! 用 RP2040 的 bootloader 刷 RP2350 镜像会被静默忽略。")
        return 2

    # 清掉旧文件，避免 bootloader 认名字跳过
    for name in os.listdir(root):
        if name.lower().endswith(".uf2"):
            try:
                os.remove(os.path.join(root, name))
            except OSError:
                pass

    dst = os.path.join(root, f"phm_{int(time.time()) % 100000}.uf2")
    size = write_uf2(src, dst)
    print(f"已写入 {dst} ({size} B)，等待 bootrom 接受...")

    for i in range(200):
        if not os.path.exists(os.path.join(root, "INFO_UF2.TXT")):
            print(f"卷已消失（{i * 0.1:.1f}s），镜像被接受，板子正在启动。")
            return 0
        time.sleep(0.1)

    print("!! 卷没消失 = 镜像没被吃。可能原因: family 不符 / flash 写失败 / 板子不是 RP2350。")
    return 3


if __name__ == "__main__":
    sys.exit(main())
