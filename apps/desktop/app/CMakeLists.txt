# SPDX-License-Identifier: AGPL-3.0-or-later
# radio-suite 可执行：Qt Widgets + QOpenGLWidget 瀑布 + HamLog 融合 + APRS 面板
# PWA 资产在 apps/web/（bus 进程内服务 / 与 /app.js 等，无需编译）
# + --headless --bus HTTP 总线（bus/session 已独立成库，这里只链不编）
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGLWidgets Network)
find_package(Qt6 QUIET COMPONENTS SerialPort)
# 图标（app/icons.h）用 QSvgRenderer 才能按主题色重新着色。QtSvg 属于 qtbase
# 而非 addon（桌面 6.8.3 / Android 6.7.3 两套件都带，CI 的 modules 只需 qtwebsockets），
# 但仍按本仓惯例做可选：缺了就不画图标，不让构建断掉（见 HANDOVER §7 的 qtwebsockets 教训）。
find_package(Qt6 QUIET COMPONENTS Svg)

set(CMAKE_AUTOMOC ON)

set(APP_SRC
  main.cpp
  launch_config.cpp
  network_audio.cpp
  audio_stats.cpp
  audio_dialog.cpp
  MainWindow.cpp
  MainWindow_panels.cpp
  MainWindow_android.cpp
  MainWindow_actions.cpp
  MainWindow_iq.cpp
  mode_buttons.cpp
  constellation_widget.cpp
  signal_workbench.cpp
  scanner_workbench.cpp
  sidecar_dialog.cpp
  scan_hop_policy.cpp
  iq_live_feed.cpp
  WaterfallWidget.cpp
  meter_widgets.cpp
  dial_widget.cpp
  connect_dialog.cpp
  frequency_keypad.cpp
  touch_dialog.cpp
  sstv_dialog.cpp
  dtmf_dialog.cpp
  voice_memory.cpp
  cw_keyer.cpp
  set_mode_dialog.cpp
  memory_channel.cpp
  repeater_dialog.cpp
  aprs_panel.cpp
  aprs_map.cpp
  aprs_messages_dialog.cpp
  aprs_rf.cpp
  wsjtx_client.cpp
  multicast_lock.cpp
  keep_alive.cpp
  device_report.cpp
  self_check_dialog.cpp
  wsjtx_panel.cpp
  ft8_panel.cpp
  kanban_panel.cpp
  satellite_panel.cpp
  satellite_tracker.cpp)

# Android 用 qt_add_executable：它会挂上 androiddeployqt 的部署设置与 apk 目标
if(ANDROID)
  qt_add_executable(radio-suite ${APP_SRC})
else()
  add_executable(radio-suite ${APP_SRC})
endif()

