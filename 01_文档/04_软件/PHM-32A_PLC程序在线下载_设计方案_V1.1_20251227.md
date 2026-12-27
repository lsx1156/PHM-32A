# PHM-32A 软 PLC 程序在线下载设计方案

版本 V1.1（草案） · 2026-12-27 · 状态：**D1–D2 主机侧已实现并通过；D3–D7 未开始**（见 §11 实现记录）

适用基线：固件 `1aef949`、《PHM-32A 分板与板间接口定义 V1.1》、《PHM-32A 架构设计规范 V0.3》第 3.3 条（软 PLC 虚拟机）。

本文只做设计，不改代码、不并入《范围冻结与交付边界》，也不更新其中的"下一阶段"。文中未标注"实测"的数字均为设计目标。

**V1.1 修订（2026-12-27 已拍板）**：一期仅 **STOP 下载**；编程口仅 **USB CDC**；用户程序为 **附加逻辑**（不改写基础联锁与 DO1–DO3，只驱动 DO4 与内部 M/T/C）；本稿**只作设计稿**。指令集沿用 v1.0 的 15 条（§2.3）。V1.0 原文保留，不再修改。

**2026-12-27 晚更新**：用户指示「你搞主机侧能动的」。D1–D2（VM 解释器、镜像校验、主机单测、`plc_dl.py asm/pack/validate/disasm`）已落地，实现口径以 §11 为准；D3–D7 仍未动。

---

## 0. 摘要

送进"下载"的是一份 **PHM-PRG 程序镜像**：32 字节头 + 定长 4 字节指令流。上位机把指令表（IL）源程序汇编成镜像，经 **USB CDC** 上的 Modbus 寄存器窗口分块写入**非活动程序槽**（A/B 双槽），读回校验 CRC 后，在 STOP 状态写一条目录记录完成原子切换。任何一步失败或掉电，上电仍是原来的程序（没有程序就是"无附加逻辑"）。

要点：

1. **一期"在线"的边界**：通过 USB CDC 下载，不拆机、不接 SWD、不重新烧录固件；下载与提交要求用户附加逻辑处于 **STOP**。STOP 只停附加逻辑，基础联锁（报警→DO1、预警→DO2、心跳→DO3）、采样与报警判据照常运行。RUN 中热切换列入二期，不在一期承诺内。
2. **附加逻辑**：固件里的 `phm_plc_scan` 原样保留，继续独占 DO1–DO3；下载的程序只做附加逻辑，只可写 **DO4（bit3，原 SPARE）** 与内部位 M、定时器 T、计数器 C，读 X/S 与基础 DO 状态；不得改写基础联锁的输出。没有程序时设备行为与 `1aef949` 完全一致。
3. **正在执行的程序不在原地改写**。写入永远针对非活动槽；切换只是改一个目录指针。
4. **安全链不交给用户程序**：急停、输出使能、心跳位在 VM 之外由固件强制；VM 只能读写过程映像。
5. **没有解释器就没有可下载的东西**。本方案同时给出必须补的 PHM-IL v1.0 指令集与 PHM-PRG 镜像格式，否则下载进来的是无定义字节。

---

## 1. 现状与约束（以 1aef949 为准）

| 项 | 现状 | 对下载设计的影响 |
|---|---|---|
| 软 PLC | `03_固件/公共/src/phm_plc.c` 是编译进固件的 C 联锁（ALARM→DO1、WARNING→DO2、心跳 DO3、其余清零）；**无字节码、无 VM、无程序存储区** | 基础联锁**保留、不可被下载改写**；要下载的"附加逻辑"必须先定义 PHM-IL 与 PHM-PRG，VM 是新代码 |
| 过程映像 | `phm_plc_t`：`di_image`/`do_image` 各 16 位，`scan_count`，`last_scan_us` | VM 读 X/S 与基础 DO 状态，写自己的 M/T/C 与 Y3；最终 `do_image = 基础输出 \| 附加 Y3`，再经安全门 |
| 扫描节拍 | Core 0 每 10 ms 一帧（k_timer→信号量），一帧 = 输入刷新→基础联锁→输出刷新→报警判据→喂狗 | VM 每帧执行一次（仅 RUN 时）；基础联锁顺序不变 |
| Modbus | `phm_modbus.c`：从站，FC 0x03/0x06/0x10，`PHM_MB_REG_COUNT = 32`，0..20 已用，21..31 空闲 | 21..31 扩展为模式/程序状态/DL 状态/VM 的 M 四字；另开 0x0100 起的下载窗口 |
| Flash 分区 | `storage_partition` @0x1F0000，64 KB：日志 56 KB（0x1F0000–0x1FDFFF）+ 参数 8 KB（0x1FE000–0x1FFFFF，A/B 两页） | 程序槽另分配，不动日志/参数 |
| 固件位置 | Core 0 镜像从 0x10000000 起；Core 1 在 0x10100000（偏移 0x100000）；当前 core0 zephyr.elf FLASH 约 46 KB | 0x120000–0x1EFFFF 约 832 KB 空闲 |
| Flash 写规则 | 必须经 `flash_busy_begin()` 停 Core 1 并等 ACK，写完 `flash_busy_end()` + 缓存刷新；编程粒度 256 B；实测擦 4 KB 扇区 ≈ 26.2 ms，写 256 B 页 ≈ 567 µs | 一次下载需擦 2 扇区 + 写 16 页；停 Core 1 期间 HMI 任务暂停，STOP 状态下可接受 |
| RAM | 520 KB SRAM；SRAM 分配已很紧（lexer、LVGL 双缓冲等均为静态） | VM 与下载缓冲全部静态，目标 < 1.5 KB；禁止 malloc |
| 串口 | UART0 已规划作 RS485 Modbus；USB CDC 现用于日志文本 | **一期编程口只用 USB CDC**，RS485 不在本期；平台层把 CDC 字节按帧交同一个 `phm_app_on_modbus()` |

