// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_sidecar_client.cpp — W7.5a 第三刀：数据通路
//
// 键路径与信封形状全部来自真 3.6.5 + mock 的实测（2026-12-17）：
// state 快照 main.freqHz / main.mode / ptt；WS 信封 {"type":"cmd",...}，
// 回包 {"ok","status","result","id"}。假服务用 QWebSocketServer + QTcpServer。
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QDebug>
#include <QWebSocketServer>

#include <functional>

#include "engine/sidecar_client.h"
#include "qt_test_gui_app.h"

namespace {

using radio::engine::SidecarClient;
using radio::engine::parseSidecarReply;
using radio::engine::parseSidecarState;
using radio::engine::sidecarCommandEnvelope;

bool waitUntil(const std::function<bool()>& pred, int ms) {
  QElapsedTimer clock;
  clock.start();
  while (!pred()) {
    if (clock.elapsed() >= ms) return false;
    QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
  }
  return true;
}

// 假 sidecar：WS 回 hello + 命令回执（echo 频率）；HTTP 回状态快照
class FakeSidecar : public QObject {
 public:
  FakeSidecar() {
    ws_server_ = new QWebSocketServer(
        QStringLiteral("fake"), QWebSocketServer::SslMode::NonSecureMode, this);
    REQUIRE(ws_server_->listen(QHostAddress::LocalHost, 0));
    connect(ws_server_, &QWebSocketServer::newConnection, this, [this]() {
      QWebSocket* sock = ws_server_->nextPendingConnection();
      client_ = sock;
      sock->sendTextMessage(
          R"({"type":"hello","proto":1,"version":"3.6.5","capabilities":["a","b","c"]})");
      connect(sock, &QWebSocket::textMessageReceived, this,
              [this, sock](const QString& msg) {
                const QJsonObject o = QJsonDocument::fromJson(msg.toUtf8()).object();
                if (o.value("type").toString() != "cmd") return;
                last_cmd_ = o;
                const QString name = o.value("name").toString();
                QJsonObject result;
                if (name == "set_freq")
                  result = QJsonObject{{"freq", o.value("params").toObject().value("freq")},
                                       {"receiver", 0}};
                else if (name == "ptt")
                  result = QJsonObject{{"state", o.value("params").toObject().value("state")}};
                // 假电台把 freq/ptt 应用进快照
                if (name == "set_freq") freq_ = o.value("params").toObject().value("freq").toDouble();
                if (name == "ptt") ptt_ = o.value("params").toObject().value("state").toBool();
                sock->sendTextMessage(
                    QJsonDocument(QJsonObject{{"ok", true},
                                              {"status", "response"},
                                              {"result", result},
                                              {"id", o.value("id")}})
                        .toJson(QJsonDocument::Compact));
              });
    });
    http_ = new QTcpServer(this);
    REQUIRE(http_->listen(QHostAddress::LocalHost, 0));
    connect(http_, &QTcpServer::newConnection, this, [this]() {
      QTcpSocket* sock = http_->nextPendingConnection();
      connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
        sock->readAll();
        const QByteArray body =
            QStringLiteral(R"({"ptt":%1,"main":{"freqHz":%2,"mode":"USB"}})")
                .arg(ptt_ ? "true" : "false")
                .arg(static_cast<qulonglong>(freq_))
                .toUtf8();
        // 不带 Connection: close 也不主动断：QNAM 收满 Content-Length 就收尾，
        // 服务器抢着关会被记成 RemoteHostClosedError（两处实测都踩过）。
        sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
        sock->flush();
        // 不要立刻 disconnectFromHost：真 QNAM 收完 Content-Length 后自己关，
        // 提前断会被记成 RemoteHostClosedError（实测踩过）。
      });
    });
  }
  quint16 wsPort() const { return ws_server_->serverPort(); }
  quint16 httpPort() const { return http_->serverPort(); }
  QJsonObject last_cmd_;
  double freq_ = 14270000;
  bool ptt_ = false;
  QWebSocket* client_ = nullptr;
  QWebSocketServer* ws_server_ = nullptr;
  QTcpServer* http_ = nullptr;
};

}  // namespace

TEST_CASE("sidecar envelope: shape matches the upstream contract", "[engine][sidecar]") {
  const QJsonObject params{{"freq", 146970000.0}, {"receiver", 0}};
  const auto env = sidecarCommandEnvelope(QStringLiteral("c1"),
                                          QStringLiteral("set_freq"), params);
  const QJsonObject o = QJsonDocument::fromJson(env).object();
  CHECK(o.value("type").toString() == "cmd");
  CHECK(o.value("id").toString() == "c1");
  CHECK(o.value("name").toString() == "set_freq");
  CHECK(o.value("params").toObject().value("freq").toDouble() == 146970000.0);
}

