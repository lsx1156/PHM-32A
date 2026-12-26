# 平台层（phm_runner）

把「毫秒时基 + phm_board_t 回调」翻译成 `phm_app` 的 on_* 调用。这一层不含任何驱动和内核 API，
所以 PC 上就能用假板把整条业务闭环跑通；上板时只需换掉 board 的实现。

## 内容

| 文件 | 作用 |
|---|---|
| `include/phm_runner.h` | `phm_runner_t` 与 `phm_runner_init/poll/modbus` 声明 |
| `src/phm_runner.c` | 调度：10 ms `on_scan_tick`、100 ms `on_temp`、80 ms `on_vib_frame`、长按 2 s 判 `on_key` |
| `test/test_runner.c` | 假板（假 flash/振动/温度/按键/DI/DO/看门狗）跑 14 s 全链路 |
| `build_test.ps1` | 编译 公共/src + 平台层/src + test_runner.c（clang, -Werror）并运行 |

## 测试覆盖（`test_runner.c`）

- 10 s 正常：`scans=1001`（10 ms 一拍）、`vib=126`（80 ms 一帧）、`temp=101`、每次扫描都喂狗；
- 振幅 0.05 g → 0.30 g：进 ALARM、DO1 吸合、写历史记录；
- 长按「确认」键 2 s：只报一次事件，状态 → ACK；
- Modbus 写阈值（20.0 ℃）+ CMD=2 清锁存：走 `phm_runner_modbus` 入口，阈值真源立即生效；
- 跳 100 ms 时追补 10 拍；读帧失败/按键扫描失败不阻塞、不计成功。

## 还没做的（板级实现）

`phm_board_t` 的 9 个回调在真实板上仍需实现：

| 回调 | 板上怎么填 |
|---|---|
| `vib_read_frame` | ADXL345 SPI1（3.2 kS/s、FIFO 水线、512 点） |
| `temp_read_c` | ADS1220 SPI1 4 路，100 ms 滑动平均 |
| `keys_scan` | Core1 侧 74HC165（8 键）读位图；长按判定在 runner |
| `di_read` / `do_write` | 74HC165 输入 / 74HC595 输出（DO_EN 上电默认高阻） |
| `now_s` / `watchdog_feed` | k_uptime / 硬件看门狗 |
| `flash` | 片内 Flash 记录区（bootrom 或 Zephyr flash API） |

另：本层假定调用方已经处理双核：核心 0 跑实时域（scan/vib），核心 1 跑人机与 Modbus，跨核数据走
共享页 + 无锁 ring（见 `target/nested`）。把 `phm_app_t` 整个跨核共享是下一步的适配工作。
