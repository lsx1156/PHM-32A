# PHM-32A 内核构建环境说明（Zephyr 4.1.0 / FreeRTOS SMP）

本文件记录本机实际跑通的构建环境与全部本地补丁，目的是让换机器、换人也能复现，并在答辩时能解释"环境是怎么搭起来的"。

## 1 版本与路径

| 组件 | 版本 | 路径 |
|---|---|---|
| ARM GNU Toolchain | 14.2.rel1 | `C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1` |
| pico-sdk | 2.3.1 | `D:\pico-sdk` |
| FreeRTOS-Kernel | raspberrypi 分支 main | `D:\pico-sdk\lib\FreeRTOS-Kernel`（移植层 `portable/ThirdParty/GCC/RP2350_ARM_NTZ`） |
| Zephyr | 4.1.0（Gitee 归档） | `D:\zephyr` |
| Python | 3.12 | `<USER>\AppData\Local\Programs\Python\Python312\python.exe` |

GitHub 直连在本机只有约 3 KB/s，因此 Zephyr 主树与模块取自 Gitee 归档：
`https://gitee.com/mirrors/zephyr/repository/archive/v4.1.0.zip`（103 MB，15 秒）。该归档自带 `modules/`，但**不含** `modules/hal_rpi_pico/src` 与 CMSIS Core 头文件，需要下面的补丁。

## 2 FreeRTOS SMP 目标

工程：`03_固件\target\freertos_smp`。环境变量：

```powershell
$env:PICO_SDK_PATH='D:\pico-sdk'
$env:PICO_TOOLCHAIN_PATH='C:\Program Files (x86)\GNU Arm Embedded Toolchain\10 2021.10'
$env:PATH="$env:PICO_TOOLCHAIN_PATH\bin;"+$env:PATH
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 -DPICO_NO_PICOTOOL=1
ninja -C build
python <REPO>\04_工具脚本\make_uf2.py build\phm_smp_selftest.elf
```

- 关闭 picotool 的原因是它作为 ExternalProject 需要主机 C/C++ 编译器，本机没有可用的 MSVC 配置；UF2 由 `04_工具脚本\make_uf2.py` 生成，家族号取 RP2350 Arm Secure `0xE48BFF59`（依据 `pico-sdk\src\common\boot_uf2_headers\include\boot\uf2.h:36`）。
- 主控板需按 BOOTSEL 进入 U 盘模式后把 `.uf2` 拷到该盘；串口为 USB CDC（VID_2E8A / PID_0009），**必须置 DTR/RTS** 才能读到输出。

## 3 Zephyr 目标

工程：`03_固件\target\zephyr_selftest`。环境变量：

```powershell
$env:ZEPHYR_BASE='D:\zephyr'
$env:ZEPHYR_TOOLCHAIN_VARIANT='gnuarmemb'
$env:GNUARMEMB_TOOLCHAIN_PATH='C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1'
$env:PATH="$env:GNUARMEMB_TOOLCHAIN_PATH\bin;"+$env:PATH
$env:ZEPHYR_MODULES='D:\zephyr\modules\hal_rpi_pico;D:\zephyr\modules\cmsis'
cmake -B build -G Ninja -DBOARD=rpi_pico2/rp2350a/m33 -DCMAKE_SUPPRESS_REGENERATION=ON
ninja -C build
```

### 3.1 板级名称与 overlay 命名

`-DBOARD=rpi_pico2` 会被拒绝，必须写全 `rpi_pico2/rp2350a/m33`；相应地，自动加载的 overlay 文件名必须是 **`boards/rpi_pico2_rp2350a_m33.overlay`**（写成 `rpi_pico2.overlay` 不会生效，表现为 USB 完全不枚举）。

### 3.2 必须的本地补丁（归档缺件与版本漂移）

| 位置 | 补丁 | 原因 |
|---|---|---|
| `modules/hal_rpi_pico/zephyr/module.yml` | 新建，声明 `build.cmake: .`、`build.kconfig: Kconfig` | Gitee 归档没有模块清单，Zephyr 不把目录当模块，Kconfig 里 `HAS_RPI_PICO` 判为 n |
| `modules/cmsis/zephyr/module.yml` | 同上 | 同上 |
| `modules/hal_rpi_pico/src` | 目录联接（junction）指向 `D:\pico-sdk\src` | 归档缺 pico-sdk 子模块 |
| `modules/cmsis/*.h` | 从 `D:\pico-sdk\src\rp2_common\cmsis\stub\CMSIS\Core\Include` 拷入 | 缺 `core_cm33.h` 等 |
| `modules/cmsis/CMakeLists.txt` | 改为仅 `zephyr_include_directories()` | 原文件 `add_subdirectory` 指向自身，造成递归 |
| `modules/hal_rpi_pico/CMakeLists.txt` | 追加：glob 全部 `src/*/include` 与 `src/*/*/include`，排除 `host/`、`boards/`、`rp2_common/cmsis/` | pico-sdk 2.3 重排了头文件目录；`host/` 下的 shim 会重定义 `arch_irq_*` |
| `drivers/hwinfo/hwinfo_rpi_pico.c` | 去掉 `POWMAN_CHIP_RESET_HAD_WATCHDOG_RESET_RSM_BITS` | 该位在 pico-sdk 2.3 已删除 |
| `pico-sdk/src/rp2_common/hardware_irq/include/hardware/irq.h` | `bool irq_is_enabled(uint)` 原型用 `#if defined(__ZEPHYR__)` 包住 | Zephyr 把 `irq_is_enabled` 定义为宏，展开后与原型类型冲突 |

### 3.3 已知的两个坑

1. `cmake --build` 或 `ninja` 会陷入 `[0/N] Re-running CMake...` 死循环（本机 CMake 4.3.3 + 该归档），故加 `-DCMAKE_SUPPRESS_REGENERATION=ON`；修改 `CMakeLists.txt` 后必须删 `build/` 重新 configure，否则改动不生效。
2. 配置阶段必须设好 `PICO_SDK_PATH` 等价的环境变量（Zephyr 侧是 `ZEPHYR_MODULES`），坏缓存表现为 "Kconfig warnings" 或找不到编译器，删 `build/` 重来即可。

## 4 验证方式

烧录后 USB CDC 枚举为新的 COM 口，用如下方式读（**不置 DTR 读不到任何数据**）：

```powershell
$p = New-Object System.IO.Ports.SerialPort 'COMx',115200,'None',8,'One'
$p.DtrEnable=$true; $p.RtsEnable=$true; $p.Open()
$p.ReadExisting()
$p.Close()
```

FreeRTOS 版自检预期输出 `C0/C1` 两行与 `c0_loops`、`c1_loops`、`both_cores_running=YES`；Zephyr 版预期输出内核版本与 `CONFIG_MP_MAX_NUM_CPUS=1`（单核证据）。
