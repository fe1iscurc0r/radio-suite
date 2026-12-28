// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/qrz_lookup.cpp
#include "logbook/qrz_lookup.h"

#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace radio::logbook {
namespace {

constexpr const char* kQrzXmlUrl = "https://www.qrz.com/XML";

// 读当前元素下的文本（进→收 Characters→出同名结束）。
QString elementText(QXmlStreamReader& x) {
  QString text;
  const QString name = x.name().toString();
  while (!x.atEnd()) {
    const QXmlStreamReader::TokenType t = x.readNext();
    if (t == QXmlStreamReader::Characters)
      text += x.text().toString();
    else if (t == QXmlStreamReader::EndElement && x.name().compare(name, Qt::CaseInsensitive) == 0)
      break;
    else if (t == QXmlStreamReader::StartElement)
      text += x.readElementText(QXmlStreamReader::SkipChildElements);
  }
  return text.trimmed();
}

}  // namespace

QrzInfo parseQrzXml(const QByteArray& xml) {
  QrzInfo info;
  QXmlStreamReader x(xml);
  bool has_callsign = false;
  while (!x.atEnd()) {
    if (x.readNext() != QXmlStreamReader::StartElement) continue;
    const QString n = x.name().toString();
    if (n.compare(QLatin1String("Error"), Qt::CaseInsensitive) == 0) {
      info.error = elementText(x);
    } else if (n.compare(QLatin1String("Callsign"), Qt::CaseInsensitive) == 0) {
      has_callsign = true;
      while (!x.atEnd()) {
        const QXmlStreamReader::TokenType t = x.readNext();
        if (t == QXmlStreamReader::EndElement &&
            x.name().compare(QLatin1String("Callsign"), Qt::CaseInsensitive) == 0)
          break;
        if (t != QXmlStreamReader::StartElement) continue;
        const QString f = x.name().toString();
        const QString v = elementText(x);
        if (f == QLatin1String("call")) info.call = v;
        else if (f == QLatin1String("fname")) info.name = v;
        else if (f == QLatin1String("qth")) info.qth = v;
        else if (f == QLatin1String("state")) info.state = v;
        else if (f == QLatin1String("country")) info.country = v;
        else if (f == QLatin1String("grid")) info.grid = v;
        else if (f == QLatin1String("dxcc")) info.dxcc = v;
        else if (f == QLatin1String("email")) info.email = v;
        else if (f == QLatin1String("class")) info.class_ = v;
        else if (f == QLatin1String("image")) info.image = v;
        else if (f == QLatin1String("bio")) info.bio = v;
      }
    }
  }
  if (x.hasError() && info.error.isEmpty())
    info.error = QStringLiteral("malformed xml: ") + x.errorString();
  info.ok = info.error.isEmpty() && has_callsign;
  return info;
}

QString qrzSessionKey(const QByteArray& xml) {
  static const QRegularExpression re(
      QStringLiteral("<\\s*Key\\s*>([^<]*)<\\s*/\\s*Key\\s*>"),
      QRegularExpression::CaseInsensitiveOption);
  const auto m = re.match(QString::fromUtf8(xml));
  return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

QrzClient::QrzClient(QString userid, QString password, QObject* parent)
    : QObject(parent), userid_(std::move(userid)), password_(std::move(password)) {
  nam_.setTransferTimeout(15000);
}

void QrzClient::lookup(const QString& call) {
  pending_call_ = call;
  if (session_key_.isEmpty())
    authenticate(false);
  else
    lookupWithSession(false);
}

void QrzClient::authenticate(bool retried) {
  QUrl url{QLatin1String(kQrzXmlUrl)};
  QUrlQuery q;
  q.addQueryItem(QStringLiteral("userid"), userid_);
  q.addQueryItem(QStringLiteral("password"), password_);
  url.setQuery(q);
  auto* reply = nam_.get(QNetworkRequest(url));
  connect(reply, &QNetworkReply::finished, this, [this, reply, retried]() {
    reply->deleteLater();
    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
      fail(reply->errorString());
      return;
    }
    session_key_ = qrzSessionKey(body);
    if (session_key_.isEmpty()) {
      // 认证失败一般带 <Error>（密码错/超限）。
      const QrzInfo probe = parseQrzXml(body);
      fail(probe.error.isEmpty() ? QStringLiteral("no session key") : probe.error);
      return;
    }
    lookupWithSession(retried);
  });
}

void QrzClient::lookupWithSession(bool retried) {
  QUrl url{QLatin1String(kQrzXmlUrl)};
  QUrlQuery q;
  q.addQueryItem(QStringLiteral("session"), session_key_);
  q.addQueryItem(QStringLiteral("callsign"), pending_call_);
  url.setQuery(q);
  auto* reply = nam_.get(QNetworkRequest(url));
  connect(reply, &QNetworkReply::finished, this, [this, reply, retried]() {
    reply->deleteLater();
    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
      fail(reply->errorString());
      return;
    }
    QrzInfo info = parseQrzXml(body);
    // 会话过期：清 Key，重登一次（再失败就回报）。
    if (!info.ok && !retried &&
        info.error.contains(QStringLiteral("session"), Qt::CaseInsensitive)) {
      session_key_.clear();
      authenticate(true);
      return;
    }
    emit resultReady(info);
  });
}

void QrzClient::fail(const QString& message) {
  QrzInfo info;
  info.error = message;
  emit resultReady(info);
}

}  // namespace radio::logbook
