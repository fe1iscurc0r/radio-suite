// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/pota_client.cpp
#include "cluster/pota_client.h"

#include <QDateTime>
#include <QTimeZone>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <algorithm>

namespace radio::cluster {
namespace {
constexpr const char* kPotaUrl = "https://api.pota.app/spot/activator";

QString jstr(const QJsonObject& o, const char* k) {
  const QJsonValue v = o.value(QLatin1String(k));
  return v.isString() ? v.toString().trimmed() : QString();
}
}  // namespace

QList<DxSpot> parsePotaSpots(const QByteArray& json) {
  QList<DxSpot> out;
  const QJsonDocument doc = QJsonDocument::fromJson(json);
  if (!doc.isArray()) return out;  // 非数组=错误体，交上层丢弃
  for (const QJsonValue& v : doc.array()) {
    if (!v.isObject()) continue;
    const QJsonObject o = v.toObject();
    DxSpot s;
    s.spotted = jstr(o, "activator").toUpper();
    s.spotter = jstr(o, "spotter").toUpper();
    s.freq_khz = jstr(o, "frequency").toDouble();  // POTA 已是 kHz
    s.mode = jstr(o, "mode").toUpper();

    // 组合信息：公园参考 + 名称 + 原评论。
    QString c = jstr(o, "reference");
    const QString park = jstr(o, "name").isEmpty() ? jstr(o, "parkName")
                                                    : jstr(o, "name");
    if (!park.isEmpty()) c += QStringLiteral(" %1").arg(park);
    const QString raw = jstr(o, "comments");
    if (!raw.isEmpty()) c += (c.isEmpty() ? raw : QStringLiteral(" · %1").arg(raw));
    const QString src = jstr(o, "source");
    if (!src.isEmpty()) c += QStringLiteral(" [via %1]").arg(src);
    s.comment = c.trimmed();

    // spotTime: "2026-12-27T11:54:16"。POTA 发的是裸 UTC 时间——fromString
    // 缺省按本地时区解释，必须显式钉成 UTC（CI/开发机时区不同会翻车）；
    // 带 Z/偏移 的串则尊重其时区。
    const QString ts = jstr(o, "spotTime");
    QDateTime dt = QDateTime::fromString(ts, Qt::ISODate);
    if (dt.isValid()) {
      const bool naive = !ts.contains(QLatin1Char('Z')) &&
                         !ts.contains(QLatin1Char('+')) &&
                         (ts.count(QLatin1Char('-')) <= 2);  // 日期里的两个 -
      if (naive) dt = QDateTime(dt.date(), dt.time(), QTimeZone::utc());
      const QDateTime utc = dt.toUTC();
      s.hour = utc.time().hour();
      s.minute = utc.time().minute();
      s.received_epoch_ms = utc.toMSecsSinceEpoch();
    }
    if (s.freq_khz > 0 && !s.spotted.isEmpty()) out.append(s);
  }
  // 最新在前（POTA 原数组顺序不保证）。
  std::sort(out.begin(), out.end(), [](const DxSpot& a, const DxSpot& b) {
    return a.received_epoch_ms > b.received_epoch_ms;
  });
  return out;
}

PotaClient::PotaClient(QObject* parent) : QObject(parent) {
  nam_.setTransferTimeout(15000);
  timer_.setTimerType(Qt::CoarseTimer);
  connect(&timer_, &QTimer::timeout, this, &PotaClient::refresh);
}

void PotaClient::start(int interval_ms) {
  timer_.start(interval_ms);
  refresh();
}

void PotaClient::stop() { timer_.stop(); }

void PotaClient::refresh() {
  auto* reply = nam_.get(QNetworkRequest(QUrl(QLatin1String(kPotaUrl))));
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
      // 静默保留上次结果，仅报状态。
      emit statusMessage(QStringLiteral("POTA 刷新失败：%1").arg(reply->errorString()), true);
      return;
    }
    const QList<DxSpot> parsed = parsePotaSpots(reply->readAll());
    if (parsed.isEmpty()) {
      emit statusMessage(QStringLiteral("POTA 无有效点报"), false);
      return;
    }
    spots_ = parsed;
    emit spotsUpdated(spots_);
  });
}

}  // namespace radio::cluster
