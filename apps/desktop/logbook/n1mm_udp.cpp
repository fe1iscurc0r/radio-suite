// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/n1mm_udp.cpp
#include "logbook/n1mm_udp.h"

#include "core/bands.h"

#include <QDateTime>
#include <QHostAddress>
#include <QRegularExpression>
#include <QStringList>
#include <QXmlStreamReader>

namespace radio::logbook {
namespace {

// 读取当前 StartElement 到其 EndElement 的文本（跳过嵌套）。
QString elem(QXmlStreamReader& x, const QString& name) {
  QString text;
  while (!x.atEnd()) {
    const QXmlStreamReader::TokenType t = x.readNext();
    if (t == QXmlStreamReader::Characters)
      text += x.text().toString();
    else if (t == QXmlStreamReader::EndElement && x.name() == name)
      break;
  }
  return text.trimmed();
}

double toDouble(const QString& s, double fallback = 0.0) {
  bool ok = false;
  const double v = s.trimmed().toDouble(&ok);
  return ok ? v : fallback;
}

}  // namespace

Qso N1mmContact::toQso() const {
  Qso q;
  q.callsign = call;
  q.mode = mode;
  q.rst_sent = rst_sent;
  q.rst_rcvd = rst_rcvd;
  q.qth = qth;
  q.freq_mhz = freq_khz / 1000.0;
  q.device = QStringLiteral("N1MM");
  QStringList bits;
  if (!name.isEmpty()) bits << name;
  if (!gridsquare.isEmpty()) bits << gridsquare;
  if (!comment.isEmpty()) bits << comment;
  q.remarks = bits.join(QStringLiteral(" / "));
  const QDateTime dt =
      QDateTime::fromString(timestamp, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
  if (dt.isValid()) {
    q.year = dt.date().year();
    q.month = dt.date().month();
    q.day = dt.date().day();
    q.time_hhmm = dt.time().toString(QStringLiteral("HHmm"));
  }
  return q;
}

QVector<N1mmContact> parseN1mmDatagram(const QByteArray& datagramIn) {
  QVector<N1mmContact> out;
  if (datagramIn.isEmpty()) return out;
  // N1MM 一个数据报可能串发多个 <contactinfo>/<contactreplace>/<contactdelete>
  // 包（编辑=delete+replace）。QXmlStreamReader 对"多根"不友好，故剥掉 XML 声明
  // 后包一个合成根，再遍历其直接子元素。
  static const QRegularExpression decl(
      QStringLiteral("<\\?xml[^>]*\\?>"));
  QString body = QString::fromUtf8(datagramIn);
  body.remove(decl);
  QByteArray wrapped;
  wrapped.reserve(body.size() * 2 + 16);
  wrapped += "<n1mmroot>";
  wrapped += body.toUtf8();
  wrapped += "</n1mmroot>";

  QXmlStreamReader x(wrapped);
  while (!x.atEnd()) {
    if (x.readNext() != QXmlStreamReader::StartElement) continue;
    const QString root = x.name().toString();
    if (root != QLatin1String("contactinfo") &&
        root != QLatin1String("contactreplace") &&
        root != QLatin1String("contactdelete"))
      continue;  // appinfo/radioinfo/spot 等其它广播跳过

    N1mmContact c;
    if (root == QLatin1String("contactdelete"))
      c.kind = N1mmContact::Kind::Delete;
    else if (root == QLatin1String("contactreplace"))
      c.kind = N1mmContact::Kind::Replace;
    else
      c.kind = N1mmContact::Kind::Info;

    while (!x.atEnd()) {
      if (x.readNext() != QXmlStreamReader::StartElement) {
        if (x.isEndElement() && x.name().toString() == root) break;
        continue;
      }
      const QString f = x.name().toString();
      const QString v = elem(x, f);
      if (f == QLatin1String("call")) c.call = v;
      else if (f == QLatin1String("mycall")) c.mycall = v;
      else if (f == QLatin1String("mode")) c.mode = v;
      else if (f == QLatin1String("band")) c.band = v;
      else if (f == QLatin1String("snt")) c.rst_sent = v;
      else if (f == QLatin1String("rcv")) c.rst_rcvd = v;
      else if (f == QLatin1String("name")) c.name = v;
      else if (f == QLatin1String("qth")) c.qth = v;
      else if (f == QLatin1String("comment")) c.comment = v;
      else if (f == QLatin1String("gridsquare")) c.gridsquare = v;
      else if (f == QLatin1String("timestamp")) c.timestamp = v;
      else if (f == QLatin1String("ID")) c.id = v;
      else if (f == QLatin1String("rxfreq") && c.freq_khz <= 0)
        c.freq_khz = toDouble(v) / 100.0;  // 10Hz → kHz
      else if (f == QLatin1String("txfreq") && c.freq_khz <= 0)
        c.freq_khz = toDouble(v) / 100.0;
    }
    if (!c.call.isEmpty()) out.append(c);
  }
  return out;
}

QByteArray buildContactInfo(const Qso& qso, const QString& station_call) {
  const quint64 hz = static_cast<quint64>(qso.freq_mhz * 1e6 + 0.5);
  const quint64 unit10hz = hz / 10;  // N1MM 频率单位=10Hz
  // band 短串：整数 MHz（14.074→"14"，3.5→"3.5"）；分米波段原样。
  QString band;
  if (const auto b = radio::core::bandFor(hz)) {
    const QString nm = QString::fromLatin1(b->name);
    if (nm.endsWith(QLatin1Char('m'))) {
      band = qso.freq_mhz >= 1.0
                 ? QString::number(static_cast<int>(qso.freq_mhz))
                 : QString::number(qso.freq_mhz, 'g', 2);
    } else {
      band = nm;
    }
  }
  QString ts = QDateTime::currentDateTimeUtc().toString(
      QStringLiteral("yyyy-MM-dd HH:mm:ss"));
  if (qso.year > 0) {
    QString hhmm = qso.time_hhmm;
    while (hhmm.size() < 4) hhmm.prepend(QLatin1Char('0'));
    ts = QStringLiteral("%1-%2-%3 %4:%5")
             .arg(qso.year, 4, 10, QLatin1Char('0'))
             .arg(qso.month, 2, 10, QLatin1Char('0'))
             .arg(qso.day, 2, 10, QLatin1Char('0'))
             .arg(hhmm.left(2), hhmm.right(2));
  }
  QString xml;
  xml += QStringLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?><contactinfo>");
  xml += QStringLiteral("<app>radio-suite</app>");
  xml += QStringLiteral("<timestamp>%1</timestamp>").arg(ts.toHtmlEscaped());
  xml += QStringLiteral("<mycall>%1</mycall>").arg(station_call.toHtmlEscaped());
  xml += QStringLiteral("<band>%1</band>").arg(band.toHtmlEscaped());
  xml += QStringLiteral("<rxfreq>%1</rxfreq>").arg(unit10hz);
  xml += QStringLiteral("<txfreq>%1</txfreq>").arg(unit10hz);
  xml += QStringLiteral("<mode>%1</mode>").arg(qso.mode.toHtmlEscaped());
  xml += QStringLiteral("<call>%1</call>").arg(qso.callsign.toHtmlEscaped());
  xml += QStringLiteral("<snt>%1</snt>").arg(qso.rst_sent.toHtmlEscaped());
  xml += QStringLiteral("<rcv>%1</rcv>").arg(qso.rst_rcvd.toHtmlEscaped());
  xml += QStringLiteral("<qth>%1</qth>").arg(qso.qth.toHtmlEscaped());
  xml += QStringLiteral("<comment>%1</comment>").arg(qso.remarks.toHtmlEscaped());
  xml += QStringLiteral("<IsOriginal>True</IsOriginal>");
  xml += QStringLiteral("</contactinfo>");
  return xml.toUtf8();
}

// ---- listener ----
N1mmListener::N1mmListener(QObject* parent) : QObject(parent) {}

bool N1mmListener::start(quint16 port, QString* error) {
  // 官方开发者注记：SO_REUSEADDR 让多程序共享 12060（N1MM 自身也这样开）。
  if (!sock_.bind(QHostAddress::Any, port,
                  QAbstractSocket::ShareAddress |
                      QAbstractSocket::ReuseAddressHint)) {
    if (error) *error = sock_.errorString();
    return false;
  }
  connect(&sock_, &QUdpSocket::readyRead, this, [this] {
    while (sock_.hasPendingDatagrams()) {
      QByteArray buf;
      buf.resize(static_cast<int>(sock_.pendingDatagramSize()));
      sock_.readDatagram(buf.data(), buf.size());
      for (const auto& c : parseN1mmDatagram(buf)) emit contactReceived(c);
    }
  });
  return true;
}

void N1mmListener::stop() { sock_.close(); }

bool N1mmListener::listening() const {
  return sock_.state() == QAbstractSocket::BoundState;
}

// ---- broadcaster ----
N1mmBroadcaster::N1mmBroadcaster(QObject* parent) : QObject(parent) {}

void N1mmBroadcaster::setHosts(const QString& hosts) {
  targets_.clear();
  for (const QString& item : hosts.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
    const QString s = item.trimmed();
    if (s.isEmpty()) continue;
    const int colon = s.lastIndexOf(QLatin1Char(':'));
    Target t;
    if (colon > 0) {
      t.host = s.left(colon);
      t.port = static_cast<quint16>(s.mid(colon + 1).toUInt());
      if (t.port == 0) t.port = 12060;
    } else {
      t.host = s;
      t.port = 12060;
    }
    targets_.append(t);
  }
}

bool N1mmBroadcaster::send(const Qso& qso, const QString& station_call,
                           QString* error) {
  if (targets_.isEmpty()) return false;
  const QByteArray xml = buildContactInfo(qso, station_call);
  for (const Target& t : targets_) {
    QHostAddress addr;
    if (!addr.setAddress(t.host)) {
      if (error) *error = QStringLiteral("bad host: %1").arg(t.host);
      return false;
    }
    if (sock_.writeDatagram(xml, addr, t.port) < 0) {
      if (error) *error = sock_.errorString();
      return false;
    }
  }
  return true;
}

}  // namespace radio::logbook