---

## 2. 程序模型：PHM-IL v1.0（主机侧已实现）

### 2.1 执行语义

沿用《规范》3.3 条：**定长整型、过程映像区、无指针、无动态内存**。

每个 10 ms 扫描帧重复：

```
固件: X ← 硬件 DI 采样（高有效，bit0..3）
      基础联锁 phm_plc_scan（原样保留）：报警→DO1、预警→DO2、心跳 DO3，急停/DO_EN 强制清零
      S 系统位 ← 当前状态（报警、预警、心跳、DO_EN、急停、ACK）
VM  : 仅 RUN 时执行；从 0 号指令顺序执行到 END；acc 为 1 位逻辑结果
      只能写 M0..M63、Y3（→DO4）、T/C；读 X、S、Y（基础输出）
固件: do_image = (base_out & 0x0007) | (vm_y & 0x0008)；再 & ((do_en && !estop) ? 0xFFFF : 0)
```

- VM 无循环、无跳转：指令条数 = 执行条数，WCET 可直接按条数算。
- VM 的"触点"每帧按当前映像求值；Y0..Y2 对 VM 只读（显示基础联锁输出），写 Y0..Y2 的指令在装载时即被拒。
- STOP（MODE=0）时 VM 不执行，Y3 视为 0，DO4 断开；DO1–DO3 与其它固件功能照旧运行。
- 基础联锁不可被下载内容改写：没有镜像时设备行为与 `1aef949` 完全一致。

### 2.2 地址区

| 区 | 数量 | 读 | 写 | 含义 |
|---|---|---|---|---|
| X0..X15 | 16 位 | VM | 固件 | 输入映像：X0..X3 = DI1..DI4（bit0..3），X4..X15 预留 |
| Y0..Y15 | 16 位 | VM | VM 仅可写 Y3 | Y0..Y2 = 基础联锁输出（只读）；Y3 → DO4，附加逻辑唯一可写的物理输出 |
| M0..M63 | 64 位（4 个 16 位字） | VM | VM | 内部继电器，断电不保持；STOP→RUN 清零 |
| S0..S7 | 8 位 | VM | 固件 | 系统只读位，见表 2-1 |
| T0..T7 | 8 个 | VM | VM(指令) | TON 定时器，时基 10 ms，16 位当前值 |
| C0..C7 | 8 个 | VM | VM(指令) | CTU 计数器，16 位 |
| VW0..VW63 | 64 字 | 二期 | 二期 | 16 位数据字（算术/比较用，v1.0 预留） |

表 2-1 系统位 S

| 位 | 含义 |
|---|---|
| S0 | 报警状态（state == ALARM） |
| S1 | 预警状态（state == WARNING） |
| S2 | 扫描心跳（固件每帧翻转） |
| S3 | DO_EN 使能回读（1 = 允许输出） |
| S4 | 急停动作（1 = 急停中，输出已强制断开） |
| S5 | 报警已确认（ACK 态） |
| S6..S7 | 预留 |

### 2.3 指令编码

每条指令 32 位小端，固定长度。高 8 位为操作码，低 16 位为位地址或预设值，中间 8 位为定时器/计数器序号。

表 2-2 位地址编码（16 位操作数 `a`）

| 区 | 编码 | 可作写目标 |
|---|---|---|
| Xn | 0x0000 + n（n = 0..15） | 否 |
| Yn | 0x0100 + n（n = 0..15） | 仅 Y3（OUT/SET/RST） |
| Mn | 0x0200 + n（n = 0..63） | 是 |
| Sn | 0x0300 + n（n = 0..7） | 否 |
| Tn | 0x0400 + n（n = 0..7） | 否（TON 指令内部置 done） |
| Cn | 0x0500 + n（n = 0..7） | 否（CTU 指令内部置 done） |

写目标校验：OUT/SET/RST 的操作数 `a` 只允许 `M0..M63` 或 `Y3`（0x0103）；出现 Y0..Y2、X、S 或越界编号一律拒绝装载（DL_ERR=5）。

位地址可达性（主机实现口径，2026-12-27）：LD/LDN/AND/ANDN/OR/ORN 要求 [23:16]=0 且 a 落在可读区（X0..15、Y0..15、M0..63、S0..7、T0..7、C0..7）；OUT/SET/RST 要求 [23:16]=0 且 a = M0..63 或 Y3；TON/CTU 取 [23:16]=n∈0..7、[15:0]=K（0..65535 均合法）；RST_T/RST_C 要求 [23:16]=n∈0..7 且 a=0；NOP 整字必须为 0，END 必须为 0x7F000000 且只允许最后一条。不满足者一律 DL_ERR=5。

表 2-3 指令表（v1.0 最小集）

| OP | 助记符 | 操作数 | 语义 |
|---|---|---|---|
| 0x01 | LD a | 位地址 | acc ← 位(a) |
| 0x02 | LDN a | 位地址 | acc ← ¬位(a) |
| 0x03 | AND a | 位地址 | acc ← acc ∧ 位(a) |
| 0x04 | ANDN a | 位地址 | acc ← acc ∧ ¬位(a) |
| 0x05 | OR a | 位地址 | acc ← acc ∨ 位(a) |
| 0x06 | ORN a | 位地址 | acc ← acc ∨ ¬位(a) |
| 0x07 | OUT a | 仅 Y3 或 M | 位(a) ← acc |
| 0x08 | SET a | 仅 Y3 或 M | 若 acc 则 位(a) ← 1 |
| 0x09 | RST a | 仅 Y3 或 M | 若 acc 则 位(a) ← 0 |
| 0x20 | TON Tn, K | [23:16]=n，[15:0]=K | acc=1：elapsed< K 则 ++，到 K 置 done；acc=0：清 0。done 读作触点 Tn |
| 0x21 | CTU Cn, K | [23:16]=n，[15:0]=K | acc 上升沿计数++（饱和到 65535），count≥K 置 done；触点 Cn |
| 0x22 | RST_T Tn | [23:16]=n | 若 acc 则 定时器清零 |
| 0x23 | RST_C Cn | [23:16]=n | 若 acc 则 计数器清零 |
| 0x00 | NOP | — | 空操作 |
| 0x7F | END | — | 本帧结束；必须是最后一条 |

