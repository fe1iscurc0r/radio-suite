# SPDX-License-Identifier: AGPL-3.0-or-later
# Catch2 v3 测试目标：协议对照 / 白名单 / 安全门禁 / mock 闭环 / DSP / RS-BA1 UDP
find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(radio_tests
  test_civ.cpp
  test_bands.cpp
  test_safety.cpp
  test_transport_mock.cpp
  test_dsp.cpp
  test_iq_spectrum.cpp
  test_iq_scanner.cpp
  test_signal_quality.cpp
  test_mode_registry.cpp
  test_rsba1_proto.cpp
  test_sstv.cpp
  test_dtmf.cpp
  test_audio_stream.cpp
  test_audio_bridge.cpp
  test_aprs.cpp
  test_wsjtx.cpp
  test_ft8.cpp
  test_ft8_slot.cpp
  test_ft8_tx.cpp
  test_transport_serial.cpp
  test_engine_spike.cpp
  test_sidecar_compat.cpp
  # W7.4a：内存写记录构造器，逐字节对账 2026-10-28 真机 IC-705 捕获帧
  test_memory_record.cpp
  # P5 尾巴：自动跳频/驻留策略（纯逻辑，时间注入，不碰 socket）
  test_scan_hop_policy.cpp
  "${CMAKE_SOURCE_DIR}/apps/desktop/app/scan_hop_policy.cpp"
  # vendored libsgp4 对 Vallado 官方 C++ 校验和语料逐行对账（纯数学，CI 三平台都跑）
  test_sgp4_vectors.cpp
  test_satellite.cpp
  test_tle_check.cpp
  # W2.2 星历来源：三行组解析/隔离区/缓存往返/时效（纯离线，不联网）
  test_tle_source.cpp
  # W2.4 写频策略：死区/间隔/发射中拒写（纯离线）
  test_track_policy.cpp
  # W3.2 录制/回放：WAV 往返/采样率变异拒读/AFSK 回放幂等（纯离线）
  test_wave_io.cpp
  # W2.4 跟踪执行者：节流/死区/发射中拒写/LOS 自动停（时钟注入，无 GUI）
  test_satellite_tracker.cpp
  "${CMAKE_SOURCE_DIR}/apps/desktop/app/satellite_tracker.cpp"
  # 纯数学，不碰控件：放这里而不是 radio_ui_tests，gui=OFF 的 CI 腿才跑得到
  test_waterfall_axis.cpp
  "${CMAKE_SOURCE_DIR}/apps/spike/scope_wire.cpp"
  # W7.5 版本哨兵：纯函数，连 sidecar 都不需要，故可进 radio_tests（W7.5a 已上移 engine 层）
  "${CMAKE_SOURCE_DIR}/apps/desktop/engine/sidecar_compat.cpp")

set_target_properties(radio_tests PROPERTIES AUTOMOC ON)

target_link_libraries(radio_tests PRIVATE
  radio::core
  radio::aprs
  radio::wsjtx
  radio::ft8_codec
  radio::sgp4
  radio::satellite
  radio::dsp
  radio::modes
  Qt6::Core
  Catch2::Catch2WithMain)

