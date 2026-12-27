// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QThread>
#include <QUdpSocket>

#include "logbook/n1mm_udp.h"
#include "qt_test_app.h"

using namespace radio::logbook;
using Catch::Approx;

// 官方文档 External UDP Messages 的 contactinfo 样例（字段/单位权威）。
static const char* kDocSample =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?><contactinfo><app>N1MM</app>"
    "<contestname>CWOPS</contestname><contestnr>73</contestnr>"
    "<timestamp>2020-01-17 16:43:38</timestamp><mycall>W2XYZ</mycall>"
    "<band>3.5</band><rxfreq>352519</rxfreq><txfreq>352519</txfreq>"
    "<operator></operator><mode>CW</mode><call>W1AW</call>"
    "<countryprefix>K</countryprefix><snt>599</snt><rcv>599</rcv>"
    "<qth>NEWINGTON</qth><name>BOB</name><gridsquare>FN31pr</gridsquare>"
    "<comment>test</comment><zone>0</zone>"
    "<IsOriginal>False</IsOriginal><ID>f9ffac4f</ID></contactinfo>";

TEST_CASE("parseN1mmDatagram: official doc sample maps fields", "[n1mm]") {
  const auto v = parseN1mmDatagram(QByteArray(kDocSample));
  REQUIRE(v.size() == 1);
  const auto& c = v[0];
  CHECK(c.kind == N1mmContact::Kind::Info);
  CHECK(c.call == "W1AW");
  CHECK(c.mycall == "W2XYZ");
  CHECK(c.mode == "CW");
  CHECK(c.rst_sent == "599");
  CHECK(c.rst_rcvd == "599");
  CHECK(c.qth == "NEWINGTON");
  CHECK(c.name == "BOB");
  CHECK(c.timestamp == "2020-01-17 16:43:38");
  // rxfreq 352519 * 10Hz = 3.525190 MHz = 3525.19 kHz
  CHECK(c.freq_khz == Approx(3525.19).epsilon(1e-4));
}

TEST_CASE("parseN1mmDatagram: toQso splits date/time and MHz", "[n1mm]") {
  const auto c = parseN1mmDatagram(QByteArray(kDocSample)).first();
  const Qso q = c.toQso();
  CHECK(q.callsign == "W1AW");
  CHECK(q.freq_mhz == Approx(3.52519).epsilon(1e-5));
  CHECK(q.year == 2020);
  CHECK(q.month == 1);
  CHECK(q.day == 17);
  CHECK(q.time_hhmm == "1643");
  CHECK(q.remarks.contains("BOB"));
  CHECK(q.remarks.contains("FN31pr"));
}

TEST_CASE("parseN1mmDatagram: delete/replace kinds + multi-packet datagram",
          "[n1mm]") {
  QByteArray d =
      "<contactdelete><call>DL1ABC</call><timestamp>2020-01-17 10:00:00"
      "</timestamp></contactdelete>"
      "<contactreplace><call>DL1ABC</call><rxfreq>703000</rxfreq>"
      "<mode>CW</mode></contactreplace>";
  const auto v = parseN1mmDatagram(d);
  REQUIRE(v.size() == 2);
  CHECK(v[0].kind == N1mmContact::Kind::Delete);
  CHECK(v[1].kind == N1mmContact::Kind::Replace);
  CHECK(v[1].freq_khz == Approx(7030.0));
}

TEST_CASE("parseN1mmDatagram: skips non-contact roots", "[n1mm]") {
  CHECK(parseN1mmDatagram(
            "<appinfo><app>N1MM</app></appinfo>"
            "<radioinfo><mode>CW</mode></radioinfo>")
            .isEmpty());
}

TEST_CASE("buildContactInfo: round-trips key fields (10Hz units)", "[n1mm]") {
  Qso q;
  q.callsign = "JA1ABC";
  q.mode = "SSB";
  q.freq_mhz = 14.270;
  q.rst_sent = "59";
  q.rst_rcvd = "57";
  q.year = 2026; q.month = 12; q.day = 27; q.time_hhmm = "1345";
  const QByteArray xml = buildContactInfo(q, "BG5TEST");
  // 14.270 MHz = 14270000 Hz / 10 = 1427000
  CHECK(QString::fromUtf8(xml).contains("<rxfreq>1427000</rxfreq>"));
  CHECK(QString::fromUtf8(xml).contains("<call>JA1ABC</call>"));
  CHECK(QString::fromUtf8(xml).contains("<band>14</band>"));

  // 回读验证单位一致（Hz→10Hz→kHz→MHz）
  const auto back = parseN1mmDatagram(xml);
  REQUIRE(back.size() == 1);
  CHECK(back[0].call == "JA1ABC");
  CHECK(back[0].freq_khz == Approx(14270.0).epsilon(1e-4));
}

TEST_CASE("N1mmListener: loopback datagram surfaces contact", "[n1mm]") {
  qtTestApp();
  N1mmListener listener;
  QString err;
  const quint16 port = 21260;  // 避开真 N1MM 的 12060
  if (!listener.start(port, &err)) {
    // 某些 CI 环境 UDP 绑定受限——跳过而非失败
    WARN("bind failed: " << err.toStdString());
    return;
  }
  int got = 0;
  QObject::connect(&listener, &N1mmListener::contactReceived,
                   [&](const N1mmContact& c) {
                     if (c.call == "W1AW") ++got;
                   });
  QUdpSocket tx;
  for (int i = 0; i < 100 && got == 0; ++i) {
    tx.writeDatagram(QByteArray(kDocSample), QHostAddress::LocalHost, port);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QThread::msleep(10);
  }
  CHECK(got >= 1);
  listener.stop();
}
