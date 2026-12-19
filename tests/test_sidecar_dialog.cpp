// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_sidecar_dialog.cpp — W7.5a 第二刀：主面板纪律
//
// 真 rigplane 不参与：假 /healthz 用 QTcpServer 现搭（同 test_sidecar_engine）。
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QLabel>
#include <QDir>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>

#include "app/sidecar_dialog.h"
#include "qt_test_gui_app.h"

namespace {

using radio::app::SidecarDialog;

// 面板点「启动」会存设置；测试必须落到临时目录，别写用户注册表。
void isolateSettings() {
  static QString dir = [] {
    QString d = QDir::tempPath() + QStringLiteral("/radio-suite-sidecar-test-%1")
                    .arg(QCoreApplication::applicationPid());
    QDir().mkpath(d);
    // 每次进程全新，避免上一轮残留把默认值断言带偏
    QFile::remove(d + QStringLiteral("/radio-suite.ini"));
    return d;
  }();
  qputenv("RADIO_SUITE_SETTINGS_DIR", QDir::toNativeSeparators(dir).toUtf8());
}

bool waitUntil(const std::function<bool()>& pred, int ms) {
  QElapsedTimer clock;
  clock.start();
  while (!pred()) {
    if (clock.elapsed() >= ms) return false;
    QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
  }
  return true;
}

class FakeHealth : public QTcpServer {
 public:
  explicit FakeHealth(const QByteArray& body) : body_(body) {
    connect(this, &QTcpServer::newConnection, this, [this]() {
      while (hasPendingConnections()) {
        QTcpSocket* sock = nextPendingConnection();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
          sock->readAll();
          QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                            QByteArray::number(body_.size()) +
                            "\r\nConnection: close\r\n\r\n" + body_;
          sock->write(resp);
          sock->flush();
          sock->disconnectFromHost();
        });
      }
    });
  }

  quint16 port() const { return serverPort(); }

 private:
  QByteArray body_;
};

SidecarDialog* makeAttachDialog(SidecarDialog& dlg, quint16 port) {
  auto* attach = dlg.findChild<QCheckBox*>("attach");
  auto* spin = dlg.findChild<QSpinBox*>("port");
  REQUIRE(attach != nullptr);
  REQUIRE(spin != nullptr);
  attach->setChecked(true);
  spin->setValue(port);
  return &dlg;
}

}  // namespace

TEST_CASE("sidecar spec from fields: attach forces empty program and trims args",
          "[ui][sidecar]") {
  const auto spawned = radio::app::sidecarSpecFromFields(
      "  D:/venv/python.exe  ", "-m rigplane  --backend rigctld", "127.0.0.1", 8490,
      false);
  CHECK(spawned.program == "D:/venv/python.exe");
  CHECK(spawned.base_args == QStringList({"-m", "rigplane", "--backend", "rigctld"}));
  CHECK(spawned.port == 8490);
  CHECK(spawned.host == "127.0.0.1");

  // attach 档：program 必须空——这是"不回收别人进程"的唯一口径来源
  const auto attached = radio::app::sidecarSpecFromFields(
      "D:/venv/python.exe", "-m rigplane", "192.168.1.23", 18490, true);
  CHECK(attached.program.isEmpty());
  CHECK(attached.port == 18490);
  // 手机端只能连局域网里另一台机器上的 rigplane，host 必须原样带过去
  CHECK(attached.host == "192.168.1.23");

  // 空白 host 回落本机：空串会让 URL 变成 http://:8490，探活失败且原因难查
  CHECK(radio::app::sidecarSpecFromFields("py", "-m rigplane", "   ", 8490, true)
            .host == "127.0.0.1");
}

