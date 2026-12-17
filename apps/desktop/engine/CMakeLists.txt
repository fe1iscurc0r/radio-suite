# SPDX-License-Identifier: AGPL-3.0-or-later
# radio_engine：rigplane sidecar 的启动计划与生命周期（WO-275 §17 W7.5a）。
# 纯逻辑（sidecar_plan）+ 薄壳（sidecar_launcher，QProcess/QNetworkAccessManager）。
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
