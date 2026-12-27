#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
plc_dl.py 的纯 Python 测试（unittest，无第三方依赖）。
运行：python -X utf8 04_工具脚本/verify/test_plc_dl.py
覆盖：汇编→编码的每类指令、非法输入报错、pack 头字段、validate 各返回码、CLI 往返。
"""
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

_HERE = os.path.dirname(os.path.abspath(__file__))
_TOOLS = os.path.dirname(_HERE)
if _TOOLS not in sys.path:
    sys.path.insert(0, _TOOLS)

import plc_dl as P  # noqa: E402

DEMO = os.path.join(_TOOLS, "plc_demo.il")


class TestCrcAndHeader(unittest.TestCase):
    def test_crc32_known(self):
        self.assertEqual(zlib.crc32(b"123456789") & 0xFFFFFFFF, 0xCBF43926)
        # 我方实现的 pack 使用 zlib.crc32（同为 IEEE 802.3 反射版）
        img = P.pack_image(P.words_to_code([P.END_WORD]), build_id=0x11223344, prog_ver=7, flags=1)
        magic, fmt, flags, code_len, code_crc, build_id, prog_ver, reserved, hdr_crc = P.header_fields(img)
        self.assertEqual(magic, P.PROG_MAGIC)
        self.assertEqual(fmt, P.FMT_VER)
        self.assertEqual(flags, P.FLAG_STOP_ONLY)
        self.assertEqual(code_len, 1)
        self.assertEqual(build_id, 0x11223344)
        self.assertEqual(prog_ver, 7)
        self.assertEqual(reserved, 0)
        self.assertEqual(code_crc, zlib.crc32(img[32:]) & 0xFFFFFFFF)
        self.assertEqual(hdr_crc, zlib.crc32(img[:28]) & 0xFFFFFFFF)
        self.assertEqual(len(img), 36)
        # 小端头前 4 字节 = "PHMP"
        self.assertEqual(img[:4], b"PHMP")

    def test_pack_rejects_bad_code(self):
        with self.assertRaises(ValueError):
            P.pack_image(b"\x00\x00\x00\x00")   # 无 END → 静态错


class TestAssemble(unittest.TestCase):
    def test_demo_assembles(self):
        text = Path(DEMO).read_text(encoding="utf-8")
        words = P.assemble(text)
        self.assertEqual(len(words), 13)
        self.assertEqual(words[-1], P.END_WORD)
        # 抽样核对编码
        self.assertEqual(words[0], P.ins_make(P.OP_LD, 0, P.BASE_S + 1))
        self.assertEqual(words[1], P.ins_make(P.OP_AND, 0, P.BASE_S + 3))
        self.assertEqual(words[2], P.ins_make(P.OP_ANDN, 0, P.BASE_S + 4))
        self.assertEqual(words[3], P.ins_make(P.OP_OUT, 0, P.Y3))
        self.assertEqual(words[5], P.ins_make(P.OP_TON, 0, 300))
        self.assertEqual(words[7], P.ins_make(P.OP_SET, 0, P.BASE_M + 0))
        self.assertEqual(words[9], P.ins_make(P.OP_RST, 0, P.BASE_M + 0))
        self.assertEqual(words[11], P.ins_make(P.OP_OUT, 0, P.BASE_M + 1))
        rc, _ = P.check_code(P.words_to_code(words))
        self.assertEqual(rc, P.ERR_OK)

    def test_all_ops_encode(self):
        src = """
        LD X0
        LDN X15
        AND Y1
        ANDN M0
        OR S0
        ORN T7
        OR C7
        OUT Y3
        SET M63
        RST M0
        TON T7, K=5
        CTU C7, 1
        RST_T T0
        RST_C C0
        NOP
        END
        """
        words = P.assemble(src)
        self.assertEqual(len(words), 16)
        self.assertEqual(words[10], P.ins_make(P.OP_TON, 7, 5))
        self.assertEqual(words[11], P.ins_make(P.OP_CTU, 7, 1))
        self.assertEqual(words[12], P.ins_make(P.OP_RST_T, 0, 0))
        self.assertEqual(words[13], P.ins_make(P.OP_RST_C, 0, 0))
        self.assertEqual(P.check_code(P.words_to_code(words))[0], P.ERR_OK)

    def test_asm_errors(self):
        bad = [
            ("LD X16", "X0..X15"),
            ("LD Y16", "Y0..Y15"),
            ("LD M64", "M0..M63"),
            ("OUT Y2", "Y3"),
            ("SET S0", "Y3"),
            ("RST X0", "Y3"),
            ("OUT X0", "Y3"),
            ("TON T8, 1", "越界"),
            ("CTU C0", "通道号"),
            ("FOO X0", "未知指令"),
            ("LD Q0", "位地址"),
            ("END\nLD X0", "最后一条必须是 END"),
            ("   ; 只有注释", "没有任何指令"),
        ]
        for src, needle in bad:
            with self.assertRaises(P.AsmError) as cm:
                w = P.assemble(src)
                rc, msg = P.check_code(P.words_to_code(w))
                if rc != P.ERR_OK:
                    raise P.AsmError(msg)
            self.assertIn(needle, str(cm.exception), msg="%r -> %s" % (src, cm.exception))

    def test_comments_and_case(self):
        words = P.assemble("  ld x0  ; comment\n  out y3 // tail\n  end ;done\n")
        self.assertEqual(words, [P.ins_make(P.OP_LD, 0, 0), P.ins_make(P.OP_OUT, 0, P.Y3), P.END_WORD])

    def test_end_not_last_is_static_error(self):
        words = P.assemble("END\nLD X0\nEND")
        rc, _ = P.check_code(P.words_to_code(words))
        self.assertEqual(rc, P.ERR_STATIC)


class TestValidate(unittest.TestCase):
    def _good_image(self):
        return P.pack_image(P.words_to_code(P.assemble(Path(DEMO).read_text(encoding="utf-8"))),
                            build_id=0x10, prog_ver=1, flags=1)

    def test_good(self):
        img = self._good_image()
        self.assertEqual(P.validate_image(img)[0], P.ERR_OK)

    def test_codes(self):
        img = self._good_image()
        self.assertEqual(P.validate_image(img[:31])[0], P.ERR_LENGTH)
        self.assertEqual(P.validate_image(img + b"\x00")[0], P.ERR_LENGTH)

        bad = bytearray(img)
        bad[0] ^= 0x55
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_FORMAT)

        bad = bytearray(img)
        bad[4] ^= 0x01
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_FORMAT)

        bad = bytearray(img)
        struct.pack_into("<H", bad, 6, 0x0002)
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_FORMAT)

        bad = bytearray(img)
        struct.pack_into("<I", bad, 24, 1)
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_FORMAT)

        bad = bytearray(img)
        bad[28] ^= 1
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_CRC)

        bad = bytearray(img)
        bad[32] ^= 1
        self.assertEqual(P.validate_image(bytes(bad))[0], P.ERR_CRC)

    def test_static_5(self):
        img = bytearray(self._good_image())
        code = bytearray(img[32:])
        # 把第一条 LD S1 改成 OUT Y2（合法 opcode，非法写目标）
        struct.pack_into("<I", code, 0, P.ins_make(P.OP_OUT, 0, P.BASE_Y + 2))
        img[32:] = code
        struct.pack_into("<I", img, 12, zlib.crc32(code) & 0xFFFFFFFF)
        struct.pack_into("<I", img, 28, zlib.crc32(img[:28]) & 0xFFFFFFFF)
        rc, msg = P.validate_image(bytes(img))
        self.assertEqual(rc, P.ERR_STATIC, msg)

    def test_code_len_0_and_over(self):
        img = bytearray(self._good_image())
        struct.pack_into("<I", img, 8, 0)
        struct.pack_into("<I", img, 28, zlib.crc32(img[:28]) & 0xFFFFFFFF)
        self.assertEqual(P.validate_image(bytes(img))[0], P.ERR_FORMAT)
        img = bytearray(self._good_image())
        struct.pack_into("<I", img, 8, 1025)
        struct.pack_into("<I", img, 28, zlib.crc32(img[:28]) & 0xFFFFFFFF)
        self.assertEqual(P.validate_image(bytes(img))[0], P.ERR_FORMAT)


class TestCli(unittest.TestCase):
    def test_asm_image_validate_disasm(self):
        with tempfile.TemporaryDirectory() as td:
            code_out = os.path.join(td, "demo.code.bin")
            img_out = os.path.join(td, "demo.prg")
            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "asm", DEMO, "-o", code_out, "--image", img_out,
                                "--build-id", "0x1234", "--prog-ver", "2"],
                               capture_output=True, text=True, encoding="utf-8")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue(os.path.exists(code_out) and os.path.exists(img_out))
            code = Path(code_out).read_bytes()
            self.assertEqual(len(code), 13 * 4)
            img = Path(img_out).read_bytes()
            self.assertEqual(len(img), 32 + len(code))

            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "validate", img_out], capture_output=True, text=True, encoding="utf-8")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("DL_ERR=0", r.stdout)

            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "disasm", img_out], capture_output=True, text=True, encoding="utf-8")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("TON T0, K=300", r.stdout)
            self.assertIn("OUT Y3", r.stdout)
            self.assertIn("总长       %d 字节" % len(img), r.stdout)

            # 篡改 1 字节 → validate 必须失败并报 DL_ERR=6
            bad = os.path.join(td, "bad.prg")
            b = bytearray(img)
            b[-1] ^= 0x01
            Path(bad).write_bytes(bytes(b))
            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "validate", bad], capture_output=True, text=True, encoding="utf-8")
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("DL_ERR=6", r.stderr)

            # pack 子命令：code → prg，再 validate
            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "pack", code_out, "-o", os.path.join(td, "p2.prg"),
                                "--build-id", "7", "--prog-ver", "3"],
                               capture_output=True, text=True, encoding="utf-8")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(P.validate_image(Path(td, "p2.prg").read_bytes())[0], P.ERR_OK)

            # 非法 flags：校验失败时不得落盘任何文件（不残留坏镜像）
            bad_code = os.path.join(td, "noout.code.bin")
            bad_img = os.path.join(td, "noout.prg")
            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "asm", DEMO, "-o", bad_code, "--image", bad_img, "--flags", "2"],
                               capture_output=True, text=True, encoding="utf-8")
            self.assertNotEqual(r.returncode, 0)
            self.assertFalse(os.path.exists(bad_code) or os.path.exists(bad_img))
            bad_pack = os.path.join(td, "noout2.prg")
            r = subprocess.run([sys.executable, "-X", "utf8", os.path.join(_TOOLS, "plc_dl.py"),
                                "pack", code_out, "-o", bad_pack, "--flags", "2"],
                               capture_output=True, text=True, encoding="utf-8")
            self.assertNotEqual(r.returncode, 0)
            self.assertFalse(os.path.exists(bad_pack))


if __name__ == "__main__":
    unittest.main(verbosity=2)
