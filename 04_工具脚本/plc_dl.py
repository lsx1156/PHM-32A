#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
plc_dl.py —— 附加逻辑 PHM-IL v1.0 主机侧工具（只依赖 Python 标准库）。

子命令：
  asm      <source.il> [-o OUT.code] [--image FILE] [--build-id N] [--prog-ver N] [--flags N]
  pack     <code.bin> [-o OUT.prg] [--build-id N] [--prog-ver N] [--flags N]
  validate <image.prg>
  disasm   <image.prg | code.bin>

说明（口径以《PHM-32A_PLC程序在线下载_设计方案 V1.1》为准）：
  - 镜像 = 32 字节头（小端）+ code_len 条 32 位定长指令。
  - 指令字 = [31:24] opcode | [23:16] 定时器/计数器序号 n | [15:0] 位地址或预设值 a。
  - 位地址区：X 0x0000+n、Y 0x0100+n、M 0x0200+n、S 0x0300+n；
    只读触点 Tn 0x0400+n、Cn 0x0500+n（TON/CTU 的 done）。
  - 写目标只允许 M0..M63 或 Y3（0x0103，= DO4）。
  - 校验返回码与 DL_ERR 同号：0 通过 / 4 格式 / 5 静态 / 6 CRC / 7 长度。
"""
import argparse
import io
import os
import struct
import sys
import time
import zlib

# ---------- 常量 ----------
PROG_MAGIC = 0x504D4850      # "PHMP"（字节 P H M P）
DIR_MAGIC = 0x49444850       # "PHDI"
FMT_VER = 0x0100
FLAG_STOP_ONLY = 0x0001
FLAG_ALL = 0x0001
HEADER_SIZE = 32
MAX_INST = 1024
MAX_IMAGE = HEADER_SIZE + MAX_INST * 4
MAX_CODE = MAX_INST * 4

ERR_OK = 0
ERR_FORMAT = 4
ERR_STATIC = 5
ERR_CRC = 6
ERR_LENGTH = 7

# opcode
OP_NOP = 0x00
OP_LD = 0x01
OP_LDN = 0x02
OP_AND = 0x03
OP_ANDN = 0x04
OP_OR = 0x05
OP_ORN = 0x06
OP_OUT = 0x07
OP_SET = 0x08
OP_RST = 0x09
OP_TON = 0x20
OP_CTU = 0x21
OP_RST_T = 0x22
OP_RST_C = 0x23
OP_END = 0x7F
END_WORD = OP_END << 24

OP_NAMES = {
    OP_NOP: "NOP", OP_LD: "LD", OP_LDN: "LDN", OP_AND: "AND", OP_ANDN: "ANDN",
    OP_OR: "OR", OP_ORN: "ORN", OP_OUT: "OUT", OP_SET: "SET", OP_RST: "RST",
    OP_TON: "TON", OP_CTU: "CTU", OP_RST_T: "RST_T", OP_RST_C: "RST_C", OP_END: "END",
}
LOGIC_OPS = {OP_LD, OP_LDN, OP_AND, OP_ANDN, OP_OR, OP_ORN}
WRITE_OPS = {OP_OUT, OP_SET, OP_RST}

BASE_X = 0x0000
BASE_Y = 0x0100
BASE_M = 0x0200
BASE_S = 0x0300
BASE_T = 0x0400
BASE_C = 0x0500
Y3 = 0x0103

# ---------- 编码 / 解码 ----------


def ins_make(op, n=0, a=0):
    return ((op & 0xFF) << 24) | ((n & 0xFF) << 16) | (a & 0xFFFF)


def ins_op(w):
    return (w >> 24) & 0xFF


def ins_n(w):
    return (w >> 16) & 0xFF


def ins_a(w):
    return w & 0xFFFF


def bit_readable(a):
    if a < 16:
        return True                                   # X0..X15
    if BASE_Y <= a < BASE_Y + 16:
        return True                                   # Y0..Y15
    if BASE_M <= a < BASE_M + 64:
        return True                                   # M0..M63
    if BASE_S <= a < BASE_S + 8:
        return True                                   # S0..S7
    if BASE_T <= a < BASE_T + 8:
        return True                                   # T0..T7 只读触点
    if BASE_C <= a < BASE_C + 8:
        return True                                   # C0..C7 只读触点
    return False


def bit_writable(a):
    if a == Y3:
        return True
    return BASE_M <= a < BASE_M + 64


def check_code(code):
    """与 C 端 phm_prog_check_code 同口径的静态校验；返回 (rc, 文本)。"""
    if code is None or len(code) == 0 or len(code) % 4 != 0 or len(code) > MAX_CODE:
        return ERR_STATIC, "指令区长度非法"
    n = len(code) // 4
    saw_end = False
    for i in range(n):
        w = struct.unpack_from("<I", code, i * 4)[0]
        op, nn, a = ins_op(w), ins_n(w), ins_a(w)
        if op in LOGIC_OPS:
            if nn != 0:
                return ERR_STATIC, "第 %d 条: %s 的中间字节非 0" % (i, OP_NAMES[op])
            if not bit_readable(a):
                return ERR_STATIC, "第 %d 条: %s 地址 0x%04X 不可读或越界" % (i, OP_NAMES[op], a)
        elif op in WRITE_OPS:
            if nn != 0:
                return ERR_STATIC, "第 %d 条: %s 的中间字节非 0" % (i, OP_NAMES[op])
            if not bit_writable(a):
                return ERR_STATIC, "第 %d 条: %s 写目标 0x%04X 非法（只许 M0..M63 或 Y3）" % (i, OP_NAMES[op], a)
        elif op in (OP_TON, OP_CTU):
            if nn >= 8:
                return ERR_STATIC, "第 %d 条: %s 序号 %d 越界（0..7）" % (i, OP_NAMES[op], nn)
        elif op in (OP_RST_T, OP_RST_C):
            if nn >= 8 or a != 0:
                return ERR_STATIC, "第 %d 条: %s 必须 n=0..7 且低 16 位为 0" % (i, OP_NAMES[op])
        elif op == OP_NOP:
            if w != 0:
                return ERR_STATIC, "第 %d 条: NOP 必须为 0" % i
        elif op == OP_END:
            if w != END_WORD or i + 1 != n:
                return ERR_STATIC, "第 %d 条: END 必须是 0x7F000000 且为最后一条" % i
            saw_end = True
        else:
            return ERR_STATIC, "第 %d 条: 未知 opcode 0x%02X" % (i, op)
    if not saw_end:
        return ERR_STATIC, "缺少 END（必须为最后一条）"
    return ERR_OK, "静态校验通过"


def format_addr(a):
    if BASE_T <= a < BASE_T + 8:
        return "T%d" % (a - BASE_T)
    if BASE_C <= a < BASE_C + 8:
        return "C%d" % (a - BASE_C)
    if BASE_S <= a < BASE_S + 8:
        return "S%d" % (a - BASE_S)
    if BASE_M <= a < BASE_M + 64:
        return "M%d" % (a - BASE_M)
    if BASE_Y <= a < BASE_Y + 16:
        return "Y%d" % (a - BASE_Y)
    if a < 16:
        return "X%d" % a
    return "?0x%04X" % a


def disasm_words(code):
    lines = []
    n = len(code) // 4
    for i in range(n):
        w = struct.unpack_from("<I", code, i * 4)[0]
        op, nn, a = ins_op(w), ins_n(w), ins_a(w)
        name = OP_NAMES.get(op, "?OP%02X" % op)
        if op in LOGIC_OPS or op in WRITE_OPS:
            text = "%s %s" % (name, format_addr(a))
        elif op in (OP_TON, OP_CTU):
            text = "%s T%d, K=%d" % (name, nn, a)
        elif op in (OP_RST_T, OP_RST_C):
            text = "%s %s%d" % (name, "T" if op == OP_RST_T else "C", nn)
        elif op == OP_END:
            text = "END"
        else:
            text = "%s ; word=0x%08X" % (name, w)
        lines.append("%04d  %08X  %s" % (i, w, text))
    return lines


# ---------- 汇编 ----------

ADDR_RE = r"([XYMSTC])(\d+)"


class AsmError(Exception):
    pass


def parse_addr(tok, lineno):
    import re
    m = re.fullmatch(ADDR_RE, tok.strip(), re.IGNORECASE)
    if not m:
        raise AsmError("第 %d 行: 位地址写法不对: %r（应为 X0..X15/Y0..Y15/M0..M63/S0..S7/T0..T7/C0..C7）" % (lineno, tok))
    area, num = m.group(1).upper(), int(m.group(2))
    if area == "X":
        if num > 15:
            raise AsmError("第 %d 行: X 只有 X0..X15，收到 %s%d" % (lineno, area, num))
        return BASE_X + num
    if area == "Y":
        if num > 15:
            raise AsmError("第 %d 行: Y 只有 Y0..Y15，收到 %s%d" % (lineno, area, num))
        return BASE_Y + num
    if area == "M":
        if num > 63:
            raise AsmError("第 %d 行: M 只有 M0..M63，收到 %s%d" % (lineno, area, num))
        return BASE_M + num
    if area == "S":
        if num > 7:
            raise AsmError("第 %d 行: S 只有 S0..S7，收到 %s%d" % (lineno, area, num))
        return BASE_S + num
    if area == "T":
        if num > 7:
            raise AsmError("第 %d 行: T 只有 T0..T7，收到 %s%d" % (lineno, area, num))
        return BASE_T + num
    if area == "C":
        if num > 7:
            raise AsmError("第 %d 行: C 只有 C0..C7，收到 %s%d" % (lineno, area, num))
        return BASE_C + num
    raise AsmError("第 %d 行: 不认识的位区 %r" % (lineno, area))


def parse_number(tok, lineno):
    s = tok.strip().replace("_", "")
    try:
        low = s.lower()
        if low.startswith("k="):
            s = s[2:]
        elif low.startswith("k"):
            s = s[1:]
        val = int(s, 0)
    except ValueError:
        raise AsmError("第 %d 行: 预设值必须是十进制/0x 十六进制整数: %r" % (lineno, tok))
    if not (0 <= val <= 0xFFFF):
        raise AsmError("第 %d 行: 预设值 K 超出 0..65535" % lineno)
    return val


def assemble(text):
    """把 .il 文本汇编为指令字列表。注释用 ';' 或 '//' 到行尾。"""
    words = []
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw
        for mark in (";", "//"):
            idx = line.find(mark)
            if idx >= 0:
                line = line[:idx]
        line = line.strip()
        if not line:
            continue
        parts = line.replace(",", " ").split()
        mn = parts[0].upper()
        args = parts[1:]

        if mn == "NOP":
            if args:
                raise AsmError("第 %d 行: NOP 不带操作数" % lineno)
            words.append(0)
        elif mn == "END":
            if args:
                raise AsmError("第 %d 行: END 不带操作数" % lineno)
            words.append(END_WORD)
        elif mn in ("LD", "LDN", "AND", "ANDN", "OR", "ORN"):
            if len(args) != 1:
                raise AsmError("第 %d 行: %s 需要 1 个位地址" % (lineno, mn))
            op = {"LD": OP_LD, "LDN": OP_LDN, "AND": OP_AND, "ANDN": OP_ANDN,
                  "OR": OP_OR, "ORN": OP_ORN}[mn]
            a = parse_addr(args[0], lineno)
            words.append(ins_make(op, 0, a))
        elif mn in ("OUT", "SET", "RST"):
            if len(args) != 1:
                raise AsmError("第 %d 行: %s 需要 1 个写目标（M0..M63 或 Y3）" % (lineno, mn))
            a = parse_addr(args[0], lineno)
            if not bit_writable(a):
                raise AsmError("第 %d 行: %s 写目标 %s 非法：只能写 M0..M63 或 Y3（基础联锁位 Y0..Y2 由基础逻辑独占）"
                               % (lineno, mn, args[0]))
            op = {"OUT": OP_OUT, "SET": OP_SET, "RST": OP_RST}[mn]
            words.append(ins_make(op, 0, a))
        elif mn in ("TON", "CTU"):
            if len(args) != 2:
                raise AsmError("第 %d 行: %s 需要“通道号, 预设值K”，例如 TON T0, 50" % (lineno, mn))
            ch = args[0].strip().upper()
            prefix, numtxt = ch[0], ch[1:]
            expect = "T" if mn == "TON" else "C"
            if prefix != expect or not numtxt.isdigit():
                raise AsmError("第 %d 行: %s 的通道号应为 %s0..%s7，收到 %r" % (lineno, mn, expect, expect, args[0]))
            n = int(numtxt)
            if n > 7:
                raise AsmError("第 %d 行: %s 通道号 %d 越界（只有 8 个）" % (lineno, mn, n))
            k = parse_number(args[1], lineno)
            words.append(ins_make(OP_TON if mn == "TON" else OP_CTU, n, k))
        elif mn in ("RST_T", "RST_C"):
            if len(args) != 1:
                raise AsmError("第 %d 行: %s 需要 1 个通道号" % (lineno, mn))
            ch = args[0].strip().upper()
            expect = "T" if mn == "RST_T" else "C"
            if not ch.startswith(expect) or not ch[1:].isdigit() or int(ch[1:]) > 7:
                raise AsmError("第 %d 行: %s 通道号应为 %s0..%s7，收到 %r" % (lineno, mn, expect, expect, args[0]))
            words.append(ins_make(OP_RST_T if mn == "RST_T" else OP_RST_C, int(ch[1:]), 0))
        else:
            raise AsmError("第 %d 行: 未知指令 %r（PHM-IL v1.0 只有 15 条：LD/LDN/AND/ANDN/OR/ORN/OUT/SET/RST/TON/CTU/RST_T/RST_C/NOP/END）"
                           % (lineno, parts[0]))

    if len(words) == 0:
        raise AsmError("没有任何指令")
    if len(words) > MAX_INST:
        raise AsmError("指令条数 %d 超过上限 %d" % (len(words), MAX_INST))
    if words[-1] != END_WORD:
        raise AsmError("最后一条必须是 END")
    return words


def words_to_code(words):
    return b"".join(struct.pack("<I", w) for w in words)


# ---------- 镜像 ----------


def header_fields(img):
    return struct.unpack("<IHHIIIIII", img[:32])


def pack_image(code, build_id=None, prog_ver=1, flags=FLAG_STOP_ONLY):
    rc, msg = check_code(code)
    if rc != ERR_OK:
        raise ValueError(msg)
    n = len(code) // 4
    if build_id is None:
        build_id = int(time.time()) & 0xFFFFFFFF
    code_crc = zlib.crc32(code) & 0xFFFFFFFF
    hdr = struct.pack("<IHHIIIII", PROG_MAGIC, FMT_VER, flags, n, code_crc, build_id & 0xFFFFFFFF,
                      prog_ver & 0xFFFFFFFF, 0)
    hdr_crc = zlib.crc32(hdr) & 0xFFFFFFFF
    return hdr + struct.pack("<I", hdr_crc) + code


def validate_image(img):
    """返回 (rc, 文本)。rc 同 DL_ERR。"""
    if img is None or len(img) < HEADER_SIZE:
        return ERR_LENGTH, "镜像长度 %d < %d（长度不符）" % (0 if img is None else len(img), HEADER_SIZE)
    magic, fmt, flags, code_len, code_crc, build_id, prog_ver, reserved, hdr_crc = header_fields(img)
    if magic != PROG_MAGIC:
        return ERR_FORMAT, "magic 错：0x%08X" % magic
    if fmt != FMT_VER:
        return ERR_FORMAT, "fmt_ver 错：0x%04X" % fmt
    if flags & ~FLAG_ALL:
        return ERR_FORMAT, "flags 含未定义位：0x%04X" % flags
    if reserved != 0:
        return ERR_FORMAT, "reserved 非 0：%d" % reserved
    if code_len == 0 or code_len > MAX_INST:
        return ERR_FORMAT, "code_len 越界：%d" % code_len
    if len(img) - HEADER_SIZE != code_len * 4:
        return ERR_LENGTH, "字节长度不符：len=%d, 头声明 code_len=%d（应 %d）" % (len(img), code_len, HEADER_SIZE + code_len * 4)
    if hdr_crc != (zlib.crc32(img[:28]) & 0xFFFFFFFF):
        return ERR_CRC, "hdr_crc 错"
    code = img[HEADER_SIZE:]
    if code_crc != (zlib.crc32(code) & 0xFFFFFFFF):
        return ERR_CRC, "code_crc 错"
    return check_code(code)


def print_header(img):
    magic, fmt, flags, code_len, code_crc, build_id, prog_ver, reserved, hdr_crc = header_fields(img)
    print("magic      0x%08X %s" % (magic, "PHMP" if magic == PROG_MAGIC else "(不应)") )
    print("fmt_ver    0x%04X" % fmt)
    print("flags      0x%04X（bit0 STOP-only）" % flags)
    print("code_len   %d 条（指令区 %d 字节）" % (code_len, code_len * 4))
    print("code_crc   0x%08X" % code_crc)
    print("build_id   0x%08X" % build_id)
    print("prog_ver   %d" % prog_ver)
    print("reserved   %d" % reserved)
    print("hdr_crc    0x%08X" % hdr_crc)
    print("总长       %d 字节" % len(img))


# ---------- 子命令 ----------


def _common_pack_args(parser):
    parser.add_argument("--build-id", type=lambda s: int(s, 0), default=None,
                        help="镜像构建号（32 位）；默认取当前 Unix 时间")
    parser.add_argument("--prog-ver", type=lambda s: int(s, 0), default=1,
                        help="程序版本号，默认 1")
    parser.add_argument("--flags", type=lambda s: int(s, 0), default=FLAG_STOP_ONLY,
                        help="flags，默认 1（STOP-only）；仅 bit0 允许为 1")


def main(argv=None):
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

    ap = argparse.ArgumentParser(description="PHM-IL v1.0 汇编 / 打包 / 校验 / 反汇编（主机侧）")
    sub = ap.add_subparsers(dest="cmd")

    p_asm = sub.add_parser("asm", help="把 .il 汇编成 .code.bin，可选同时生成 .prg 镜像")
    p_asm.add_argument("source")
    p_asm.add_argument("-o", "--output", default=None, help="输出 code 文件（默认 <源名>.code.bin）")
    p_asm.add_argument("--image", default=None, help="同时输出 PHM-PRG 镜像到此文件")
    _common_pack_args(p_asm)

    p_pack = sub.add_parser("pack", help="给指令区加 32 字节头，生成 .prg 镜像")
    p_pack.add_argument("code")
    p_pack.add_argument("-o", "--output", default=None, help="输出镜像文件（默认 <code>.prg）")
    _common_pack_args(p_pack)

    p_val = sub.add_parser("validate", help="校验 .prg 镜像（与设备端 phm_prog_validate 同口径）")
    p_val.add_argument("image")

    p_dis = sub.add_parser("disasm", help="反汇编 .prg 镜像或 .code.bin")
    p_dis.add_argument("file")

    a = ap.parse_args(argv)
    if not a.cmd:
        ap.print_help()
        return 2

    if a.cmd == "asm":
        try:
            text = io.open(a.source, encoding="utf-8-sig").read()
            words = assemble(text)
        except OSError as e:
            print("错误: 读不了 %s: %s" % (a.source, e), file=sys.stderr)
            return 1
        except AsmError as e:
            print("汇编失败: %s" % e, file=sys.stderr)
            return 1
        code = words_to_code(words)
        rc, msg = check_code(code)
        if rc != ERR_OK:
            print("汇编失败: %s" % msg, file=sys.stderr)
            return 1
        out = a.output or (os.path.splitext(a.source)[0] + ".code.bin")
        img = None
        if a.image:
            try:
                img = pack_image(code, a.build_id, a.prog_ver, a.flags)
            except (ValueError, struct.error) as e:
                print("打包失败: %s" % e, file=sys.stderr)
                return 1
            rc2, msg2 = validate_image(img)
            if rc2 != ERR_OK:
                print("错误: 镜像校验失败: %s" % msg2, file=sys.stderr)
                return 1
        with open(out, "wb") as f:
            f.write(code)
        print("已汇编 %d 条指令 → %s（%d 字节）" % (len(words), out, len(code)))
        if img is not None:
            with open(a.image, "wb") as f:
                f.write(img)
            print("已生成镜像 → %s（%d 字节）" % (a.image, len(img)))
        return 0

    if a.cmd == "pack":
        try:
            code = open(a.code, "rb").read()
        except OSError as e:
            print("错误: 读不了 %s: %s" % (a.code, e), file=sys.stderr)
            return 1
        try:
            img = pack_image(code, a.build_id, a.prog_ver, a.flags)
        except (ValueError, struct.error) as e:
            print("打包失败: %s" % e, file=sys.stderr)
            return 1
        rc, msg = validate_image(img)
        if rc != ERR_OK:
            print("错误: 镜像校验失败: %s" % msg, file=sys.stderr)
            return 1
        out = a.output or (os.path.splitext(a.code)[0] + ".prg")
        with open(out, "wb") as f:
            f.write(img)
        print("已生成镜像 → %s（%d 字节，%d 条指令）" % (out, len(img), len(code) // 4))
        return 0

    if a.cmd == "validate":
        try:
            img = open(a.image, "rb").read()
        except OSError as e:
            print("错误: 读不了 %s: %s" % (a.image, e), file=sys.stderr)
            return 1
        rc, msg = validate_image(img)
        if rc != ERR_OK:
            print("校验失败（DL_ERR=%d）: %s" % (rc, msg), file=sys.stderr)
            return 1
        print("校验通过（DL_ERR=0）")
        print_header(img)
        return 0

    if a.cmd == "disasm":
        try:
            data = open(a.file, "rb").read()
        except OSError as e:
            print("错误: 读不了 %s: %s" % (a.file, e), file=sys.stderr)
            return 1
        if len(data) >= HEADER_SIZE and struct.unpack_from("<I", data, 0)[0] == PROG_MAGIC:
            magic, fmt, flags, code_len, code_crc, build_id, prog_ver, reserved, hdr_crc = header_fields(data[:32])
            print_header(data)
            code = data[HEADER_SIZE: HEADER_SIZE + code_len * 4]
            print("----")
        else:
            code = data
        for ln in disasm_words(code):
            print(ln)
        return 0

    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
