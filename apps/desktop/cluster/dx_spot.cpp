// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/dx_spot.cpp
#include "cluster/dx_spot.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QRegularExpression>

namespace radio::cluster {
namespace {

// 常见模式标记（大写比较）；命中即抽出为 mode，仍保留在 comment 中。
const QStringList& modeTokens() {
  static const QStringList m = {
      "FT8", "FT4", "FT10", "FTW", "JS8", "WSPR", "FSK441", "Q65",
      "SSB", "USB", "LSB", "CW",  "RTTY", "PSK", "PSK31", "PSK63",
      "OLIVIA", "MT63", "MFSK", "AM", "FM", "DIGI", "DATA", "PACKET",
      "SSTV", "FAX", "ARISS", "EME", "MSK144", "FST4", "FST4W"};
  return m;
}

QString stripColon(QString s) {
  while (s.endsWith(QLatin1Char(':'))) s.chop(1);
  return s;
}

}  // namespace

double normalizeSpotFreqKhz(const QString& tokenRaw) {
  QString token = tokenRaw.trimmed();
  if (token.isEmpty()) return 0.0;
  bool ok = false;
  const double v = token.toDouble(&ok);
  if (!ok || v <= 0) return 0.0;
  // 无小数点：集群惯例直接是 kHz。有小数点：整数部分 <1000 视为 MHz，否则 kHz。
  if (!token.contains(QLatin1Char('.'))) return v;
  const int intPart = static_cast<int>(v);
  return intPart < 1000 ? v * 1000.0 : v;
}

std::optional<DxSpot> parseSpot(const QString& lineRaw) {
  const QString line = lineRaw.trimmed();
  if (line.isEmpty()) return std::nullopt;

  const QString lower = line.toLower();
  // DX spec 点报一律以 "dx de " 开头；反向确认（"to "）、公告、横幅等其余行全丢弃。
  if (!lower.startsWith(QLatin1String("dx "))) return std::nullopt;

  static const QRegularExpression spotRe(
      QStringLiteral("^dx\\s+de\\s+(\\S+)\\s*:?\\s+(\\d[\\d.]*)\\s+(\\S+)(?:\\s+(.*))?$"),
      QRegularExpression::CaseInsensitiveOption);
  const auto m = spotRe.match(line);
  if (!m.hasMatch()) return std::nullopt;

  DxSpot spot;
  spot.spotter = stripColon(m.captured(1)).toUpper();
  spot.freq_khz = normalizeSpotFreqKhz(m.captured(2));
  QString called = m.captured(3);
  if (called.startsWith(QLatin1Char('<')) && called.endsWith(QLatin1Char('>'))) {
    spot.was_wanted = true;
    called = called.mid(1, called.size() - 2);
  }
  spot.spotted = called.toUpper();

  QString rest = m.captured(4).trimmed();

  // 行尾时间戳 hhmmZ / hhmm
  static const QRegularExpression tsRe(QStringLiteral(
      "\\s(\\d{2})(\\d{2})Z?$"));
  const auto tm = tsRe.match(rest);
  if (tm.hasMatch()) {
    spot.hour = tm.captured(1).toInt();
    spot.minute = tm.captured(2).toInt();
    rest = rest.left(tm.capturedStart()).trimmed();
  }

  // 抽出模式 token（整词、大写）
  const QStringList words = rest.split(QRegularExpression(QStringLiteral("\\s+")),
                                       Qt::SkipEmptyParts);
  for (const QString& w : words) {
    const QString up = w.toUpper();
    for (const QString& mt : modeTokens()) {
      if (up == mt) { spot.mode = mt; break; }
    }
    if (!spot.mode.isEmpty()) break;
  }

  spot.comment = rest;
  if (spot.freq_khz <= 0 || spot.spotted.isEmpty()) return std::nullopt;
  return spot;
}

QJsonArray spotsToJson(const QList<DxSpot>& spots, qint64 now_epoch_ms) {
  QJsonArray arr;
  for (const DxSpot& s : spots) {
    QJsonObject o;
    o[QStringLiteral("freq_khz")] = s.freq_khz;
    o[QStringLiteral("spotted")] = s.spotted;
    if (!s.spotter.isEmpty()) o[QStringLiteral("spotter")] = s.spotter;
    if (!s.comment.isEmpty()) o[QStringLiteral("comment")] = s.comment;
    if (!s.mode.isEmpty()) o[QStringLiteral("mode")] = s.mode;
    if (s.hour >= 0)
      o[QStringLiteral("spot_hhmm")] =
          QStringLiteral("%1%2")
              .arg(s.hour, 2, 10, QLatin1Char('0'))
              .arg(s.minute, 2, 10, QLatin1Char('0'));
    if (s.was_wanted) o[QStringLiteral("wanted")] = true;
    if (s.received_epoch_ms > 0 && now_epoch_ms >= s.received_epoch_ms)
      o[QStringLiteral("age_s")] =
          static_cast<double>(now_epoch_ms - s.received_epoch_ms) / 1000.0;
    arr.append(o);
  }
  return arr;
}

}  // namespace radio::cluster
