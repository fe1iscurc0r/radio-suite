# SPDX-License-Identifier: AGPL-3.0-or-later
# libradio_iq：IQ 源实现（WO-276 P2）。
#   文件回放 + rtl_tcp 线协议 = 纯标准库；
#   RtlTcpSource = Qt6::Network（缺失的环境自动跳过，其余照常编译）。
add_library(radio_iq STATIC
  iq_file_source.cpp
  rtl_tcp_proto.cpp)
add_library(radio::iq ALIAS radio_iq)

target_compile_features(radio_iq PUBLIC cxx_std_20)
target_include_directories(radio_iq PUBLIC
  "${CMAKE_SOURCE_DIR}/apps/desktop"
  "${CMAKE_SOURCE_DIR}/libs")
target_link_libraries(radio_iq PUBLIC radio::core radio::dsp)

find_package(Qt6 QUIET COMPONENTS Network)
if(Qt6Network_FOUND)
  target_sources(radio_iq PRIVATE rtl_tcp_source.cpp)
  set_target_properties(radio_iq PROPERTIES AUTOMOC ON)
  target_link_libraries(radio_iq PUBLIC Qt6::Network)
else()
  message(STATUS "radio_iq: 未找到 Qt6::Network，RtlTcpSource 跳过（文件源仍可用）")
endif()
