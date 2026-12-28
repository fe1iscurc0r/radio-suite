// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/main.cpp — 入口
#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QSettings>
#include <memory>

#include "app/MainWindow.h"
#include "app/launch_config.h"
#include "app/i18n.h"
#include "app/touch_scroll.h"
#include "session/session.h"
#include "app/touch_dialog.h"
#include "ui_common/app_settings.h"
#include "ui_common/font_proxy_settings.h"
#ifdef RADIO_SUITE_HAVE_BUS
#include "bus/bus_server.h"
#ifdef RADIO_SUITE_HAVE_LOGBOOK
#include <QSettings>
#include "logbook/n1mm_udp.h"
#include "ui_common/app_settings.h"
#endif
#ifdef RADIO_SUITE_HAVE_CLUSTER
#include <QDateTime>
#include "cluster/cluster_client.h"
#include "cluster/pota_client.h"
#include "cluster/band_map.h"
#endif
#include "bus/rigctld_server.h"
#endif

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("radio-suite");
  QApplication::setApplicationVersion("0.1.0");
  QApplication::setOrganizationName("radio-suite");

  // 启动即应用持久化的字体与代理（原版 FontManager/ProxyManager 语义）
  radio::ui::FontSettingsDialog::applySaved();
  radio::ui::ProxySettingsDialog::applySaved();

  // R9：恢复持久化语言（ui/lang）并装全局事件过滤器——任何顶层窗口 Show 时
  // 自动套用当前语言，后建的对话框无需逐个接线。
  radio::app::I18n::instance().install();
  // R10：Android 上给所有 QAbstractItemView 在 Show 时抓 QScroller 手势
  // （P375 换掉全局 QScroller 后列表划不动的对症修复；桌面空操作）
  radio::app::installTouchScrollGrantor();

  QCommandLineParser cli;
  cli.setApplicationDescription(
      "radio-suite M0 spike — 独立业余电台控制台（AGPL-3.0）");
  QCommandLineOption mock_opt("mock", "使用内置 mock 电台");
  QCommandLineOption radio_opt("radio", "真机链路（主线=C++ 原生 UDP 转写）：电台 IP", "host");
  QCommandLineOption radio_py_opt("radio-py", "后手兜底：改走 icom-link-core Python 桥（真机验证栈）");
  QCommandLineOption user_opt("user", "电台侧 RS-BA1 用户名", "user");
  QCommandLineOption pass_opt("pass", "电台侧 RS-BA1 密码", "pass");
  QCommandLineOption python_opt("python", "Python 解释器（默认 PATH 上的 python）", "exe");
  QCommandLineOption headless_opt("headless", "无界面总线模式（M5 实现，当前占位）");
  QCommandLineOption bus_opt({"b", "bus"}, "总线端口（配合 --headless，M5）", "port");
  QCommandLineOption iq_file_opt("iq-file",
                                 "IQ 宽带源：文件回放（cu8/cs8/ci16/cu16/cf32/"
                                 ".sigmf-data/双声道 WAV）；会持久化到 iq/source",
                                 "path");
  QCommandLineOption iq_rtl_opt("iq-rtl", "IQ 宽带源：rtl_tcp 电视棒 host[:port]",
                                "endpoint");
  QCommandLineOption iq_rate_opt("iq-rate", "IQ 采样率覆盖（Hz）", "hz");
  QCommandLineOption iq_center_opt("iq-center", "IQ 中心频率覆盖（Hz）", "hz");
  QCommandLineOption iq_off_opt("iq-off", "关闭 IQ 源并清掉持久化的 iq/* 设置");
  cli.addOption(mock_opt);
  cli.addOption(radio_opt);
  cli.addOption(radio_py_opt);
  cli.addOption(user_opt);
  cli.addOption(pass_opt);
  cli.addOption(python_opt);
  cli.addOption(headless_opt);
  cli.addOption(bus_opt);
  cli.addOption(iq_file_opt);
  cli.addOption(iq_rtl_opt);
  cli.addOption(iq_rate_opt);
  cli.addOption(iq_center_opt);
  cli.addOption(iq_off_opt);
  cli.addHelpOption();
  cli.process(app);

  // 链路选择：命令行 > 持久化偏好（Android 没命令行，只能走这条）> mock
  const radio::app::LinkPrefs cli_prefs = radio::app::linkPrefsFromCli(
      cli.isSet(mock_opt), cli.isSet(radio_opt), cli.isSet(radio_py_opt),
      cli.value(radio_opt).toStdString(), cli.value(user_opt).toStdString(),
      cli.value(pass_opt).toStdString(),
      cli.isSet(python_opt) ? cli.value(python_opt).toStdString() : std::string{});
  const radio::app::LinkPrefs prefs =
      radio::app::resolveLink(cli_prefs, radio::app::loadLinkPrefs());

  if (cli.isSet(headless_opt) || cli.isSet(bus_opt)) {
    // ---- headless 总线模式（scratchpad/lumo 集成，M5 第一片）----
#ifdef RADIO_SUITE_HAVE_BUS
    // bus 独立成 radio_bus 库；缺 Qt6::HttpServer 的套件（安卓交叉编译套件）
    // 里它整个不建，走下面的 #else 明确拒绝，别静默退回 GUI 分支
    uint16_t port = static_cast<uint16_t>(cli.value(bus_opt).toInt());
    if (port == 0) port = 8765;
    std::shared_ptr<radio::core::ICivTransport> transport =
        radio::app::makeTransport(prefs);
    radio::app::RadioSession session(transport);
    session.start();
    radio::bus::BusServer bus(session);
    radio::bus::BusServer::Config bcfg;
    bcfg.port = port;
    QString err;
    if (!bus.start(bcfg, &err)) {
      qCritical() << err;
      return 1;
    }
    // rigctld（rigplane 语义移植）：WSJT-X/fldigi 即插
    radio::bus::RigctldServer rigctld(session);
    radio::bus::RigctldServer::Config rcfg;
    QString rerr;
    if (!rigctld.start(rcfg, &rerr)) qWarning() << rerr;
#ifdef RADIO_SUITE_HAVE_LOGBOOK
    // N1MM+ UDP 互操作（硬差距④）：n1mm_in=true 才监听（默认关，避免抢
    // 竞赛机的 12060）。收到的 contactinfo/replace 去重后落 HamLog——
    // 竞赛日志归 N1MM，主日志镜像归我们（bus/GUI/上传随后都能吃到）。
    radio::logbook::N1mmListener n1mm;
    {
      QSettings st = radio::ui::appSettings();
      if (st.value("n1mm_in").toBool()) {
        quint16 nport =
            static_cast<quint16>(st.value("n1mm_port", 12060).toUInt());
        if (nport == 0) nport = 12060;
        QString nerr;
        QObject::connect(&n1mm,
                         &radio::logbook::N1mmListener::contactReceived,
                         [](const radio::logbook::N1mmContact& c) {
          static radio::logbook::HamLogDb db;  // 默认路径，进程级单例足够
          if (c.kind == radio::logbook::N1mmContact::Kind::Delete) return;
          if (c.call.isEmpty() || c.freq_khz <= 0 || c.timestamp.isEmpty())
            return;
          const radio::logbook::Qso q = c.toQso();
          bool dup = false;
          for (const auto& e : db.search(q.callsign, 1000)) {
            if (e.callsign.compare(q.callsign, Qt::CaseInsensitive) == 0 &&
                e.year == q.year && e.month == q.month && e.day == q.day &&
                e.time_hhmm == q.time_hhmm) { dup = true; break; }
          }
          if (dup) return;
          if (db.insert(q))
            qInfo() << "N1MM 落库:" << q.callsign << q.freq_mhz << "MHz";
          else
            qWarning() << "N1MM 落库失败:" << db.lastError();
        });
        if (n1mm.start(nport, &nerr))
          qInfo() << "N1MM 监听:" << nport;
        else
          qWarning() << "N1MM 监听失败:" << nerr;
      }
    }
#endif
#ifdef RADIO_SUITE_HAVE_CLUSTER
    // DX Cluster：设置里有 cluster_host 才连（离线/CI 不触网）；
    // spot 环形缓冲经 /api/spots 出总线（band-map 的输入面）。
    // cluster/pota 必须活到 app.exec()（provider lambda 按引用捕获）。
    radio::cluster::ClusterClient cluster;
    radio::cluster::PotaClient pota;
    {
      QSettings st = radio::ui::appSettings();
      const QString chost = st.value("cluster_host").toString();
      if (!chost.isEmpty()) {
        const quint16 cport =
            static_cast<quint16>(st.value("cluster_port", 7300).toUInt());
        cluster.start(chost, cport ? cport : 7300,
                      st.value("cluster_call").toString());
        qInfo() << "DX Cluster 连接中:" << chost << cport;
      }
      // POTA/RBN 公开 JSON：配了集群或显式 pota=1 才轮询（默认不触网）
      if (st.value("pota_on").toBool() || !chost.isEmpty()) pota.start(60000);
    }
    bus.setSpotsProvider([&cluster, &pota] {
      return radio::cluster::spotsToJson(
          radio::cluster::mergeSpots({cluster.spots(), pota.spots()}),
          QDateTime::currentMSecsSinceEpoch());
    });
#endif
    qInfo() << "headless 总线模式运行中，Ctrl+C 退出";
    return app.exec();
#else
    qCritical() << "本构建没编入 bus（套件缺 Qt6::HttpServer），不支持 --headless/--bus";
    return 2;
#endif
  }

  // WO-276 P2-b：IQ 宽带源命令行 → 持久化设置（主窗读 iq/* 决定是否接管频谱）
  if (cli.isSet(iq_off_opt) || cli.isSet(iq_file_opt) || cli.isSet(iq_rtl_opt)) {
    auto st = radio::ui::appSettings();
    st.remove("iq/source");
    st.remove("iq/sample_rate");
    st.remove("iq/center_hz");
    if (cli.isSet(iq_file_opt))
      st.setValue("iq/source", "file:" + cli.value(iq_file_opt));
    if (cli.isSet(iq_rtl_opt)) st.setValue("iq/source", "rtl:" + cli.value(iq_rtl_opt));
    if (cli.isSet(iq_rate_opt))
      st.setValue("iq/sample_rate", cli.value(iq_rate_opt).toDouble());
    if (cli.isSet(iq_center_opt))
      st.setValue("iq/center_hz", cli.value(iq_center_opt).toULongLong());
  }

  std::shared_ptr<radio::core::ICivTransport> transport =
      radio::app::makeTransport(prefs);
  const char* origin =
      cli_prefs.explicit_cli              ? "命令行"
      : prefs.link == radio::app::Link::Mock ? "默认"
                                             : "持久化偏好";
  qInfo() << "链路：" << radio::app::linkName(prefs.link) << "（来源：" << origin << "）";
#ifdef Q_OS_ANDROID
  // 设备上「设置没保住」是最难查的一类问题，而 Android 的可选落盘点里有两个是写不进去
  // 的（APK 的 lib 目录、HomeScope 解析出的 XDG 路径），所以把真实路径打在启动日志里。
  qInfo() << "设置文件：" << radio::ui::appSettings().fileName();
#endif

  MainWindow win(transport, prefs);
  win.resize(1280, 720);
  win.show();
  return app.exec();
}
