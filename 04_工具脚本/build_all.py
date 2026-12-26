# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""统一构建脚本：把 helper 头与正文/内容拼装成生成器，再执行。

用法（在 04_工具脚本 目录下）：
    python build_all.py

四个文档：
    1 规范        gen_spec_docx_part1.py + gen_spec_docx_part2.py
    2 双核架构    gen_arch_docx.py（自包含）
    3 内核选型    gen_arch_docx.py 的 helper 头 + content_kernel.py
    4 原理图      gen_arch_docx.py 的 helper 头 + content_sch.py
"""
import io
import os
import re
import runpy
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
ARCH = os.path.join(HERE, "gen_arch_docx.py")
MARK = "# ---------------------------------------------------------------- 封面"

ROOT = _REPO + r"\01_文档"
OUTS = {
    "kernel": (os.path.join(ROOT, r"02_内核\PHM-32A_内核选型论证_Zephyr与FreeRTOS_V1.0_20251206.docx"),
               "PHM-32A 设备状态监测与故障预警终端　内核选型论证"),
    "sch": (os.path.join(ROOT, r"03_原理图\PHM-32A_原理图设计说明书_V1.3_20251220.docx"),
            "PHM-32A 设备状态监测与故障预警终端　原理图设计说明书"),
}


def make(kind):
    """拼装 helper 头 + 正文，返回可直接 exec 的源码。"""
    head = io.open(ARCH, encoding="utf-8").read().split(MARK)[0]
    out_path, header_text = OUTS[kind]
    head = re.sub(r'OUT = r"[^"]+"', lambda m: 'OUT = r"%s"' % out_path, head)
    sch_v11 = head.replace(r'hp.add_run("\tv1.0")', r'hp.add_run("\tv1.3")')
    if kind == "sch":
        head = sch_v11

    # 页眉左半部分：整段替换（保留右半的版本号 run）
    head = re.sub(r'run\("PHM-32A 设备状态监测与故障预警终端　[^"]*"\)',
                  lambda m: 'run("%s")' % header_text, head)
    body_file = "content_kernel.py" if kind == "kernel" else "content_sch.py"
    body = io.open(os.path.join(HERE, body_file), encoding="utf-8").read()
    if "doc.save(OUT)" not in body:
        body += '\ndoc.save(OUT)\nprint("saved", OUT)\n'
    return head + "\n" + body


def run(name, fn):
    try:
        fn()
        print("[OK]  ", name)
    except Exception:
        print("[FAIL]", name)
        traceback.print_exc()


def build_kernel():
    code = make("kernel")
    io.open(os.path.join(HERE, "_gen_kernel.py"), "w", encoding="utf-8").write(code)
    exec(compile(code, "_gen_kernel.py", "exec"), {"__name__": "__main__"})


def build_sch():
    code = make("sch")
    io.open(os.path.join(HERE, "_gen_sch.py"), "w", encoding="utf-8").write(code)
    exec(compile(code, "_gen_sch.py", "exec"), {"__name__": "__main__"})


def build_arch():
    runpy.run_path(ARCH, run_name="__main__")


def build_spec():
    runpy.run_path(os.path.join(HERE, "gen_spec_docx_part2.py"), run_name="__main__")


if __name__ == "__main__":
    for name, fn in (("规范 V0.3", build_spec), ("双核架构 V1.0", build_arch),
                     ("内核选型 V1.0", build_kernel), ("原理图说明书 V1.3", build_sch)):
        run(name, fn)
