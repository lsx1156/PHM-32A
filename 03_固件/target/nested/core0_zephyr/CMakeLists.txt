cmake_minimum_required(VERSION 3.20.0)

# 环境变量需先设置：
#   ZEPHYR_BASE              = D:\zephyr
#   ZEPHYR_TOOLCHAIN_VARIANT = gnuarmemb
#   GNUARMEMB_TOOLCHAIN_PATH = C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(phm_zephyr_selftest)

target_sources(app PRIVATE src/main.c src/flashlog.c)

target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../shared)
