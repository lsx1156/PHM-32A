cmake_minimum_required(VERSION 3.13)

# 环境变量需先设置：
#   PICO_SDK_PATH      = D:\pico-sdk
#   PICO_TOOLCHAIN_PATH= C:\Program Files (x86)\GNU Arm Embedded Toolchain\10 2021.10
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

set(FREERTOS_KERNEL_PATH $ENV{PICO_SDK_PATH}/lib/FreeRTOS-Kernel)

project(phm_smp_selftest C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

# 引入 RP2350 的 SMP 端口（raspberrypi/FreeRTOS-Kernel 主分支已含）
include(${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2350_ARM_NTZ/FreeRTOS_Kernel_import.cmake)

add_executable(phm_smp_selftest
    src/main.c
    FreeRTOSConfig.h
)

target_include_directories(phm_smp_selftest PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(phm_smp_selftest
    pico_stdlib
    pico_multicore
    pico_stdio_usb
    FreeRTOS-Kernel
    FreeRTOS-Kernel-Heap4
)

# 串口走 USB CDC，便于插上电脑直接读输出
pico_enable_stdio_usb(phm_smp_selftest 1)
pico_enable_stdio_uart(phm_smp_selftest 0)

pico_add_extra_outputs(phm_smp_selftest)

# --- 对照目标：不跑 FreeRTOS 的 USB 打印自检，用来判断问题出在 SDK 还是内核 ---
add_executable(hello_stdio src/hello_stdio.c)
target_link_libraries(hello_stdio pico_stdlib pico_stdio_usb)
pico_enable_stdio_usb(hello_stdio 1)
pico_enable_stdio_uart(hello_stdio 0)
pico_add_extra_outputs(hello_stdio)