v1.0 不含：跳转、循环、间接寻址、浮点、乘法除法、字比较（VW 区与 CMP/MOV/ADD/SUB 放 v1.1，等 v1.0 上板后再议）。

### 2.4 示例附加程序（演示用，不是出厂默认）

```
        LD   S1          ; 预警状态（基础联锁仍会在 DO2 输出预警）
        AND  S3          ; 且 DO_EN 允许输出
        ANDN S4          ; 且无急停
        OUT  Y3          ; → DO4：附加输出，例如外部声光/中间继电器
        ; M0 为内部继电器，可在 HMI 或 Modbus 28..31 查看
        LD   X0          ; DI1
        OUT  M0
        END
```

附加逻辑不替代基础联锁：上面的程序即使不在，DO1–DO3 的行为也不变；没有镜像时 DO4 恒断开。

### 2.5 执行预算（待实测）

- 静态上限 `PHM_PLC_MAX_INST = 1024` 条（4 KB 代码）。
- 目标：1024 条满载单帧 ≤ 1.2 ms（《规范》表 3-2 给"指令执行（梯形图/逻辑）"的预算就是 1.2 ms），设计期望 < 0.3 ms，上板实测后冻结上限。
- 解释器每帧不做内存越界检查：所有操作数在装入时已静态校验；越界即拒装，因此运行时无分支可越界。
- **2026-12-27 主机实测**（clang -O2，Windows PC，非目标板）：1024 条 NOP+END、10 万次循环，平均 **0.6 µs/帧（0.62–0.67）**；上板后需复测再冻结上限。

---

## 3. PHM-PRG 镜像格式

### 3.1 头（32 B，小端）

| 偏移 | 长度 | 字段 | 说明 |
|---|---|---|---|
| 0 | 4 | magic | 字符 `P H M P`（存储为 0x504D4850） |
| 4 | 2 | fmt_ver | 0x0100 = v1.0；不等于则拒 |
| 6 | 2 | flags | bit0 = 仅允许 STOP 下载（一期置 1）；其余必须 0 |
| 8 | 4 | code_len | 指令条数，1..1024 |
| 12 | 4 | code_crc | 指令区 CRC32（仅 code） |
| 16 | 4 | build_id | 每次构建唯一（上位机生成，单调递增或时间戳） |
| 20 | 4 | prog_ver | 用户可见版本号（如 20261227-01） |
| 24 | 4 | reserved | 必须 0 |
| 28 | 4 | hdr_crc | 前 28 字节的 CRC32 |

其后紧跟 `code_len × 4` 字节的指令。镜像总长 = 32 + 4×code_len ≤ 4128 B。

CRC32：IEEE 802.3（反射多项式 0xEDB88320，初值 0xFFFFFFFF，末异或 0xFFFFFFFF），与 `zlib.crc32` 一致。

### 3.2 装入时的静态校验（全部通过才可提交）

1. 镜像长度 = 32 + 4×code_len，且 code_len ∈ [1,1024]；
2. hdr_crc、code_crc 各自吻合（读回后重算）；
3. 最后一条必须是 END，且 END 只允许出现在末尾；
4. 每条 opcode 在表 2-3 内；位操作数的区码合法，写目标只能是 M0..M63 或 Y3（写 Y0..Y2、X、S 一律拒绝）；
5. flags 未定义位为 0；fmt_ver 为已知版本；
6. 整帧 CRC32 与下载 BEGIN 时主机给的镜像 CRC 一致。

主机实现（`phm_prog_validate`）的检查顺序与返回码：头格式（magic / fmt_ver=0x0100 / flags 未定义位 / reserved=0 / code_len∈1..1024）→ DL_ERR=4；长度 ≠ 32+4×code_len → 7；hdr_crc、code_crc 不符 → 6；静态校验（§2.3 全量）→ 5；全过 → 0。flags 的 bit0 不强制为 1，0 或 1 皆可（下载状态机在 D4 再按一期 STOP-only 约定使用）。

---

## 4. Flash 存储布局与切换

### 4.1 新分配（拟写入设备树 fixed-partitions，避开现有区）

| 区 | 偏移 | 大小 | 用途 |
|---|---|---|---|
| 程序槽 A | 0x180000 | 8 KB（2 扇区） | 镜像 A：头 + 代码，余补 0xFF |
| 程序槽 B | 0x182000 | 8 KB（2 扇区） | 镜像 B |
| 目录区 A | 0x184000 | 4 KB | 目录记录，追加写 |
| 目录区 B | 0x185000 | 4 KB | 目录记录，另一份（交替擦写） |

不动：日志（0x1F0000 起 56 KB）、参数（0x1FE000 起 8 KB）。固件和 Core 1 在 0x100000 以前，不冲突。

### 4.2 目录记录（32 B，追加写，回绕擦除；做法同参数 A/B 页）

| 偏移 | 字段 | 说明 |
|---|---|---|
| 0 | magic | `PHDI` |
| 4 | seq | 16 位记录序号，每次提交 +1 |
| 6 | active | 生效槽：0=A，1=B，0xFF=无附加程序 |
| 7 | last_good | 上一个已知可用的槽 |
| 8 | build_id | 与槽头一致 |
| 12 | code_crc | 与槽头一致 |
| 16 | prog_ver | 与槽头一致 |
| 20 | rsv[8] | 0 |
| 28 | crc | 前 28 字节 CRC32 |

上电：取目录两区中 crc 合法、seq 最大的一条 → 校验 active 槽的头和 code_crc → 通过则该槽为活动程序；不通过试 last_good；再不过 → 无附加程序（基础联锁本来就在固件里，永远运行；DO4 恒断）。每次回退记一条事件日志。

