// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QJsonArray>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QEventLoop>
#include <functional>

#include "cluster/dx_spot.h"
#include "cluster/cluster_client.h"
#include "qt_test_app.h"

using namespace radio::cluster;
using Catch::Approx;

// ---------------- parseSpot 纯函数 ----------------

TEST_CASE("normalizeSpotFreqKhz handles kHz and MHz spellings", "[cluster][parse]") {
  CHECK(normalizeSpotFreqKhz("14074.0") == Approx(14074.0));   // 整数部分>=1000→kHz
  CHECK(normalizeSpotFreqKhz("18073.0") == Approx(18073.0));
  CHECK(normalizeSpotFreqKhz("3.573") == Approx(3573.0));       // <1000→MHz
  CHECK(normalizeSpotFreqKhz("21.080949") == Approx(21080.949).epsilon(1e-6));
  CHECK(normalizeSpotFreqKhz("144.110") == Approx(144110.0));   // VHF MHz
  CHECK(normalizeSpotFreqKhz("14000") == Approx(14000.0));      // 无小数→kHz
  CHECK(normalizeSpotFreqKhz("bogus") == 0.0);
  CHECK(normalizeSpotFreqKhz("") == 0.0);
}

TEST_CASE("parseSpot: canonical DX spec spot line", "[cluster][parse]") {
  const auto s = parseSpot("DX de BG5T01:  14074.0  BA3DF      17 dB  FT8      1234Z");
  REQUIRE(s.has_value());
  CHECK(s->spotter == "BG5T01");
  CHECK(s->freq_khz == Approx(14074.0));
  CHECK(s->spotted == "BA3DF");
  CHECK(s->mode == "FT8");
  CHECK(s->hour == 12);
  CHECK(s->minute == 34);
  CHECK(s->comment.contains("17 dB"));
}

TEST_CASE("parseSpot: lowercase dx de + MHz spelling", "[cluster][parse]") {
  const auto s = parseSpot("dx w1aw: 28.0742  JA1ABC        CW                 0122Z");
  // "dx w1aw:" 缺 de → 不是标准行；应被拒（只放行 "dx de"）
  CHECK_FALSE(s.has_value());
}

TEST_CASE("parseSpot: VHF skimmer with MHz freq", "[cluster][parse]") {
  const auto s = parseSpot("DX de K1XYZ:   50.3130  W9ABC      12  FT8      1530Z");
  REQUIRE(s.has_value());
  CHECK(s->freq_khz == Approx(50313.0));
  CHECK(s->spotted == "W9ABC");
  CHECK(s->mode == "FT8");
}

TEST_CASE("parseSpot: wanted marker angle brackets", "[cluster][parse]") {
  const auto s = parseSpot("DX de EA4FRB:  14.2270 <VE3DX>      SSB  big signal  1900Z");
  REQUIRE(s.has_value());
  CHECK(s->was_wanted);
  CHECK(s->spotted == "VE3DX");
  CHECK(s->mode == "SSB");
}

TEST_CASE("parseSpot: rejects non-spot lines", "[cluster][parse]") {
  CHECK_FALSE(parseSpot("").has_value());
  CHECK_FALSE(parseSpot("Welcome to the ARRL DX Cluster").has_value());
  CHECK_FALSE(parseSpot("login:").has_value());
  CHECK_FALSE(parseSpot("to BG5T01 de K1ABC: QSL via bureau").has_value());
  CHECK_FALSE(parseSpot("Announcement from ADMIN: maintenance").has_value());
  CHECK_FALSE(parseSpot("sh/dx shows 10 spots").has_value());
}

TEST_CASE("parseSpot: no trailing timestamp still parses", "[cluster][parse]") {
  const auto s = parseSpot("DX de N0CALL:  21300.0  DL1ABC       CQ DX");
  REQUIRE(s.has_value());
  CHECK(s->hour == -1);
  CHECK(s->spotted == "DL1ABC");
}

// ---------------- spotsToJson ----------------

