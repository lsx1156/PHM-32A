# PHM-32A 内核启动验证记录 V1.0

硬件：RP2350B 核心板（RP2350A 封装/`pico2` 板级），USB 直连 PC。
验证方式：USB CDC 串口读取运行输出；FreeRTOS 版另用两核计数互证。

## 1 FreeRTOS SMP（真双核）

- 目标：`03_固件\target\freertos_smp`，`configNUMBER_OF_CORES=2`，两任务用 `xTaskCreateAffinitySet` 分别钉核 0 / 核 1，各做 1 ms 忙等并累加一个受互斥保护的共享计数。
- 烧录：`make_uf2.py` 生成 UF2（家族号 `0xE48BFF59`）→ 拷入 BOOTSEL 盘。
- 串口原文（COM5，115200，须置 DTR/RTS）：

```
C1 t=18506 ms loops=17000 shared=33999
C0 t=18506 ms loops=17000 shared=34000
...
=== summary ===
c0_loops=8001
c1_loops=8003
shared=16004
both_cores_running=YES
heap_free=30288
heap_min=30288
stack_hwm_words=1422
```

判读：

1. `C0` 与 `C1` 同时输出，时间戳相同 → 两核在同一节拍下并行运行。
2. `shared` 恒等于 `c0_loops + c1_loops`（如 8001+8003=16004）→ 跨核互斥与共享内存读写正确，无丢失。
3. `both_cores_running=YES` 由汇总任务在 8 s 时判定，两核计数均非零。
4. 资源占用：`heap_free` 与 `heap_min` 相等（运行期无非预期分配）；栈高水位 1422 字（任务栈 1536 字），余量偏小但可用。

## 2 Zephyr 4.1.0（单核）

- 目标：`03_固件\target\zephyr_selftest`，板级 `rpi_pico2/rp2350a/m33`，控制台走 USB CDC（overlay `boards/rpi_pico2_rp2350a_m33.overlay`）。
- 串口原文（COM10，115200，须置 DTR/RTS）：

```
*** Booting Zephyr OS build 4.1.0 ***

PHM-32A Zephyr self-test
zephyr=4.1.0
board=rpi_pico2/rp2350a/m33
cores=1
led=1
tick=2 uptime=0 ms
[00:00:00.110,000] <wrn> udc_rpi: BUS RESET
[00:00:00.198,000] <wrn> udc_rpi: BUS RESET
tick=502 uptime=1 ms
...
```

判读：

1. `cores=1` 是构建期的 `CONFIG_MP_MAX_NUM_CPUS`，即 Zephyr 4.1 在该板上只调度一个核——这是"Zephyr 不支持 RP2350 双核"的现场证据，不是配置失误。
2. `led=1` 表示板载 LED 的 GPIO 已就绪，运行期每 500 ms 翻转，可脱离串口判断固件是否在跑。
3. 首行 `tick=2`、随后 `tick=502`：500 ms 节拍稳定，`k_msleep` 正常。
4. `udc_rpi: BUS RESET` 是主机枚举瞬间的复位告警，属正常现象，不影响后续输出。

## 3 结论

| 项目 | FreeRTOS SMP | Zephyr 4.1 |
|---|---|---|
| 能否构建 | 能 | 能（需 7 处本地补丁，见《内核构建环境说明》） |
| 能否启动 | 能 | 能 |
| 能否双核并行 | 能，且有计数互证 | 不能，`CONFIG_MP_MAX_NUM_CPUS=1` |
| 资源占用 | text 57.6 KB / bss 58.0 KB | text 36.5 KB / bss 17.9 KB |

因此任务书"双核分工"指标只有 FreeRTOS SMP 路线能满足；Zephyr 路线只能以"单核 + 逻辑域"兑现，须在说明书中如实说明并请指导教师签字。

## 4 待补

1. 两套内核的启动记录应各截图一份，存入 `05_记录\照片\`。
2. Zephyr 侧尚未验证外设（屏、ADXL345、ADS1220、595/165、Flash），仅验证内核与 USB 控制台。
3. FreeRTOS 侧任务栈余量偏小，进入外设阶段前需把 `stack_hwm` 重新测一遍。