### 4.3 写入顺序（提交点只有一个：目录记录）

```
BEGIN  : 擦除非活动槽的 2 个扇区（2 × 26 ms）；状态 RECEIVING
CHUNK  : 收满 256 B 累积页 → flash_range_program 一页（共至多 16 页）
         头 32 B 在镜像前 8 个字里，随第 0 页一起写入
VERIFY : 回读整个槽，重算 hdr_crc、code_crc、整帧 CRC → 状态 READY
COMMIT : 追加一条目录记录 {active = 新槽, last_good = 旧槽}  ← 唯一的提交点
         RAM 中的 active 指针立即切到新槽（COMMIT 只在 STOP 状态受理）；VM 状态清零
任一步失败/掉电：目录没有指向新槽 → 上电仍走旧槽
```

### 4.4 回滚

- 一期手动：`CMD=ROLLBACK` → 追加目录记录 `active = last_good`。
- 二期自动：新程序在 RUN 下切换后连续 N 帧越预算 / 非法执行 → 固件置故障、输出安全态、自动回滚并记事件。

---

## 5. 通信协议

### 5.1 承载（一期仅 USB CDC）

- 上位机（`plc_dl.py`）打开 USB CDC 虚拟串口，以 115200 8N1 发送标准 Modbus RTU ADU（地址 + 功能码 + 数据 + CRC16），不另造串行协议。**RS485 不在本期范围**，同一张寄存器表留给后续。
- CDC 是 USB 包流，没有 RTU 的 3.5 字符静默，按帧长度成帧：FC 0x03/0x06 请求固定 8 字节；FC 0x10 请求 = 9 + byte count 字节。收到完整帧且 CRC16 正确才交 `phm_app_on_modbus()`；分包到达要累积，CRC 错的帧丢弃。
- CDC 现有文本日志与二进制编程口不能混发：一期约定进入编程使用时 CDC 只走二进制帧，诊断日志关闭或改由其它口/调试器输出（平台层加编译开关或首个探测帧切换，在 D0 时定）。
- CDC 上不校验从站地址（单主机直连），ADU 中的从站地址填 1。

### 5.2 普通寄存器表扩展（21..31，保持 `PHM_MB_REG_COUNT = 32`）

| 地址 | 名称 | 读写 | 说明 |
|---|---|---|---|
| 21 | `PHM_REG_PLC_MODE` | R/W | 0 = STOP（附加逻辑停，基础联锁照常），1 = RUN（附加逻辑运行）。写即生效；读返回实际状态 |
| 22 | `PHM_REG_PROG_SLOT` | R | 活动槽：0=A，1=B，0xFFFF=无附加程序 |
| 23/24 | `PHM_REG_PROG_BUILD_LO/HI` | R | 活动程序 build_id（低/高 16 位） |
| 25 | `PHM_REG_PROG_INST` | R | 活动程序指令条数 |
| 26 | `PHM_REG_DL_STATE` | R | 下载状态机（见 5.5） |
| 27 | `PHM_REG_DL_ERR` | R | 最近一次错误码（见 5.6） |
| 28 | `PHM_REG_VM_M0` | R | VM 内部位 M0..M15 |
| 29 | `PHM_REG_VM_M1` | R | M16..M31 |
| 30 | `PHM_REG_VM_M2` | R | M32..M47 |
| 31 | `PHM_REG_VM_M3` | R | M48..M63 |

### 5.3 下载窗口（起始 `PHM_DL_BASE = 0x0100`，只支持 FC 0x03 读 / FC 0x10 写）

| 地址 | 名称 | 读写 | 说明 |
|---|---|---|---|
| 0x0100 | `DL_SESSION` | W/R | 主机给的 16 位会话号；每次请求必须一致 |
| 0x0101 | `DL_CMD` | W | 1 BEGIN，2 ABORT，3 COMMIT，4 ROLLBACK，5 CLEAR_ERR |
| 0x0102 | `DL_STATE` | R | 见 5.5 |
| 0x0103 | `DL_ERR` | R | 最近错误码 |
| 0x0104 | `DL_TOTAL_WORDS` | W(BEGIN) | 镜像总字数（含 32 B 头）：8 + 2×code_len |
| 0x0105/06 | `DL_IMG_CRC_LO/HI` | W(BEGIN) | 整帧 CRC32（头+代码） |
| 0x0107 | `DL_FLAGS` | W(BEGIN) | bit0 = 请求 RUN 中下载（二期；一期必须 0） |
| 0x0108 | `DL_SEQ` | W(CHUNK) | 块号，0 起严格 +1 |
| 0x0109 | `DL_OFFSET` | W(CHUNK) | 本块首字在镜像内的字偏移，必须等于已收字数 |
| 0x010A | `DL_LEN` | W(CHUNK) | 本块字数 1..32 |
| 0x010B..0x012A | `DL_DATA[32]` | W(CHUNK) | 块数据，每字小端 16 位 |
| 0x012B | `DL_ACK_SEQ` | R | 已接受的最大块号；无则 0xFFFF |
| 0x012C/2D | `DL_RCVD_WORDS_LO/HI` | R | 已收字数 |
| 0x012E | `DL_ACTIVE_SLOT` | R | 同寄存器 22 |
| 0x012F | `DL_LAST_GOOD` | R | 上一次可用槽 |
| 0x0130/31 | `DL_BUILD_LO/HI` | R | 活动 build_id |
| 0x0132 | `DL_INST` | R | 活动程序指令条数 |
| 0x0133..0x013F | 保留 | — | — |

**单次数据块的一帧**：从 0x0108 开始连续写 `3 + n` 个字：[SEQ, OFFSET, LEN, DATA0..DATAn-1]。
n 最大 32 → 一帧 35 个寄存器、70 字节数据区；RTU 请求 79 B，应答 8 B。

