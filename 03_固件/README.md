# PHM-32A 固件

面向 RP2350B 的监测预警终端固件。当前阶段交付的是**与内核无关的公共层**：算法、判据、记录、协议全部可编译、可测试，且已在 PC 上跑通 256 项单元检查与一套业务闭环集成测试。

内核路线（FreeRTOS SMP / Zephyr）仍待指导教师定夺，因此本层刻意不依赖任何 RTOS API——换内核只重写 `platform/`，业务代码一行不动。

## 目录

```
03_固件/
├─ 公共/                 内核无关，PC 上可编译可测
│  ├─ include/           模块接口
│  ├─ src/               模块实现
│  ├─ test/              单元测试与集成测试
│  └─ build_test.ps1     PC 侧构建（clang）
├─ core0_zephyr/         预留：若走 Zephyr 路线，实时域工程
├─ core1_freertos/       预留：若走 C′ 路线，交互域工程
└─ README.md
```

## 已实现模块

| 模块 | 文件 | 职责 | 关键设计 |
|---|---|---|---|
| 环形缓冲 | `phm_ring.c` | 采集→处理的字节流 | 单生产单消费免锁；空间不足整段拒绝，绝不写半帧 |
| 特征提取 | `phm_dsp.c` | 512 点 Hann 窗 + 基 2 FFT | 时域算 RMS/峰值/峭度，频域按 ISO 20816-3 换算速度有效值 |
| 报警状态机 | `phm_alarm.c` | 三层判据 + 状态迁移 | 连续 3 帧防抖、0.9 回差（每通道独立判回差）、进入与退出对称去抖、确认后锁存；含温度趋势最小二乘 |
| 历史记录 | `phm_record.c` | 48 字节定长记录 + 扇区环形 | 显式小端打包、逐条校验、写满即轮转擦除 |
| Modbus 从站 | `phm_modbus.c` | 0x03/0x06/0x10 | CRC16 自检，异常码 01/02/03 按规范返回 |
| 软 PLC | `phm_plc.c` | 过程映像 + 联锁 | 急停或输出未使能时输出全断；心跳位供示波器测抖动 |
| 业务编排 | `phm_app.c` | 采集→特征→判据→记录→DO→Modbus | 三个入口函数按时拍调用，内部无阻塞、无动态分配 |

## 构建与测试

PC 侧（不接硬件）：

```powershell
powershell -ExecutionPolicy Bypass -File 03_固件\公共\build_test.ps1
```

预期输出末行 `ALL TESTS PASSED`。测试覆盖：

- 环形缓冲的回绕、溢出拒绝与丢弃计数
- 已知正弦的定量校验：200 Hz、1 g → 主频 200 Hz、RMS 0.707 g、峰值因子 1.414、峭度 1.5、速度有效值 5.52 mm/s
- 报警全流程：正常→预警→报警→确认→回差复位，以及温度趋势触发
- 记录打包往返、校验拒绝、跨扇区轮转擦除与按序回读
- Modbus 读写、越界异常、CRC 与地址过滤
- 闭环：0.05 g@50 Hz 稳定正常、0.30 g@50 Hz 触发报警并落盘、长按确认转 ACK

## 第三轮审查（issue #3）处理

| 项 | 处理 |
|---|---|
| F1 急停极性 | `phm_app.c` 改为 **低有效**（`ESTOP_N=0` → 急停动作），DI 链未就绪（无 `di_read`）按急停处理（fail-safe）；接口定义 V1.1 §3.1 补 DI4↔`ESTOP_N`、DI3↔`DO_EN` 回读映射 |
| F2 报警状态机 | 每个通道（速度/加速度/温度/趋势）各自记回差状态位 `ch_warn`/`ch_alarm`，互不串扰；新增 `cnt_warn_rel`/`cnt_alarm_rel` 恢复去抖计数，WARNING/ALARM/ACK 退出均需连续 N 帧条件消失；测试见 `test_alarm_issue3()` |
| F3 记录洪泛 | 只有状态翻转或 `alarm.events` 增加才写报警记录；持续越限期间每 10 s（1000 个扫描节拍）限频一条快照 |
| F4 记录注释 | `phm_record.c` 头注释修正为 `reserved[27]`（20..46）、checksum @47 |
| F5 仿真口径 | `06_交付/仿真/sim_plc.py` 头部注明：g 口径阈值仅为离线概念演示，不等同固件判据（vel_rms mm/s / peak_g） |
| F6 容量口径 | `phm_record.h` 注明：每扇区 85 条（尾 16 B 不用）、`PHM_RECORD_TARGET=10000` 是目标值不是可读条数、`count` 为累计写入量 |
| F7 看门狗 | `phm_app_on_scan_tick` 仅在 `vib_frames` 较上次有前进时才调用 `watchdog_feed`（振动采集挂死不再喂狗） |
| F8 微调度追补 | `c1_sched` 的 `dispatch()` 在迟到超过 2 s 时不再连拍追补，重对齐到 `g_ms + period` |