target_include_directories(radio_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/apps/desktop")
target_compile_definitions(radio_tests PRIVATE
  RADIO_SUITE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

include(Catch)
catch_discover_tests(radio_tests)

# RS-BA1 本机环回（假电台服务端 + 真 UDP 传输）：需要 radio_core 编入
# transport_udp.cpp，即 RADIO_SUITE_UDP=ON 且找到 Qt6::Network。
find_package(Qt6 QUIET COMPONENTS Network)
if(RADIO_SUITE_UDP AND Qt6Network_FOUND)
  target_sources(radio_tests PRIVATE test_rsba1_loopback.cpp fake_rsba1_server.cpp
                                     test_transport_tcp.cpp)
  target_link_libraries(radio_tests PRIVATE Qt6::Network)
endif()

# WO-276 P2：IQ 格式/文件源/rtl_tcp（假服务器往返）。文件源与格式转换
# 是纯标准库；涉及 RtlTcpSource 的用例需要 Qt6::Network（radio_iq 内建）。
if(TARGET radio::iq AND Qt6Network_FOUND)
  target_sources(radio_tests PRIVATE test_iq.cpp)
  target_link_libraries(radio_tests PRIVATE radio::iq)
endif()

add_executable(radio_session_tests
  test_session_tx.cpp
  test_tcp_gateway.cpp)
target_include_directories(radio_session_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/apps/desktop")
target_link_libraries(radio_session_tests PRIVATE
  radio::session
  Qt6::Core
  Catch2::Catch2WithMain)
set_target_properties(radio_session_tests PROPERTIES AUTOMOC ON)
catch_discover_tests(radio_session_tests)

# DX Cluster 客户端 + 解析器（需 radio::cluster，其本身需 Qt6::Network）。
if(TARGET radio::cluster)
  add_executable(radio_cluster_tests test_cluster.cpp)
  target_include_directories(radio_cluster_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  target_link_libraries(radio_cluster_tests PRIVATE
    radio::cluster
    Qt6::Network
    Catch2::Catch2WithMain)
  set_target_properties(radio_cluster_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_cluster_tests)
endif()

# 「要不要编 bus 测试」的口径只能有一个：radio::bus 这个目标在不在。
# bus/CMakeLists.txt 已经按 Qt6::HttpServer 的存在与版本（>=6.8）决定建不建这个库；
# 这里原来自己 find_package(Qt6HttpServer QUIET) + if(_FOUND) 判一遍，两个口径会分叉——
# Ubuntu 24.04 的 apt Qt 是 6.4.2，_FOUND 为真但 bus 已跳过，target_link_libraries(radio::bus)
# 当场报错（CI run 111 就是这么红的）。
if(TARGET radio::bus)
  find_package(Qt6 REQUIRED COMPONENTS Network)
  # imported target 只在建它的那个目录作用域里可见，所以本目录仍需 find_package 一次；
  # 版本号与 bus 里写死成同一个 6.8，两边一旦漂移就 configure 直接报错，
  # 不再出现「Qt6::HttpServer target was not found」这种看不出根因的错。
  find_package(Qt6HttpServer 6.8 REQUIRED)
  add_executable(radio_bus_tests
    test_bus.cpp
    test_rigctld.cpp
    test_bus_link_health.cpp)
  target_include_directories(radio_bus_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  target_link_libraries(radio_bus_tests PRIVATE
    radio::bus
    Qt6::Network
    Qt6::HttpServer
    Catch2::Catch2WithMain)
  set_target_properties(radio_bus_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_bus_tests)
endif()

if(BUILD_GUI AND TARGET radio::aprs_db)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Network Sql)
  find_package(Qt6 QUIET COMPONENTS SerialPort)
  add_executable(radio_aprs_ui_tests
    test_aprs_ui.cpp
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/aprs_panel.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/aprs_map.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/aprs_messages_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/aprs_rf.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/touch_dialog.cpp")
    target_link_libraries(radio_aprs_ui_tests PRIVATE
        radio::aprs_db
        radio::ui_common
        Qt6::Widgets
    Qt6::Network
    Qt6::Sql
    Catch2::Catch2WithMain)
  if(Qt6SerialPort_FOUND)
    target_link_libraries(radio_aprs_ui_tests PRIVATE Qt6::SerialPort)
    target_compile_definitions(radio_aprs_ui_tests
      PRIVATE RADIO_SUITE_HAVE_SERIALPORT=1)
  endif()
  target_include_directories(radio_aprs_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  set_target_properties(radio_aprs_ui_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_aprs_ui_tests)
endif()

if(BUILD_GUI)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
  add_executable(radio_wsjtx_ui_tests
    test_wsjtx_ui.cpp
    test_multicast_lock.cpp
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/wsjtx_client.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/multicast_lock.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/keep_alive.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/wsjtx_panel.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/touch_dialog.cpp")
    target_link_libraries(radio_wsjtx_ui_tests PRIVATE
        radio::wsjtx
        radio::ui_common
        Qt6::Widgets
    Qt6::Network
    Catch2::Catch2WithMain)
  target_include_directories(radio_wsjtx_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  set_target_properties(radio_wsjtx_ui_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_wsjtx_ui_tests)

  # 看板面板（PSDR 进度 + 备忘录）：离屏渲染，直喂 fixture JSON
  add_executable(radio_kanban_ui_tests
    test_kanban_ui.cpp
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/kanban_panel.cpp")
  target_link_libraries(radio_kanban_ui_tests PRIVATE
    radio::ui_common
    Qt6::Widgets
    Qt6::Network
    Catch2::Catch2WithMain)
  target_include_directories(radio_kanban_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  set_target_properties(radio_kanban_ui_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_kanban_ui_tests)

  # FT8 本机解码面板：PCM→槽解码→表格，双击回填（离屏）
  add_executable(radio_ft8_ui_tests
    test_ft8_ui.cpp
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/ft8_panel.cpp")
    target_link_libraries(radio_ft8_ui_tests PRIVATE
        radio::ft8_codec
        radio::ui_common
        Qt6::Widgets
    Catch2::Catch2WithMain)
  target_include_directories(radio_ft8_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  set_target_properties(radio_ft8_ui_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_ft8_ui_tests)

  # 本机声学环回：扬声器播一槽、麦克风收一槽。要真出声故默认跳过，不进 CI。
  if(TARGET radio::audio)
    add_executable(radio_ft8_acoustic_tests test_ft8_acoustic.cpp)
    target_link_libraries(radio_ft8_acoustic_tests PRIVATE
      radio::ft8_codec
      radio::audio
      Qt6::Core
      Catch2::Catch2WithMain)
    target_include_directories(radio_ft8_acoustic_tests PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}"
      "${CMAKE_SOURCE_DIR}/apps/desktop")
    catch_discover_tests(radio_ft8_acoustic_tests)
  endif()
endif()

if(TARGET radio::aprs_db)
  find_package(Qt6 REQUIRED COMPONENTS Sql)
  # SQL 测试目标：qt_test_app.h 已改为堆分配永不析构的 app（#106 对症修复）
  add_executable(radio_aprs_db_tests test_aprs_persist.cpp)
  target_link_libraries(radio_aprs_db_tests PRIVATE
    radio::aprs_db
    Qt6::Sql
    Catch2::Catch2WithMain)
  target_include_directories(radio_aprs_db_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  catch_discover_tests(radio_aprs_db_tests)
endif()

if(TARGET radio::logbook)
  find_package(Qt6 REQUIRED COMPONENTS Sql)
  # 同上：qt_test_app.h 堆分配 app（#106 对症修复）
  add_executable(radio_logbook_tests test_logbook.cpp test_qsl_upload.cpp)
  target_include_directories(radio_logbook_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  target_link_libraries(radio_logbook_tests PRIVATE
    radio::logbook
    Qt6::Sql
    Catch2::Catch2WithMain)
  catch_discover_tests(radio_logbook_tests)
endif()

# 对话框接线测试：需要 Widgets（BUILD_GUI=OFF 的 CI 任务自动跳过）
if(BUILD_GUI AND TARGET radio::ui_common)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
  add_executable(radio_ui_tests
    test_dialogs.cpp
    test_mode_buttons.cpp
    # R9：i18n 目录 + 控件树重译回归（实现经 radio::ui_common 链接提供）
    test_i18n.cpp
    test_signal_workbench.cpp
    test_scanner_workbench.cpp
    # W7.5a：rigplane sidecar 生命周期（假 /healthz 用 QTcpServer 现搭）
    test_sidecar_engine.cpp
    # W7.5a 第二刀：主面板纪律（不自动启动 / attach 不回收 / 版本告警不静默）
    test_sidecar_dialog.cpp
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/sidecar_dialog.cpp"
    # P4/P5 实时化的取数核（dt 注入，纯离线可复跑）
    test_iq_live_feed.cpp
    test_frequency_keypad.cpp
    test_audio_ui.cpp
    test_touch_dialog.cpp
    test_launch_config.cpp
    test_device_report.cpp
    # 卫星页构造回归（真机启动崩溃教训：占位 Tle 抛异常，tests 抓 UI 构造）
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/satellite_panel.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/launch_config.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/connect_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/cw_keyer.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/set_mode_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/memory_channel.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/repeater_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/audio_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/device_report.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/self_check_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/touch_dialog.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/frequency_keypad.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/audio_stats.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/mode_buttons.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/constellation_widget.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/signal_workbench.cpp"
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/scanner_workbench.cpp"
    # P5 尾巴：扫描器标注层引用 AprsMapWidget——测试目标必须同编生产文件
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/aprs_map.cpp"
    # P4/P5 实时化：两台工作台共用的取数核（含 Q_OBJECT，AUTOMOC 覆盖）
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/iq_live_feed.cpp"
    # P5 尾巴：扫描器用的跳频策略（radio_tests 与 radio_ui_tests 都要编，别只挂一边）
    "${CMAKE_SOURCE_DIR}/apps/desktop/app/scan_hop_policy.cpp")
  target_include_directories(radio_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/apps/desktop")
  target_link_libraries(radio_ui_tests PRIVATE
    radio::core
    radio::session
    radio::satellite
    radio::modes
    radio::dsp
    radio::iq
    radio::aprs_db
    radio::ui_common
    Qt6::Widgets
    Qt6::Network
    Catch2::Catch2WithMain)
  if(TARGET radio::engine)
    target_link_libraries(radio_ui_tests PRIVATE radio::engine)
  endif()
  # 数据通路用例依赖 QWebSocketServer（假 sidecar），只在有 qtwebsockets 的套件里编。
  # 与 engine 层的分层可选同口径。注意本目标整体在 `if(BUILD_GUI AND TARGET
  # radio::ui_common)` 内，而 Android 配置是 `-DBUILD_GUI=ON -DRADIO_SUITE_BUILD_TESTS=OFF`
  # （测试在 Android 上直接关掉，Catch2 编不过），所以这条守卫**不是**为了修 Android 构建，
  # 而是给「有 GUI 但套件缺 websockets」的形态兜底。
  find_package(Qt6 QUIET COMPONENTS WebSockets)
  if(TARGET Qt6::WebSockets AND TARGET radio::engine)
    target_sources(radio_ui_tests PRIVATE test_sidecar_client.cpp)
  endif()
  set_target_properties(radio_ui_tests PROPERTIES AUTOMOC ON)
  catch_discover_tests(radio_ui_tests)
endif()