### 5.4 一次下载的完整时序（上位机）

| 步 | 主机动作 | 设备 | 状态迁移 |
|---|---|---|---|
| 0 | 读 21，若为 RUN 写 0 | 附加逻辑停止、DO4 断开；基础联锁 DO1–DO3 照常；写 `DL_ERR=0` | RUN→STOP |
| 1 | FC 0x10 写 0x0100..0x0107：SESSION、CMD=1、TOTAL_WORDS、CRC、FLAGS | 校验格式/大小/CRC 字段合理性；擦除非活动槽 | IDLE→RECEIVING |
| 2 | 对 seq=0..N−1 逐块 FC 0x10 写 0x0108 起 3+n 字 | 校验 seq/offset/len → 落 Flash，回显应答 | RECEIVING |
| 3 | 读 26/27（或 0x012B..）确认收齐 | 全部字数到齐 → 回读校验 | RECEIVING→READY / ERROR |
| 4 | FC 0x10 写 0x0100..0x0101：[SESSION, CMD=3] | 再验一遍 → 追加目录记录 → 切 RAM 指针 → 重置 VM | READY→IDLE（active 新槽） |
| 5 | 读 22..25 核对 active/build/inst | — | — |
| 6 | 写 21=1 启动附加逻辑 | 下一帧开始执行新程序（VM 状态清零后） | STOP→RUN |

失败与中止：写 CMD=2（ABORT）或距上一块超过 20 s → 状态回 IDLE，`DL_ERR` 置码（非活动槽已擦，不影响旧程序）。`CLEAR_ERR` 清最近错误。

### 5.5 下载状态机（设备侧）

`0 IDLE` · `1 RECEIVING` · `2 VERIFY` · `3 READY` · `4 COMMITTING` · `5 ERROR` · `6 ROLLING_BACK`

允许的迁移：IDLE —BEGIN→ RECEIVING —末块→ VERIFY —通过→ READY —COMMIT→ COMMITTING —成功→ IDLE；READY —COMMIT 失败→ ERROR；任态 —ABORT/超时→ IDLE；ERROR —CLEAR_ERR→ IDLE；IDLE —ROLLBACK→ ROLLING_BACK → IDLE。

### 5.6 错误码 `DL_ERR`

| 码 | 含义 |
|---|---|
| 0 | 无错 |
| 1 | 状态不允许（非预期状态下的 CMD） |
| 2 | 会话号不符 |
| 3 | 块序/偏移/长度不符（含重复块、跳块） |
| 4 | 镜像格式错（magic、fmt_ver、code_len、flags） |
| 5 | 静态校验错（opcode、操作数、END 位置） |
| 6 | CRC 错（头 / 代码 / 整帧） |
| 7 | 字数不足或超出 |
| 8 | Flash 操作失败（停核超时、擦写失败） |
| 9 | RUN 中不允许（一期） |
| 10 | 超时 / 主动 ABORT |
| 11 | 无 last_good 可回滚 |

### 5.7 时间估算（4 KB 代码镜像，115200 8N1）

- 镜像 4128 B = 2064 字 → 65 块（64×32 字 + 1×16 字）。
- 每块 79 B 请求 + 8 B 应答 = 87 B ≈ 7.55 ms → 65 块 ≈ 0.49 s；加主站块间隔按 5 ms 计 +0.33 s。
- BEGIN 内擦 2 扇区 ≈ 52 ms；16 页编程 ≈ 10 ms；目录记录 1 页 ≈ 0.6 ms。
- 合计约 **0.9–1.2 s**；验收线：≤ 2 s。

### 5.8 上位机工具（`04_工具脚本/plc_dl.py`，拟）

- **已实现**（2026-12-27）：`asm`（IL 文本→指令与静态校验）· `pack`（code→PHM-PRG，填头/CRC）· `validate`（镜像校验）· `disasm`（反汇编）。`asm source [-o OUT.code.bin] [--image FILE] [--build-id N] [--prog-ver N] [--flags N]`；`pack code [-o OUT.prg]`；`validate image`；`disasm file`。
- 示例：`python 04_工具脚本/plc_dl.py asm 04_工具脚本/plc_demo.il --image 04_工具脚本/demo.prg --build-id 1234 --prog-ver 2`；单测：`python 04_工具脚本/verify/test_plc_dl.py`。
- **未实现（D4）**：`download`（会话，串口或 CDC）· `status` · `rollback`。

---

## 6. 运行状态、安全与回滚

| 规则 | 内容 |
|---|---|
| RUN → STOP | 写寄存器 21=0：附加逻辑不执行，VM 的 Y3 视为 0 → DO4 断开；**DO1–DO3 仍由基础联锁原样驱动**（报警、预警、心跳照常，急停/DO_EN 仍可强制清零）；采样、FFT、判据、记录、报警状态机不受影响 |
| STOP → RUN | 写 21=1：VM 状态（M、T、C、acc）清零后开始执行活动程序；附加逻辑从第一帧起按 Y3 输出 |
| 输出合成 | 基础：`base = phm_plc_scan(...)`（原样，占 bit0..2，bit3 恒 0）；附加：`vm_bit3 = (MODE==RUN) ? (vm_y & 0x0008) : 0`；`do_image = base \| vm_bit3`。基础位永不被附加逻辑清除或改写 |
| 安全门 | 合成后再 `do_image &= (do_en && !estop) ? 0xFFFF : 0`。急停/DO_EN 永远最后一级，任何下载的程序都不能越过；心跳 bit2 仍由基础联锁在安全门内产生 |
| 越界与非法指令 | 装入时静态校验全拒（含写 Y0..Y2）；运行期 FAULT 仅覆盖非法 opcode（操作数合法性由装载时静态校验保证）；若运行中仍出现（ROM 损坏），执行器置 FAULT：附加输出 0、记事件、回退 last_good，不原地重试。基础联锁不受影响 |
| 看门狗 | VM 一定有界（≤1024 条、无跳转）；每帧执行完照旧喂看门狗；超预算记 `last_scan_us` |
| 掉电 | 提交前后各有一致性保证：未写目录 → 旧附加程序；写完目录 → 新附加程序（已 CRC 校验）。不存在半有效生效程序 |
| 无程序 / 内置缺省 | 程序槽和目录全空（或全坏）时不加载任何镜像，附加逻辑不执行（DO4 恒断），基础联锁 `phm_plc_scan` 永远运行，不可被擦除或改写 |