## 第二轮审查（issue #2）处理

| 项 | 处理 |
|---|---|
| N1 共享页布局 | `phm_shared.h` 的 `SH_V_TCB` 从 0x9C（与 `SH_RX_SEQ(4)` 同址）挪到 0x14C；新增 `SH_REGION_TABLE(X)` 15 段布局表，编译期逐段检查非空、相邻不重叠、首尾覆盖 0x000–0x6000 |
| N2 测试越界 / CI | `test_main.c` 环测试缓冲区 64→256 字节（新增 64 字节 `chunk` 走逐段路径）；CI 新增 Ubuntu 任务，用 GCC ASan+UBSan 跑公共层单元、业务闭环与平台层 runner 三套测试 |
| N3 工具脚本硬编码路径 | `04_工具脚本/run_all.ps1`、`bench_ab.ps1` 改为 `Get-Command python` 探测，找不到再回退到当前用户的 Python 3.12 标准路径，仍不存在则报错退出；不再含任何用户名占位符 |
| N4 死副本 | 删除 `03_固件/target/nested/core0_zephyr/` 顶层的 `main.c`、`flashlog.c` 两份过期副本（构建只用 `src/` 下的） |
| N5 环内存序 | `phm_ring.c` 加 M4/AArch64 `dmb sy`（主机回退 C11 seq_cst 栅栏）：写侧数据写完再发布 head，读侧先看到 head 再读数据、读完再推 tail；`phm_ring_init` 拒绝非 2 的幂容量并把环置为 0 容量，读写安全返回 0。新增对应单元检查 |
| N6 快照内存序 | `c1_rtos/main.c` 快照读侧在读完 seq1（偶）之后加 `dmb sy` 再读数据，与写侧发布屏障配对 |
| N7 停核超时 | `flashlog.c` 的 `flash_busy_begin()` 改为返回状态：超时 20 ms 且 Core1 已启动（`SH_V_DONE != 0`）时撤销 BUSY、累加 `g_flash_skips`（`flashlog_skipped()`，`[hb]` 日志里可见 flash_skips），本次擦写整体放弃并返回错误；开机自检阶段（Core1 未启动）照常进行 |
| N8 扫描校验 / 死代码 | `flashlog_scan()` 增加 `r->seq == i` 校验（掉电半页残留的 0xFF 记录不再被当成有效记录）；`log_program_page()` 的无效对齐判断（恒为 0）删除 |
| N9 带内 RMS 口径 | `phm_dsp.c` 的 `band_rms_mm_s` 注释改为实测口径：纯音读数比 1.000–1.007；带限白噪声 64 帧平均 0.949 ± 0.211（单帧卡方涨落，-5% 系统偏差在阈值裕度内） |
| N10 阈值校验 | `phm_app_on_modbus()` 写入后校验阈值表：速度预警 0.01–10.00 mm/s、报警 ≤30.00 mm/s 且严格大于预警；加速度同尺度；温度 0–150.0 ℃ 且报警严格大于预警。非法则回滚寄存器、返回 Modbus 异常码 03（`phm_mb_exception()`）。`test_app.c` 覆盖单写、多写与回滚 |

## 接入内核的契约

平台层实现 `phm_board_t` 里的函数指针，然后按下列节拍调用业务入口：

| 节拍 | 入口 | 周期 | 说明 |
|---|---|---|---|
| 振动帧就绪 | `phm_app_on_vib_frame` | 80 ms | 512 点、50% 重叠 |
| PLC 扫描 | `phm_app_on_scan_tick` | 10 ms | 目标抖动 < 10 µs |
| 温度采样 | `phm_app_on_temp` | 100 ms | 平台层先做 8 点滑动平均 |
| 按键语义 | `phm_app_on_key` | 事件驱动 | 4051 扫描在平台层完成 |
| 通信 | `phm_app_on_modbus` | 帧驱动 | 返回响应长度，0 表示不应答 |

实时域只做「采—算—判—喂狗」，交互域只做「画—通—存—受命」，两者通过 `phm_ring_t` 与事件位交换数据，不共用任何全局变量。

## 尚未做的部分

1. `platform/` 两套实现：SPI 屏（ST7796S）、ADXL345、ADS1220、74HC595/165、4051 按键、Flash 驱动、看门狗
2. LVGL 移植与四页界面（状态/趋势/报警/参数）
3. 目标板构建：`pico-sdk` + FreeRTOS SMP，或 Zephyr 单核
4. FreeRTOS 双核下的 `heap_4` 配置与跨核自旋锁初始化

## 一个顺带算出来的结论

50 Hz、1 g 的振动，速度有效值就有 **22.2 mm/s**，远高于 2.8 mm/s 的报警阈值——因为速度与频率成反比。这解释了为什么现场"手摸没感觉、表却报警"：低频分量对烈度贡献极大。阈值表在 `phm_config.h` 里是编译期常量，现场可用 Modbus 写入 `PHM_REG_TH_*` 覆盖。