# 安卓 TLS：Qt 安装包因法律原因不带 OpenSSL 库，qopensslbackend 插件运行时找不到
# libssl/libcrypto → HTTPS 全部 "TLS initialization failed"（真机 POTA 轮询实测，
# 桌面 offscreen 单测测不出）。按 Qt 官方文档接 KDAB/android_openssl 预编译库。
if(ANDROID)
  include(FetchContent)
  FetchContent_Declare(android_openssl
    DOWNLOAD_EXTRACT_TIMESTAMP true
    URL https://github.com/KDAB/android_openssl/archive/refs/heads/master.zip)
  FetchContent_MakeAvailable(android_openssl)
  include(${android_openssl_SOURCE_DIR}/android_openssl.cmake)
  add_android_openssl_libraries(radio-suite)
endif()

target_link_libraries(radio-suite PRIVATE
  Qt6::Widgets
  Qt6::OpenGLWidgets
  Qt6::Network
  radio::core
  radio::session
  radio::dsp
  radio::audio
  radio::aprs
  radio::wsjtx
  radio::ft8_codec
  radio::ui_common
  radio::satellite
  radio::iq
  radio::modes)
# sidecar 生命周期层（W7.5a）：radio::engine 在无 Qt6::Network 环境不生成，故条件链接。
# 注意必须留在顶层——曾被误塞进下面的 if(TARGET radio::bus)，CI Windows 没有
# Qt6::HttpServer 时 bus 不存在，engine 就跟着没链上（LNK2019）。
if(TARGET radio::engine)
  target_link_libraries(radio-suite PRIVATE radio::engine)
endif()
# DX Cluster 客户端在无 Qt6::Network 环境不生成；宏由 radio::cluster PUBLIC 带入。
if(TARGET radio::cluster)
  target_link_libraries(radio-suite PRIVATE radio::cluster)
  target_sources(radio-suite PRIVATE cluster_panel.cpp)
endif()
# 图标：有 Qt6::Svg 才开 RADIO_SUITE_HAVE_SVG（icons.h 里没这个宏就返回空 QIcon）
if(TARGET Qt6::Svg)
  target_link_libraries(radio-suite PRIVATE Qt6::Svg)
  target_compile_definitions(radio-suite PRIVATE RADIO_SUITE_HAVE_SVG=1)
endif()
# bus 在缺 Qt6::HttpServer 的套件（安卓交叉编译套件）里整个不建；RADIO_SUITE_HAVE_BUS
# 由 radio_bus 的 PUBLIC 定义带进来，没链上的时候 app 侧总线相关代码走 #ifdef 分支
if(TARGET radio::bus)

target_link_libraries(radio-suite PRIVATE radio::bus)
else()
  message(STATUS "radio-suite: 本构建没有 radio::bus（缺 Qt6::HttpServer），对外总线不可用")
endif()
if(TARGET radio::aprs_db)
  target_link_libraries(radio-suite PRIVATE radio::aprs_db)
endif()
if(Qt6SerialPort_FOUND)
  target_link_libraries(radio-suite PRIVATE Qt6::SerialPort)
  target_compile_definitions(radio-suite PRIVATE RADIO_SUITE_HAVE_SERIALPORT=1)
  message(STATUS "radio-suite: KISS 串口启用 (Qt6::SerialPort)")
endif()
if(TARGET radio::logbook)
  target_link_libraries(radio-suite PRIVATE radio::logbook)
  target_compile_definitions(radio-suite PRIVATE RADIO_SUITE_HAVE_LOGBOOK=1)
  find_package(Qt6 REQUIRED COMPONENTS Widgets)
endif()

# Android 打包：清单覆盖 Qt 模板默认值（包名/INTERNET/RECORD_AUDIO）
if(ANDROID)
  set_target_properties(radio-suite PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_SOURCE_DIR}/packaging/android"
    QT_ANDROID_PACKAGE_NAME "org.radiosuite.app"
    QT_ANDROID_VERSION_NAME "0.1.0"
    QT_ANDROID_VERSION_CODE "1"
    QT_ANDROID_MIN_SDK_VERSION "26"
    QT_ANDROID_TARGET_SDK_VERSION "34"
    # Qt 6.9.3 的 androidx.core:core:1.16.0 要求 compileSdk ≥ 35（checkReleaseAarMetadata 硬门）
    QT_ANDROID_COMPILE_SDK_VERSION "35")

  # Qt6::Sql 只挂在 radio_aprs_db / radio_logbook 两个**静态库**上，androiddeployqt
  # 的插件清单（deployment json 里的 android-deploy-plugins）按可执行目标的依赖链
  # 收集，静态库带的插件进不来：APK 里有 libQt6Sql.so 却没有 sqldrivers/qsqlite，
  # 手机上 QSQLITE 驱动不可用，APRS 持久化与 HamLog 整体失效（2026-10-31 真机 D3：
  # 状态栏「APRS 保存失败：Qt SQLite 驱动不可用」）。修法是把驱动插件直接挂到
  # 可执行目标上。
  # 别用 QT_ANDROID_EXTRA_PLUGINS：那个键在 androiddeployqt 里是「往 assets/ 拷外部
  # 资源」，喂 .so 路径或类型名都会 "External resource … does not exist or not a
  # correct directory!" 停建（两种都实测过），指向插件目录则只会把插件塞进 assets，
  # Qt 运行时不从那儿加载插件。
  find_package(Qt6 QUIET COMPONENTS Sql)
  if(TARGET Qt6::QSQLiteDriverPlugin)
    qt_import_plugins(radio-suite INCLUDE Qt6::QSQLiteDriverPlugin)
    get_target_property(_rs_qt_plugins radio-suite QT_PLUGINS)
    message(STATUS "radio-suite(Android): 可执行目标挂上的插件 = ${_rs_qt_plugins}")
  else()
    # Qt6_DIR = <Qt>/lib/cmake/Qt6，往上三层才是 Qt 根（少算一层指到 lib，glob 会落空）
    get_filename_component(RADIO_QT_ROOT "${Qt6_DIR}/../../.." ABSOLUTE)
    message(WARNING
      "radio-suite(Android): 看不到 Qt6::QSQLiteDriverPlugin 目标（Qt6_DIR=${Qt6_DIR}，"
      "实盘插件在 ${RADIO_QT_ROOT}/plugins/sqldrivers），APK 不会带 SQLite 驱动，"
      "手机上 APRS 持久化与 HamLog 仍不可用")
  endif()
endif()

# Windows 运行部署：刷新 packaging/out-win（exe + Qt DLL/插件），双击即可运行
if(WIN32)
  get_target_property(_radio_qmake Qt6::qmake IMPORTED_LOCATION)
  get_filename_component(_radio_qt_bin "${_radio_qmake}" DIRECTORY)
  find_program(RADIO_WINDEPLOYQT windeployqt HINTS "${_radio_qt_bin}")
  if(RADIO_WINDEPLOYQT)
    set(RADIO_DEPLOY_DIR "${CMAKE_SOURCE_DIR}/packaging/out-win")
    add_custom_target(deploy_win
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${RADIO_DEPLOY_DIR}"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
              "$<TARGET_FILE:radio-suite>" "${RADIO_DEPLOY_DIR}/"
      COMMAND "${RADIO_WINDEPLOYQT}" --no-translations
              --dir "${RADIO_DEPLOY_DIR}" "$<TARGET_FILE:radio-suite>"
      DEPENDS radio-suite
      COMMENT "windeployqt: 刷新 packaging/out-win（Qt DLL/插件 + exe）")
  else()
    message(STATUS "radio-suite: 未找到 windeployqt，跳过 deploy_win")
  endif()
endif()

# Windows: 便于 cmd/PowerShell 观察日志，M0 先保留控制台子系统；打包期(M5)再切 WIN32