---

## 7. 代码结构（拟新增 / 修改）

**2026-12-27 进度**：下表前两行（`phm_plc_vm.h/.c`、`phm_prog_img.h/.c`）与 `test_prog.c`、`plc_dl.py`（asm/pack/validate/disasm）已实现；其余各行未动。

| 文件 | 职责 | 依赖 |
|---|---|---|
| `03_固件/公共/include/phm_plc_vm.h` `.c` | 解释器：`phm_vm_init/reset/load/scan`；只认 PHM-PRG 指针与长度 | 无平台依赖，主机可测 |
| `phm_prog_img.h` | 镜像/目录结构体、CRC32、静态校验纯函数 | 无平台依赖 |
| `phm_prog_store.h` `.c` | A/B 槽与目录的状态机：选取、提交、回滚（端口注入 read/erase/program 便于主机测试） | 公共层 |
| `phm_prog_dl.h` `.c` | 下载状态机：BEGIN/CHUNK/COMMIT/ABORT、超时、CRC 累积 | 公共层 |
| `phm_modbus.c/h` | 地址译码扩展：0x03/0x10 落到 0x0100 窗口；21..31：模式、程序状态、DL 状态、VM 的 M 四字 | 改 |
| `phm_app.c/h` | **保留 `phm_plc_scan` 为基础联锁**；MODE=STOP/RUN 只控制 VM；合成 `base \| Y3(附加)`；安全门； expose S 位与 VM 的 M 字 | 改 |
| `target/nested/core0_zephyr/rpi_pico2…overlay` | 新增固定分区节点 prog_slot_a/b、prog_dir_a/b | 改 |
| `target/nested/core0_zephyr/src/phm_prog_flash.c` | 平台端口：调 `flash_range_erase/program`、`flash_busy_begin/end`（现有 static 函数需导出或移到公用 flash_gate 模块） | 新增 |
| `03_固件/公共/test/test_prog.c`（或并入 test_main） | VM、镜像、校验、状态机单测 | 新增 |
| `04_工具脚本/plc_dl.py` | IL 汇编 + 打包 + 下载/查询/回滚 | 新增 |

RAM 预算：VM 状态 < 512 B（M 8 B + T 8×4 + C 8×4 + acc/halt 等）；镜像校验缓冲 256 B；Modbus 窗口 64 字（128 B）；合计 < 1.5 KB，静态分配，不占堆。

---

## 8. 实施计划与验收

| 阶段 | 内容 | 估计 | 通过判据（门） |
|---|---|---|---|
| D0 | 按 2026-12-27 决策冻结本文（STOP 下载 / CDC / 附加逻辑；指令集 15 条沿用） | 0.5 天 | 决策记录在案；未定项清空 |
| D1 | `phm_plc_vm` 解释器 + 主机单测 | 1.5 天 | 表 9-1 全部通过；1024 条满载耗时出数 |
| D2 | 镜像格式 + 静态校验 + `plc_dl.py asm/pack` | 1 天 | 汇编→打包→反汇编往返一致；CRC 与 Python zlib 一致；坏镜像全被拒 |
| D3 | 程序槽/目录/上电选择 + 平台 Flash 端口 | 1 天 | A/B 写读回一致；模拟断电在提交前/后结果正确 |
| D4 | Modbus 窗口 + 下载状态机 + `plc_dl.py download/status` | 1 天 | 115200 下载 4 KB ≤ 2 s；错误注入用例全过 |
| D5 | 集成：STOP/RUN（只控附加逻辑）、基础联锁不变性、安全门、事件日志 | 0.5 天 | 任意可下载程序都不能改变 DO1–DO3；STOP 下 DO4 恒断、采样报警不停 |
| D6 | 上板验证（仅 USB CDC） | 1 天 | 表 9-2 全部过、表 9-1 的 V10 在板上复验；记录下载耗时、抖动、Flash 停核时间 |
| D7 | README / 接口定义 / 论文材料回写 | 0.5 天 | 文档一致；审阅者可按文档复现 |
| 合计 | 核心 4–5 天，含验证与文档 6–7 天 | | |

**进度（2026-12-27 晚）**：D1、D2 已完成并通过主机验证（§11）；D3–D7 未开始。

D1 的"满载 ≤ 1.2 ms"来自《规范》表 3-2 的指令执行预算；实测后若远低于，可与导师确认是否提高指令上限。
D3 的"模拟断电"用主机单测的存储端口桩（在写第 k 页后截断重开）完成；真板断电阻断试验放 D6（可选）。

一期明确不做：RUN 中热切换（DL_FLAGS bit0）、RS485 编程口、VW 字运算与比较、梯形图图形编辑、在线反读回上载、口令/权限。

---

## 9. 验证用例

### 9.1 VM 与镜像（主机单测，无板）

