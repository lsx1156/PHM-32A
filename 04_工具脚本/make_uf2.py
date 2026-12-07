# -*- coding: utf-8 -*-
"""把 RP2350 的 .bin 打包成 UF2（不依赖 picotool）。

用法：python make_uf2.py <input.bin> <output.uf2> [基地址]
默认基地址 0x10000000，家族号 0xE48BFF59（RP2350 Arm Secure）。
"""
import struct
import sys

MAGIC0 = 0x0A324655
MAGIC1 = 0x9E5D5157
MAGIC_END = 0x0AB16F30
FLAG_FAMILY_ID = 0x00002000
FAMILY_RP2350_ARM_S = 0xE48BFF59
PAYLOAD = 256


def pack(bin_path: str, uf2_path: str, base: int = 0x10000000) -> int:
    with open(bin_path, "rb") as f:
        data = f.read()
    if not data:
        raise SystemExit("输入文件为空")

    blocks = [data[i:i + PAYLOAD] for i in range(0, len(data), PAYLOAD)]
    total = len(blocks)
    out = bytearray()
    for idx, chunk in enumerate(blocks):
        blk = bytearray(512)
        struct.pack_into("<IIIIIIII", blk, 0,
                         MAGIC0, MAGIC1, FLAG_FAMILY_ID,
                         base + idx * PAYLOAD, PAYLOAD, idx, total,
                         FAMILY_RP2350_ARM_S)
        blk[32:32 + len(chunk)] = chunk
        # 尾部补 0xFF，让空余区保持擦除态
        for i in range(32 + len(chunk), 32 + PAYLOAD):
            blk[i] = 0xFF
        struct.pack_into("<I", blk, 508, MAGIC_END)
        out += blk

    with open(uf2_path, "wb") as f:
        f.write(out)
    return total


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    base = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x10000000
    n = pack(sys.argv[1], sys.argv[2], base)
    print("blocks=%d  ->  %s" % (n, sys.argv[2]))
