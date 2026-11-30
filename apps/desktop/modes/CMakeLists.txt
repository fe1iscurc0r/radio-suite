# SPDX-License-Identifier: AGPL-3.0-or-later
# libradio_modes：表驱动模式注册表（纯标准库，无 Qt）
add_library(radio_modes STATIC mode_registry.cpp)
add_library(radio::modes ALIAS radio_modes)

target_compile_features(radio_modes PUBLIC cxx_std_20)
target_include_directories(radio_modes PUBLIC
  "${CMAKE_SOURCE_DIR}/apps/desktop"
  "${CMAKE_SOURCE_DIR}/libs")
target_link_libraries(radio_modes PUBLIC radio::core)