| 编号 | 用例 | 期望 |
|---|---|---|
| V1 | LD/AND/OR/ANDN/ORN 组合写 M、OUT Y3 | 与真值表一致 |
| V2 | SET/RST 对 M、Y3 | 保持到被 RST 或 STOP→RUN |
| V3 | TON K=100：acc 持续 100 帧 | 第 99 帧 done=0，第 100 帧 done=1；中途 acc=0 归零 |
| V4 | CTU 上升沿计数 | 只在 0→1 计数；到 K 置 done；RST_C 后归零 |
| V5 | 1024 条满载 | 不超 1.2 ms；结果正确 |
| V6 | 缺 END / END 不在末尾 / 未知 opcode / 写 X、S、Y0..Y2 | 静态校验拒绝，加载返回错码 |
| V10 | 基础联锁不变性（附加程序反复写 Y3、M，遍历任意合法程序） | 基础 DO1–DO3 的每一位与无程序时逐帧一致；DO4 只随 Y3 变 |
| V7 | 头或代码改 1 bit | 对应 CRC 失败，拒装 |
| V8 | 截断镜像（少一字）/超长（> 1024 条） | 拒 |
| V9 | fmt_ver 未知 / flags 非法位 | 拒 |

### 9.2 下载、存储与安全（状态机桩 + 上板）

| 编号 | 用例 | 期望 |
|---|---|---|
| D1 | 正常会话：BEGIN→65 块→COMMIT→RUN | active 新槽，build/inst/CRC 对，DO4 随新程序 Y3 正确动作 |
| D2 | 重复块、跳块、偏移不符、长度不符 | DL_ERR=3，已收字不变，可重发正确块继续 |
| D3 | 会话号错 | 忽略并 DL_ERR=2 |
| D4 | 20 s 无块 | 状态回 IDLE，旧程序不受影响 |
| D5 | ABORT 后重来 | 可重新 BEGIN |
| D6 | 坏 CRC 整帧 / 静态校验错 | COMMIT 拒，目录不变，上电仍旧程序 |
| D7 | 模拟掉电：第 3 页后、VERIFY 后 COMMIT 前 | 重开只看到旧 active |
| D8 | COMMIT 后断电重启 | 新程序生效，目录 seq 最大者选中 |
| D9 | 擦坏活动槽头（或校验失败） | 上电回退 last_good；无 last_good 则无附加程序（基础联锁照常） |
| D10 | RUN 中 BEGIN | 回 DL_ERR=9，状态不变 |
| D11 | COMMIT 后保持 STOP | DO4 恒断；基础联锁 DO1–DO3 照常动作；直到 MODE=RUN 才执行附加程序 |
| D12 | 急停有效 / DO_EN=0 时执行任意合法附加程序 | 硬件输出全为 0；S4=1 可读 |
| D13 | 下载期间照常报警采样 | 报警状态机与记录不受下载影响；记录可在下载后查到 |
| D14 | 下载期间测 Core 0 扫描抖动 | 记录 STOP 状态下的最大 `last_scan_us`，如 >10 ms 如实写入说明书 |
| D15 | 连续 20 次下载 | 目录追加正常；扇区回绕擦除后仍能启动最新 active |
| D16 | 基础联锁不变性（上板复验 V10） | 报警 / 预警 / 急停 / DO_EN=0 四种工况下，DO1–DO3 与无程序时逐帧一致 |
| D17 | CDC 成帧：分包到达、粘包、CRC 错 | 按长度成帧并累积；坏帧丢弃且不进状态机；后续好帧正常 |

---

## 10. 风险与待定

| 风险 | 影响 | 处置 |
|---|---|---|
| 停 Core 1 擦写使 HMI 任务暂停 26 ms/扇区，共 2 扇区 + 16 页 | 下载期间 HMI 刷新/Modbus 应答会卡顿 | 一期在 STOP 下下载，接受并记录；UI 显示"下载中"；主站超时 ≥ 500 ms；二期若做 RUN 中下载再评估预擦槽 |
| Flash 空间冲突 | 现有日志/参数分区被覆盖 | 新分区写进设备树固定分区表，互不越界；上板先核对分区偏移 |
| 新 VM 引入额外代码量 | Core 0 镜像涨（当前 46 KB），仍在 16 MB 内 | 无影响；SRAM 仅增 < 1.5 KB，需与 LVGL 静态预算核对 |
| 指令集被嫌小 | 答辩展示有限 | v1.0 先落 15 条位/定时/计数指令，能做启保停、延时、计数演示；字运算留 v1.1 |
| "在线下载"被理解为 RUN 中热切换 | 答辩预期落差 | 本文明确：一期 = 在线连接（STOP）下载；RUN 中热切换列二期，不承诺 |
| 附加逻辑只有 DO4 一路物理输出 | 答辩演示"可编程"时观感有限 | 用 M0..M63（Modbus 28..31 可读）、TON/CTU、S 系统位和 DO4 示波器波形展示；答辩时明确它是"基础联锁之上的附加逻辑"，不替代基础联锁 |
| CDC 文本日志与二进制编程口冲突 | 编程时日志字节混入破坏帧 | 一期约定进入编程使用时 CDC 只走二进制帧（日志关闭或改口）；平台层成帧器对非帧字节直接丢弃 |

**已拍板（2026-12-27，用户）：**

1. 一期按 **STOP 下载**（下载前后各写一次运行模式寄存器）；RUN 中热切换不做。
2. 编程口首期只用 **USB CDC**；RS485 不在本期。
3. 用户程序为**附加逻辑**：不改写基础联锁与 DO1–DO3，只驱动 DO4 与内部 M/T/C。
4. 该计划**只作设计稿**：不改代码、不并入《范围冻结与交付边界》、不更新其"下一阶段"。（**2026-12-27 晚已变更**：用户指示先做主机侧，D1–D2 已实现，见 §11；第 4 条不再适用。）

**遗留未答**：指令集按 §2.3 的 15 条（位逻辑 + TON + CTU）沿用；字运算仍留 v1.1。如无异议，D0 时一并冻结。


---

## 11. 主机侧实现记录（2026-12-27 晚）

用户指示「你搞主机侧能动的」后，按 §8 完成 D1–D2（D3–D7 未动，上板相关仍为设计）。基线 `38e039e`，实现文件在 `03_固件/公共/include|src|test` 与 `04_工具脚本`。

### 11.1 新增与修改的文件