TEST_CASE("sidecar state: golden parse of the real snapshot shape", "[engine][sidecar]") {
  // 真 3.6.5 + mock 拍下的键路径（只取面板要的三样）
  const auto s = parseSidecarState(R"({"ptt":false,"main":{"freqHz":14270000,"mode":"USB"}})");
  CHECK(s.ok);
  CHECK(s.freq_hz == 14270000);
  CHECK(s.mode == "USB");
  CHECK_FALSE(s.ptt);

  // 缺键必须说清缺哪个——不许把"解析失败"当"还没读"
  const auto nofreq = parseSidecarState(R"({"ptt":false})");
  CHECK_FALSE(nofreq.ok);
  CHECK(nofreq.reason.contains("freqHz"));
  const auto nomode = parseSidecarState(R"({"ptt":true,"main":{"freqHz":1}})");
  CHECK_FALSE(nomode.ok);
  CHECK(nomode.reason.contains("mode"));
  const auto noptt = parseSidecarState(R"({"main":{"freqHz":1,"mode":"FM"}})");
  CHECK_FALSE(noptt.ok);
  CHECK(noptt.reason.contains("ptt"));
  const auto junk = parseSidecarState("<html>oops</html>");
  CHECK_FALSE(junk.ok);
}

TEST_CASE("sidecar reply: id correlation and nak are distinguishable", "[engine][sidecar]") {
  const auto ok = parseSidecarReply(
      R"({"ok":true,"status":"response","result":{"freq":14270000},"id":"c7"})", "c7");
  CHECK(ok.ok);
  CHECK(ok.status == "response");
  CHECK(ok.result.value("freq").toDouble() == 14270000);

  // id 不匹配不认
  const auto wrong = parseSidecarReply(R"({"ok":true,"id":"c8"})", "c7");
  CHECK_FALSE(wrong.ok);
  CHECK(wrong.reason.contains("id"));

  // nak 带原因
  const auto nak = parseSidecarReply(
      R"({"ok":false,"status":"nak","error":"radio_nak","id":"c7"})", "c7");
  CHECK_FALSE(nak.ok);
  CHECK(nak.reason.contains("radio_nak"));
}

TEST_CASE("sidecar client: hello, state fetch, command reply correlation end to end",
          "[engine][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();

  FakeSidecar fake;
  SidecarClient client;
  client.connectTo(QStringLiteral("127.0.0.1"), fake.wsPort(), fake.httpPort());

  QString hello_ver;
  QObject::connect(&client, &SidecarClient::helloReceived,
                   [&](const QString& v, int, int caps) {
                     hello_ver = v;
                     Q_UNUSED(caps);
                     client.fetchState();
                   });

  radio::engine::SidecarStateSnapshot snap;
  QString last_reason;
  QObject::connect(&client, &SidecarClient::stateFetched,
                   [&](const radio::engine::SidecarStateSnapshot& s) {
                     snap = s;
                     last_reason = s.reason;
                   });

  REQUIRE(waitUntil([&] { return snap.ok; }, 4000));
  WARN("snap_reason = " << last_reason.toStdString());
  CHECK(hello_ver == "3.6.5");
  CHECK(snap.freq_hz == 14270000);
  CHECK(snap.mode == "USB");
  CHECK_FALSE(snap.ptt);

  // set_freq：回执 id 关联，且假电台真的变了
  QString reply_id;
  bool reply_ok = false;
  QObject::connect(&client, &SidecarClient::commandReply,
                   [&](const QString& id, bool ok, const QString&, const QJsonObject&) {
                     reply_id = id;
                     reply_ok = ok;
                   });
  client.setFreqHz(146'970'000);
  REQUIRE(waitUntil([&] { return reply_ok; }, 4000));
  CHECK(reply_id.startsWith("c"));
  CHECK(fake.last_cmd_.value("name").toString() == "set_freq");
  client.fetchState();  // 回执后主动拉快照（对话层同口径）
  REQUIRE(waitUntil([&] { return snap.freq_hz == 146'970'000; }, 4000));

  // ptt 同一条通路
  reply_ok = false;
  client.setPtt(true);
  REQUIRE(waitUntil([&] { return reply_ok; }, 4000));
  CHECK(fake.last_cmd_.value("name").toString() == "ptt");
  client.fetchState();
  REQUIRE(waitUntil([&] { return snap.ptt; }, 4000));
  CHECK(fake.ptt_);

  client.disconnectFromSidecar();
}

TEST_CASE("sidecar client: state fetch failure carries a reason", "[engine][sidecar]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();

  // 确定性失败：接受连接但永不响应 + 注入短超时（"没人听的端口"在 Windows 上
  // 拒绝时序不定，实测踩过——改用监听不答，走 transferTimeout 路径）
  QTcpServer silent;
  REQUIRE(silent.listen(QHostAddress::LocalHost, 0));

  SidecarClient client;
  client.connectTo(QStringLiteral("127.0.0.1"), silent.serverPort());
  radio::engine::SidecarStateSnapshot snap;
  snap.ok = true;  // 翻转哨兵：必须被失败回调打回 false
  QObject::connect(&client, &SidecarClient::stateFetched,
                   [&](const radio::engine::SidecarStateSnapshot& s) { snap = s; });
  client.fetchState(300);
  REQUIRE(waitUntil([&] { return !snap.ok; }, 4000));
  CHECK_FALSE(snap.reason.isEmpty());
}
