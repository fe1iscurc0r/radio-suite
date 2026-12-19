# SPDX-License-Identifier: AGPL-3.0-or-later
# radio_engine：rigplane sidecar 生命周期层（纯逻辑 + 壳）。WO-275 §17 W7.5a。
#   纯逻辑：sidecar_plan（拼参数/解析 /healthz，仅需 Core）
#   哨兵：  sidecar_compat（版本基线，仅需 Core）
#   壳：    sidecar_launcher（QProcess + QNetworkAccessManager，需 Network）
#   通路：  sidecar_client（QWebSocket 命令通路，需 WebSockets）——**可选**
#
# 为什么 WebSockets 必须可选而不是硬门槛：
# Qt 的 Android 套件（aqt 装的 6.7.3 android_arm64_v8a）默认**不带** qtwebsockets，
# 而桌面/CI Windows 带。早先这里写成"缺 WebSockets 就 return()"，整个 radio::engine
# 目标不存在 → app 侧 `if(TARGET radio::engine)` 不成立、不会定义任何宏，于是
# sidecar_dialog.cpp 照样被编译并 `#include <QWebSocket>` → Android 直接编不过
# （CI 无 Android job，三平台全绿也照不到，是本地交叉编译才发现的）。
# 现在按本仓 `RADIO_SUITE_HAVE_BUS` 的既有惯用法分层：基础层照编，WS 通路存在时
# 才编 client 并向消费者 PUBLIC 传播 RADIO_SUITE_HAVE_SIDECAR_WS。
find_package(Qt6 QUIET COMPONENTS Core Network)
if(NOT Qt6_FOUND OR NOT TARGET Qt6::Network)
  # 无 Qt6::Network 的环境（gui=OFF 精简 CI）跳过本层，与 iq 同口径
  return()
endif()

add_library(radio_engine STATIC
  sidecar_plan.cpp
  sidecar_compat.cpp
  sidecar_launcher.cpp)

add_library(radio::engine ALIAS radio_engine)

target_compile_features(radio_engine PUBLIC cxx_std_20)
target_include_directories(radio_engine PUBLIC
  "${CMAKE_SOURCE_DIR}/apps/desktop")
target_link_libraries(radio_engine PUBLIC
  Qt6::Core
  Qt6::Network)
set_target_properties(radio_engine PROPERTIES AUTOMOC ON)

# ---- 可选：WS 命令通路（缺 qtwebsockets 的套件里没有这一段）----
find_package(Qt6 QUIET COMPONENTS WebSockets)
if(TARGET Qt6::WebSockets)
  target_sources(radio_engine PRIVATE sidecar_client.cpp)
  target_link_libraries(radio_engine PUBLIC Qt6::WebSockets)
  # 消费者（面板/主窗）据此决定要不要摆数据通路入口
  target_compile_definitions(radio_engine PUBLIC RADIO_SUITE_HAVE_SIDECAR_WS=1)
endif()