| 文件 | 内容 |
|---|---|
| `03_固件/公共/include/phm_prog_img.h` · `src/phm_prog_img.c` | PHM-PRG 头/目录编解码、CRC32、`phm_prog_header_encode/decode`、`phm_prog_header_crc`、`phm_prog_check_code`、`phm_prog_validate`；返回码 `PHM_PROG_OK=0 / ERR_FORMAT=4 / ERR_STATIC=5 / ERR_CRC=6 / ERR_LENGTH=7` |
| `03_固件/公共/include/phm_plc_vm.h` · `src/phm_plc_vm.c` | `phm_vm_t`（code/code_len/loaded/fault/acc/x_image/y_base/s_image/y_image/m/t[8]/c[8]）、`phm_vm_init/reset/load/scan`；数组 [8] 定时器与计数器 |
| `03_固件/公共/test/test_prog.c` | 148 项检查：CRC 已知值、头/目录编解码、各错误码、静态校验逐项、逻辑/置位复位/跨帧 acc、TON/CTU 边界（含 CTU 饱和 65535、RST_T/RST_C 的 acc 门控）、装载失败不改状态、运行期非法指令 fault 且 Y3=0、1024 条满载、目录损坏与字段约束 |
| `03_固件/公共/build_test.ps1` | 增加第三套 `phm_test_prog`（clang 构建并运行） |
| `.github/workflows/ci.yml` | Ubuntu 任务新增 `phm_test_prog_san`（`-fsanitize=address,undefined -fno-omit-frame-pointer`） |
| `04_工具脚本/plc_dl.py` | IL 汇编器、字节码打包、镜像校验、反汇编（标准库，CLI 子命令 asm/pack/validate/disasm） |
| `04_工具脚本/plc_demo.il` | 13 条示例程序（基础联锁附加逻辑演示） |
| `04_工具脚本/verify/test_plc_dl.py` | 12 个 unittest 用例（CRC、头字段、全 op 编码、非法汇编、CLI 往返、坏镜像） |

### 11.2 验证结果（本机 2026-12-27）

- `03_固件/公共/build_test.ps1`：`phm_test` 256 项 0 失败；`phm_test_app` 全部通过；`phm_test_prog` 148 项 0 失败；`ALL TESTS PASSED`。
- VM 满载：1024 条 NOP+END 在主机（clang -O2）平均 0.67 µs/帧（10 万次循环）。
- `test_plc_dl.py`：12 用例 OK。
- Windows 无 gcc，CI Ubuntu 的 sanitizer 任务与本机 clang sanitizer 结果一致；见提交后的 Actions。
- 跨语言交叉校验（C `phm_prog_validate` ↔ Python `validate_image`）：Python 生成的 84 B 示例镜像 C 判 0；改 1 字节判 6；截 1 字节判 7。
- **ASan 发现并修正的测试缺陷**：首版 `test_prog.c` 的「1025 条」负例把 4132 B 镜像写进 4128 B 的 `img[]`（global-buffer-overflow，仅测试代码越界，产品代码无此问题）。已为负例单独开 `img_over[PHM_PROG_MAX_IMAGE + 4]` 并补长度断言；本机用 clang 21 `-fsanitize=address,undefined` 链接其动态运行库复跑，148 项 0 失败。

### 11.3 尚未做（D3–D7）

程序槽/目录 Flash 存储与上电选择（`phm_prog_store`）、下载状态机与 Modbus 0x0100 窗口（`phm_prog_dl`、`phm_modbus`/`phm_app` 集成）、CDC 成帧、上板、文档其余章节与 README 同步（README 已同步测试数）。

### 11.4 第四轮审查（issue #4，P1–P8）处理记录（2026-12-27 晚）

审查范围 `1aef949..1bc05eb`，8 项均为低/建议级；架构一致性核查通过。处理如下：

| 项 | 处理 |
|---|---|
| P1 §6 FAULT 口径 | 表「越界与非法指令」行补明「运行期 FAULT 仅覆盖非法 opcode（操作数合法性由装载时静态校验保证）」，与 §2.5 一致；代码不改 |
| P2 RST_T/RST_C 语义 | 表 2-3 两行改为「若 acc 则 定时器清零 / 计数器清零」，与实现 `acc != 0` 门控一致 |
| P3 test_prog 编号 | `test_prog.c` 头注释改用实现侧自编号 S1–S10，并注明与方案 §9.1 验收编号 V1–V10 为两套编号、不逐一对应 |
| P4 测试覆盖 | 新增 CTU 计到 65535 饱和且不回转（2 条断言）、RST_C/RST_T 在 acc=0 时不清零（各 1 条）→ `phm_test_prog` 140→148 项 |
| P5 disasm 总长 | `plc_dl.py` disasm 分支改传完整文件给 `print_header`，「总长」显示真实字节数；`test_plc_dl.py` 断言真实长度 |
| P6 非法 flags 不落盘 | `asm` 先组装并校验镜像（flags 非法即返回，不写 code/image）、`pack` 先校验后写盘；`test_plc_dl.py` 增加 `--flags 2` 无残留文件的断言 |
| P7 目录字段约束 | `phm_prog_dir_decode` 增加 rsv 全 0、active/last_good ∈ {0,1,0xFF} 的校验（头文件注释同步）；`test_dir_record` 增 4 条断言（rsv 非 0、active=2、last_good=0xFE 拒；last_good=0xFF 可回环） |
| P8 y_image 类型 | `phm_vm_t.y_image` 由 `uint32_t` 改为 `uint16_t`，与 `phm_vm_scan` 返回及 bit0..3 语义一致 |

验证（本机 2026-12-27 晚）：`03_固件/公共/build_test.ps1` → 256 / 全部通过 / 148 项 0 失败，ALL TESTS PASSED；`03_固件/平台层/build_test.ps1` → RUNNER TEST PASSED；`test_plc_dl.py` 12 用例 OK；clang 21 `-fsanitize=address,undefined` 复跑 `phm_test_prog` 148 项 0 失败。
