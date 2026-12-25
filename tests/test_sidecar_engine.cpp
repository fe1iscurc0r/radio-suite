// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_sidecar_engine.cpp — WO-275 W7.5a sidecar 生命周期
//
// 判据全在本地：假 /healthz 用 QTcpServer 现搭，不依赖 rigplane 装没装。
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <functional>

#include "engine/sidecar_launcher.h"
#include "qt_test_gui_app.h"
#include "engine/sidecar_plan.h"

namespace {

using radio::engine::SidecarLauncher;
using radio::engine::SidecarSpec;

// 跑事件循环直到谓词为真或超时（超时返回 false，绝不永挂）。
bool waitUntil(const std::function<bool()>& pred, int ms) {
  QElapsedTimer clock;
  clock.start();
  while (!pred()) {
    if (clock.elapsed() >= ms) return false;
    QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
  }
  return true;
}

// 最小假 sidecar：对任意请求回一行 200 + body。
class FakeHealth : public QTcpServer {
 public:
  explicit FakeHealth(const QByteArray& body) : body_(body) {
    connect(this, &QTcpServer::newConnection, this, [this]() {
      while (hasPendingConnections()) {
        QTcpSocket* sock = nextPendingConnection();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
          sock->readAll();  // 不看请求内容，只回固定体
          QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                            "Content-Length: " +
                            QByteArray::number(body_.size()) + "\r\nConnection: close\r\n\r\n" + body_;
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

}  // namespace

TEST_CASE("sidecar plan: web args carry subcommand listen and port", "[engine][sidecar]") {
  SidecarSpec s;
  s.base_args = {"-m", "rigplane", "--backend", "rigctld", "--model", "IC-705"};
  s.port = 18499;
  const QStringList a = radio::engine::sidecarWebArgs(s);
  const QStringList head{"-m", "rigplane", "--backend", "rigctld", "--model", "IC-705"};
  CHECK(a.mid(0, head.size()) == head);
  CHECK(a.contains("web"));
  CHECK(a.indexOf("--listen") + 1 < a.size());
  CHECK(a[a.indexOf("--listen") + 1] == "127.0.0.1");
  CHECK(a[a.indexOf("--port") + 1] == "18499");
  CHECK(radio::engine::sidecarHealthUrl(s) == "http://127.0.0.1:18499/healthz");
}

TEST_CASE("sidecar plan: healthz parse distinguishes ok, non-json, status, version",
          "[engine][sidecar]") {
  using radio::engine::parseHealthz;

  // 实测 3.6.5 的响应形状
  const auto ok = parseHealthz(R"({"status":"ok","pid":4992,"version":"3.6.5"})");
  CHECK(ok.ok);
  CHECK(ok.version == "3.6.5");
  CHECK(ok.pid == 4992);

  // 非 JSON：报形状问题，不报"还没起来"
  const auto junk = parseHealthz("<html>502 Bad Gateway</html>");
  CHECK_FALSE(junk.ok);
  CHECK_FALSE(junk.reason.isEmpty());

  // status 非 ok
  const auto degraded = parseHealthz(R"({"status":"degraded"})");
  CHECK_FALSE(degraded.ok);
  CHECK(degraded.reason.contains("degraded"));

  // 缺 status
  const auto nost = parseHealthz(R"({"pid":1})");
  CHECK_FALSE(nost.ok);

  // ok 但没版本：仍算就绪，版本留空由上层判定（不静默降级）
  const auto nov = parseHealthz(R"({"status":"ok"})");
  CHECK(nov.ok);
  CHECK(nov.version.isEmpty());
}

TEST_CASE("sidecar launcher: attach mode reaches ready with version", "[engine][sidecar]") {
  qtTestGuiApp();  // 无 app 实例时 QNAM/QTimer 全不动
  FakeHealth health(R"({"status":"ok","pid":4321,"version":"3.6.5"})");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarSpec s;
  s.program.clear();  // attach：不拉进程，也就绝不 kill 别人
  s.port = health.port();
  s.poll_interval_ms = 50;
  s.health_deadline_ms = 5000;

  SidecarLauncher launcher;
  int broadcasts = 0;
  QObject::connect(&launcher, &SidecarLauncher::stateChanged,
                   [&](SidecarLauncher::State, const QString&) { ++broadcasts; });
  launcher.configure(s);
  launcher.start();
  CHECK(launcher.state() == SidecarLauncher::State::Starting);
  CHECK_FALSE(launcher.ownsProcess());

  REQUIRE(waitUntil([&] { return launcher.state() == SidecarLauncher::State::Ready; }, 4000));
  CHECK(launcher.version() == "3.6.5");
  CHECK(broadcasts >= 2);  // Starting → Ready，都在广播

  launcher.stop();
  CHECK(launcher.state() == SidecarLauncher::State::Idle);
}

TEST_CASE("sidecar launcher: deadline lands on Failed with a reason, never hangs",
          "[engine][sidecar]") {
  qtTestGuiApp();
  SidecarSpec s;
  s.program.clear();
  // 故意指一个没人听的端口（不 listen 即 connection refused）
  {
    FakeHealth probe(R"({"status":"ok"})");
    REQUIRE(probe.listen(QHostAddress::LocalHost, 0));
    s.port = probe.port();
  }  // 析构后端口释放
  s.poll_interval_ms = 50;
  s.health_deadline_ms = 400;

  SidecarLauncher launcher;
  launcher.configure(s);
  launcher.start();
  REQUIRE(waitUntil([&] { return launcher.state() == SidecarLauncher::State::Failed; }, 4000));
  // 原因必须说清是"没就绪"而不是空串
  CHECK(launcher.lastError().contains("healthz"));
  CHECK(launcher.version().isEmpty());
}

TEST_CASE("sidecar launcher: non-json health body keeps waiting then fails",
          "[engine][sidecar]") {
  qtTestGuiApp();
  FakeHealth health("gateway oops");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarSpec s;
  s.program.clear();
  s.port = health.port();
  s.poll_interval_ms = 50;
  s.health_deadline_ms = 400;

  SidecarLauncher launcher;
  launcher.configure(s);
  launcher.start();
  REQUIRE(waitUntil([&] { return launcher.state() == SidecarLauncher::State::Failed; }, 4000));
  CHECK(launcher.lastError().contains("healthz"));
}

TEST_CASE("sidecar launcher: missing program fails fast and owns nothing",
          "[engine][sidecar]") {
  qtTestGuiApp();  // FailedToStart 在 macOS/Linux 上是异步信号，要事件循环
  SidecarSpec s;
  s.program = "definitely-not-a-real-binary-radio-suite";
  s.port = 1;
  s.poll_interval_ms = 50;
  s.health_deadline_ms = 4000;

  SidecarLauncher launcher;
  launcher.configure(s);
  launcher.start();
  // Windows 在 start() 内同步判死（首轮谓词即真）；macOS/Linux 要过一轮事件循环
  // 才收到 errorOccurred——两边统一用 wait 兜底，别再赌同步。
  REQUIRE(waitUntil([&] { return launcher.state() == SidecarLauncher::State::Failed; }, 4000));
  CHECK_FALSE(launcher.ownsProcess());
  CHECK(launcher.lastError().contains("无法启动"));
  launcher.stop();  // 幂等：不得崩
  CHECK(launcher.state() == SidecarLauncher::State::Idle);
}

TEST_CASE("sidecar launcher: stop before start is a no-op, config locked while running",
          "[engine][sidecar]") {
  qtTestGuiApp();
  FakeHealth health(R"({"status":"ok","pid":7,"version":"3.6.5"})");
  REQUIRE(health.listen(QHostAddress::LocalHost, 0));

  SidecarLauncher launcher;
  launcher.stop();  // 没 start 就 stop：不许崩
  CHECK(launcher.state() == SidecarLauncher::State::Idle);

  SidecarSpec s;
  s.program.clear();
  s.port = health.port();
  s.poll_interval_ms = 50;
  s.health_deadline_ms = 5000;
  launcher.configure(s);
  launcher.start();
  REQUIRE(waitUntil([&] { return launcher.state() == SidecarLauncher::State::Ready; }, 4000));

  SidecarSpec other;
  other.program.clear();
  other.port = 1;
  launcher.configure(other);  // 运行中改配置：拒绝，原端口继续有效
  CHECK(launcher.spec().port == health.port());

  launcher.start();  // 幂等
  CHECK(launcher.state() == SidecarLauncher::State::Ready);
}
