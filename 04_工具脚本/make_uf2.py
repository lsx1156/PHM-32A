# -*- coding: utf-8 -*-
"""把 RP2350 的一个或多个 .bin 打包成 UF2（不依赖 picotool）。

用法：
  python make_uf2.py -o out.uf2 app.bin@0x10000000 core1.bin@0x10100000

家族号默认 0xE48BFF59（RP2350 Arm Secure）。
"""
import struct
import sys

MAGIC0 = 0x0A324655
MAGIC1 = 0x9E5D5157
MAGIC_END = 0x0AB16F30
FLAG_FAMILY_ID = 0x00002000
FAMILY_RP2350_ARM_S = 0xE48BFF59
PAYLOAD = 256


def segments(spec):
    with open(spec["path"], "rb") as f:
        data = f.read()
    if not data:
        raise SystemExit("empty input: %s" % spec["path"])
    for i in range(0, len(data), PAYLOAD):
        yield spec["addr"] + i, data[i:i + PAYLOAD]


def pack(specs, uf2_path):
    all_blocks = []
    for spec in specs:
        all_blocks.extend(segments(spec))
    total = len(all_blocks)
    out = bytearray()
    for idx, (addr, chunk) in enumerate(all_blocks):
        blk = bytearray(512)
        struct.pack_into("<IIIIIIII", blk, 0,
                         MAGIC0, MAGIC1, FLAG_FAMILY_ID,
                         addr, PAYLOAD, idx, total,
                         FAMILY_RP2350_ARM_S)
        blk[32:32 + len(chunk)] = chunk
        for i in range(32 + len(chunk), 32 + PAYLOAD):
            blk[i] = 0xFF
        struct.pack_into("<I", blk, 508, MAGIC_END)
        out += blk
    with open(uf2_path, "wb") as f:
        f.write(out)
    return total


def main(argv):
    if "-o" in argv:
        oi = argv.index("-o")
        out_path = argv[oi + 1]
        rest = [a for j, a in enumerate(argv) if j not in (oi, oi + 1)]
    else:
        out_path = "out.uf2"
        rest = argv
    rest = [a for a in rest if not a.startswith("make_uf2")]
    specs = []
    for item in rest:
        if "@" in item:
            path, addr = item.rsplit("@", 1)
        else:
            path, addr = item, "0x10000000"
        specs.append({"path": path, "addr": int(addr, 0)})
    if not specs:
        raise SystemExit(__doc__)
    n = pack(specs, out_path)
    print("segments=%d blocks=%d -> %s" % (len(specs), n, out_path))


if __name__ == "__main__":
    main(sys.argv[1:])
