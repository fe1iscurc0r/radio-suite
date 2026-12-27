# SPDX-License-Identifier: AGPL-3.0-or-later
# radio-suite — 顶层构建脚本
# 模块化 target：core / dsp / app 各自独立，任一模块失败不拖垮其他 target（工单硬约束 1）
cmake_minimum_required(VERSION 3.21)

project(radio-suite
  VERSION 0.1.0
  DESCRIPTION "Amateur radio control suite: CI-V control, spectrum waterfall, logbook (AGPL-3.0)"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_GUI "构建 Qt6 Widgets 应用；OFF 仍构建需 Qt6 Core/Network 的 core 与测试" ON)
option(RADIO_SUITE_BUILD_TESTS "构建 Catch2 单元测试" ON)
option(BUILD_ENGINE_SPIKE "构建 WO-274 rigplane 引擎 spike（需 Qt6 WebSockets）" OFF)
option(RADIO_SUITE_BUILD_BENCH_TOOLS "构建台架工具 fake_rig（假电台 LAN 化；默认 OFF，不进产品/APK）" OFF)

if(MSVC)
  # /utf-8: 源码含中文注释，防止 C4819 与乱码
  add_compile_options(/utf-8 /Zc:__cplusplus /permissive- /W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

enable_testing()

include(cmake/dependencies.cmake)

add_subdirectory(third_party)  # vendored 源码：ft8_lib（MIT，C）+ libsgp4（Apache-2.0，C++）
add_subdirectory(apps/desktop/core)
add_subdirectory(apps/desktop/session)  # QObject 会话层：RadioSession + SafetyGate 编排
add_subdirectory(apps/desktop/bus)  # HTTP 总线 + rigctld（依赖 radio_session，需 Qt6HttpServer）
add_subdirectory(apps/desktop/ft8)  # 本地 FT8 编解码（纯标准库）
add_subdirectory(apps/desktop/aprs)  # APRS 协议核心（纯标准库）
add_subdirectory(apps/desktop/wsjtx)  # WSJT-X UDP 协议核心（纯标准库）
add_subdirectory(apps/desktop/satellite)  # 过境几何 + 多普勒（纯标准库，传播用 radio::sgp4）
add_subdirectory(libs/dsp/dsp)  # WO-273 单仓裁决：dsp 双端共用（web 未来也用）
add_subdirectory(apps/desktop/ui_common)  # app/logbook 共用设置对话框（无 Qt Widgets 自动跳过）
add_subdirectory(apps/desktop/logbook)  # 无 Qt6::Sql 环境自动跳过（内部判断）
add_subdirectory(apps/desktop/audio)    # RtAudio (MIT, vendor/)：SSTV/DV 播放
add_subdirectory(apps/desktop/iq)       # IQ 源（rtl_tcp，Qt6::Network 缺失自动跳过）
add_subdirectory(apps/desktop/modes)    # 表驱动模式注册表（纯标准库）
add_subdirectory(apps/desktop/engine)   # rigplane sidecar 启动/生命周期（Qt6::Network 缺失自动跳过）
add_subdirectory(apps/desktop/cluster)  # DX Cluster telnet 客户端 + spot 解析（Qt6::Network 缺失自动跳过）
add_subdirectory(tools)                 # 台架小工具（ft8play）：内部判断平台与依赖
if(BUILD_GUI)
  add_subdirectory(apps/desktop/app)
endif()
if(BUILD_ENGINE_SPIKE)
  add_subdirectory(apps/spike)
endif()
if(RADIO_SUITE_BUILD_TESTS)
  add_subdirectory(tests)
endif()