TEST_CASE("spotsToJson emits compact fields + age", "[cluster][json]") {
  DxSpot s;
  s.freq_khz = 14074.0;
  s.spotted = "BA3DF";
  s.spotter = "BG5T01";
  s.mode = "FT8";
  s.hour = 12; s.minute = 34;
  s.received_epoch_ms = 1'000'000;
  const auto arr = spotsToJson({s}, 1'006'000);  // 6s 后
  REQUIRE(arr.size() == 1);
  const auto o = arr[0].toObject();
  CHECK(o.value("spotted").toString() == "BA3DF");
  CHECK(o.value("mode").toString() == "FT8");
  CHECK(o.value("spot_hhmm").toString() == "1234");
  CHECK(o.value("age_s").toDouble() == Approx(6.0));
}

// ---------------- ClusterClient 端到端（本地假集群，零外网） ----------------

namespace {
// 阻塞驱动事件循环直到 pred 为真或超时。
bool waitFor(const std::function<bool()>& pred, int ms = 4000) {
  QEventLoop loop;
  int elapsed = 0;
  const int step = 20;
  QTimer t;
  t.setInterval(step);
  QObject::connect(&t, &QTimer::timeout, [&] {
    elapsed += step;
    if (pred() || elapsed >= ms) loop.quit();
  });
  t.start();
  loop.exec();
  return pred();
}
}  // namespace

TEST_CASE("ClusterClient logs in and surfaces spots from a fake cluster",
          "[cluster][client]") {
  qtTestApp();
  QTcpServer server;
  REQUIRE(server.listen());
  QTcpSocket* peer = nullptr;
  QObject::connect(&server, &QTcpServer::newConnection, [&] {
    peer = server.nextPendingConnection();
    peer->write("Welcome to a fake DX Cluster\r\nlogin:\r\n");
    QObject::connect(peer, &QTcpSocket::readyRead, [&] {
      const QByteArray got = peer->readAll();
      // 收到登录呼号后回送若干行（含点报 + 噪声）
      peer->write("Connecting as BG5TEST\r\n");
      peer->write("DX de K1ABC:   14074.0  JN1XYZ       10 dB  FT8      0930Z\r\n");
      peer->write("Announcement from SYSOP: be nice\r\n");
      peer->write("DX de W2DEF:   21074.0  ZA9QQ        SSB    59 rs      0931Z\r\n");
    });
  });

  ClusterClient client;
  int n_spots = 0;
  QObject::connect(&client, &ClusterClient::spotReceived,
                   [&](const DxSpot&) { ++n_spots; });
  client.start("127.0.0.1", server.serverPort(), "BG5TEST");

  // 至少收到两条点报（公告行被丢弃）。
  const bool got = waitFor([&] { return n_spots >= 2; });
  client.stop();

  CHECK(got);
  REQUIRE(client.spots().size() >= 2);
  // 最新在前 → 最后送达的 W2DEF 那条在 index 0；其被点站是 ZA9QQ
  CHECK(client.spots().first().spotter == "W2DEF");
  CHECK(client.spots().first().spotted == "ZA9QQ");
  CHECK(client.spots().first().mode == "SSB");
}

TEST_CASE("ClusterClient keeps newest-first and trims to capacity",
          "[cluster][client]") {
  qtTestApp();
  ClusterClient client;
  client.setCapacity(3);
  QTcpServer server;
  REQUIRE(server.listen());
  QTcpSocket* peer = nullptr;
  QObject::connect(&server, &QTcpServer::newConnection, [&] {
    peer = server.nextPendingConnection();
    QObject::connect(peer, &QTcpSocket::readyRead, [&] {
      peer->readAll();
      for (int i = 0; i < 5; ++i) {
        peer->write(QString("DX de SP%1:   1407%2.0  AA1BB        FT8      093%3Z\r\n")
                        .arg(i).arg(i).arg(i).toUtf8());
      }
    });
  });
  int n_spots = 0;
  QObject::connect(&client, &ClusterClient::spotReceived,
                   [&](const DxSpot&) { ++n_spots; });
  client.start("127.0.0.1", server.serverPort(), "BG5TEST");
  waitFor([&] { return n_spots >= 5; });
  client.stop();
  CHECK(client.spots().size() == 3);  // 容量封顶
}