TEST_CASE("sidecar dialog: default args carry rigctld host and control port",
          "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  // 真机验证过的教训（2026-12-17，rigplane 3.6.5）：缺 `--host` 时
  // "rigctld backend requires --host." 直接退出码 1，面板整个是死的。
  SidecarDialog dlg;
  auto* args = dlg.findChild<QLineEdit*>("baseArgs");
  REQUIRE(args != nullptr);
  CHECK(args->text().contains("--host"));
  CHECK(args->text().contains("--control-port"));
  CHECK(args->text().contains("-m rigplane"));
}

TEST_CASE("sidecar dialog: opening does not auto-start anything", "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  SidecarDialog dlg;
  auto* start = dlg.findChild<QPushButton*>("start");
  auto* stop = dlg.findChild<QPushButton*>("stop");
  auto* state = dlg.findChild<QLabel*>("state");
  REQUIRE(start != nullptr);
  REQUIRE(stop != nullptr);
  REQUIRE(state != nullptr);

  CHECK(dlg.launcher().state() == radio::engine::SidecarLauncher::State::Idle);
  CHECK_FALSE(dlg.launcher().ownsProcess());
  CHECK(state->text() == QString::fromUtf8("未启动"));
  CHECK(stop->isEnabled() == false);  // 没启动就没什么可停
  CHECK(start->isEnabled() == true);
}

TEST_CASE("sidecar dialog: ready state shows version and keeps it quiet when baseline met",
          "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  FakeHealth health(R"({"status":"ok","pid":11,"version":"3.6.5"})");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarDialog dlg;
  makeAttachDialog(dlg, health.port());
  auto* start = dlg.findChild<QPushButton*>("start");
  auto* version = dlg.findChild<QLabel*>("version");
  auto* warn = dlg.findChild<QLabel*>("warn");
  REQUIRE(start != nullptr);
  REQUIRE(version != nullptr);
  REQUIRE(warn != nullptr);

  start->click();
  REQUIRE(waitUntil([&] { return dlg.launcher().state() == radio::engine::SidecarLauncher::State::Ready; }, 4000));
  CHECK(version->text().contains("3.6.5"));
  CHECK(warn->text().isEmpty());  // 达基线：不该有告警噪声
  CHECK_FALSE(dlg.launcher().ownsProcess());  // attach 档不拥有
}

TEST_CASE("sidecar dialog: below-baseline version is surfaced, never silenced",
          "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  FakeHealth health(R"({"status":"ok","pid":12,"version":"3.0.0b20"})");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarDialog dlg;
  makeAttachDialog(dlg, health.port());
  auto* start = dlg.findChild<QPushButton*>("start");
  auto* warn = dlg.findChild<QLabel*>("warn");
  start->click();
  REQUIRE(waitUntil([&] { return dlg.launcher().state() == radio::engine::SidecarLauncher::State::Ready; }, 4000));
  // 哨兵必须说话：b20 是当年 #4352 的现场版本
  CHECK_FALSE(warn->text().isEmpty());
  CHECK(warn->text().contains("3.0.0b20"));
}

TEST_CASE("sidecar dialog: version-less readiness says so instead of guessing",
          "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  FakeHealth health(R"({"status":"ok"})");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarDialog dlg;
  makeAttachDialog(dlg, health.port());
  dlg.findChild<QPushButton*>("start")->click();
  REQUIRE(waitUntil([&] { return dlg.launcher().state() == radio::engine::SidecarLauncher::State::Ready; }, 4000));
  auto* version = dlg.findChild<QLabel*>("version");
  CHECK(version->text().contains("未上报"));
  // 无版本 = 判定不了 = 必须告警，不许当成"大概是新的"
  CHECK_FALSE(dlg.findChild<QLabel*>("warn")->text().isEmpty());
}

TEST_CASE("sidecar dialog: close is safe when nothing was started", "[ui][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();
  isolateSettings();

  SidecarDialog dlg;
  QCloseEvent ev;
  dlg.close();  // 未启动就关：不得崩、不得凭空 stop 别人
  CHECK(dlg.launcher().state() == radio::engine::SidecarLauncher::State::Idle);
  CHECK_FALSE(dlg.launcher().ownsProcess());
  (void)ev;
}
