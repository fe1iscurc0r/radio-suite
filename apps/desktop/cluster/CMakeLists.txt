# SPDX-License-Identifier: AGPL-3.0-or-later
# radio_cluster：DX Cluster telnet 客户端（Qt Network）+ 纯解析器。
# 解析层（dx_spot）零 GUI 零网络，客户端（cluster_client）需 Qt6::Network；
# 无 Network 的套件整个跳过（同 iq 模块口径）。
find_package(Qt6 QUIET COMPONENTS Network)
if(NOT TARGET Qt6::Network)
  message(STATUS "radio_cluster: 没有 Qt6::Network，跳过 DX Cluster 客户端")
  return()
endif()
add_library(radio_cluster STATIC
  dx_spot.cpp
  cluster_client.cpp
  pota_client.cpp
  band_map.cpp)

add_library(radio::cluster ALIAS radio_cluster)

target_compile_features(radio_cluster PUBLIC cxx_std_20)
target_include_directories(radio_cluster PUBLIC
  "${CMAKE_SOURCE_DIR}/apps/desktop")
# band_map 的波段名复用 core::bandFor（唯一权威），故依赖 radio::core。
target_link_libraries(radio_cluster PUBLIC Qt6::Network radio::core)
set_target_properties(radio_cluster PROPERTIES AUTOMOC ON)
# 下游（app/main）判可用性统一走这个宏，不各自 find_package——同 RADIO_SUITE_HAVE_BUS 口径
target_compile_definitions(radio_cluster PUBLIC RADIO_SUITE_HAVE_CLUSTER=1)
