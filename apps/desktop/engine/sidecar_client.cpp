// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · apps/desktop/engine/sidecar_client.cpp
#include "engine/sidecar_client.h"

#include <QJsonArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace radio::engine {

QByteArray sidecarCommandEnvelope(const QString& id, const QString& name,
                                  const QJsonObject& params) {
  QJsonObject o;
  o.insert(QStringLiteral("type"), QStringLiteral("cmd"));
  o.insert(QStringLiteral("id"), id);
  o.insert(QStringLiteral("name"), name);
  o.insert(QStringLiteral("params"), params);
  return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

SidecarStateSnapshot parseSidecarState(const QByteArray& body) {
  SidecarStateSnapshot s;
  QJsonParseError err{};
  const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) {
    s.reason = QStringLiteral("state 响应不是 JSON 对象");
    return s;
  }
  const QJsonObject root = doc.object();
  const QJsonValue freq = root.value(QStringLiteral("main"))
                              .toObject()
                              .value(QStringLiteral("freqHz"));
  if (!freq.isDouble()) {
    s.reason = QStringLiteral("快照缺 main.freqHz");
    return s;
  }
  const QJsonValue mode = root.value(QStringLiteral("main"))
                              .toObject()
                              .value(QStringLiteral("mode"));
  if (!mode.isString()) {
    s.reason = QStringLiteral("快照缺 main.mode");
    return s;
  }
  const QJsonValue ptt = root.value(QStringLiteral("ptt"));
  if (!ptt.isBool()) {
    s.reason = QStringLiteral("快照缺 ptt");
    return s;
  }
  s.ok = true;
  s.freq_hz = static_cast<quint64>(freq.toDouble());
  s.mode = mode.toString();
  s.ptt = ptt.toBool();
  return s;
}

SidecarReply parseSidecarReply(const QByteArray& body, const QString& expected_id) {
  SidecarReply r;
  QJsonParseError err{};
  const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) {
    r.reason = QStringLiteral("响应不是 JSON 对象");
    return r;
  }
  const QJsonObject o = doc.object();
  const QJsonValue id = o.value(QStringLiteral("id"));
  if (!id.isString() || id.toString() != expected_id) {
    r.reason = QStringLiteral("响应 id 不匹配");
    return r;
  }
  const QJsonValue ok = o.value(QStringLiteral("ok"));
  if (!ok.isBool()) {
    r.reason = QStringLiteral("响应缺 ok 字段");
    return r;
  }
  r.ok = ok.toBool();
  r.status = o.value(QStringLiteral("status")).toString();
  r.result = o.value(QStringLiteral("result")).toObject();
  if (!r.ok) {
    r.reason = QStringLiteral("命令被拒（status=%1）")
                   .arg(o.value(QStringLiteral("error")).toString(r.status));
  }
  return r;
}

SidecarClient::SidecarClient(QObject* parent) : QObject(parent) {
  connect(&ws_, &QWebSocket::textMessageReceived, this, &SidecarClient::onText);
  connect(&ws_, &QWebSocket::connected, this, [this]() {
    // hello 由服务端主动推（W7.3 实测）；这里只等文本到达
  });
  connect(&ws_, &QWebSocket::disconnected, this, [this]() {
    emit linkClosed(QStringLiteral("WebSocket 已断开：%1").arg(ws_.errorString()));
  });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  connect(&ws_, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
    if (!ws_.isValid())
      emit linkClosed(QStringLiteral("WebSocket 错误：%1").arg(ws_.errorString()));
  });
#else
  // Qt 6.4（apt noble）：errorOccurred 尚未引入，用旧 error 信号（等价语义）
  connect(&ws_, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this,
          [this](QAbstractSocket::SocketError) {
            if (!ws_.isValid())
              emit linkClosed(QStringLiteral("WebSocket 错误：%1").arg(ws_.errorString()));
          });
#endif
}

void SidecarClient::connectTo(const QString& host, quint16 port, quint16 http_port) {
  host_ = host;
  port_ = port;
  http_port_ = http_port == 0 ? port : http_port;
  hello_version_.clear();
  hello_caps_ = 0;
  proto_ = 0;
  ws_.open(QUrl(QStringLiteral("ws://%1:%2/api/v1/ws").arg(host).arg(port)));
}

void SidecarClient::disconnectFromSidecar() { ws_.close(); }

quint64 SidecarClient::nextCommandId() { return ++id_seq_; }

void SidecarClient::setFreqHz(quint64 hz) {
  if (!ws_.isValid()) return;
  const QString id = QStringLiteral("c%1").arg(nextCommandId());
  QJsonObject params;
  params.insert(QStringLiteral("freq"), static_cast<double>(hz));
  params.insert(QStringLiteral("receiver"), 0);
  ws_.sendTextMessage(QString::fromUtf8(
      sidecarCommandEnvelope(id, QStringLiteral("set_freq"), params)));
}

void SidecarClient::setPtt(bool on) {
  if (!ws_.isValid()) return;
  const QString id = QStringLiteral("c%1").arg(nextCommandId());
  QJsonObject params;
  params.insert(QStringLiteral("state"), on);
  ws_.sendTextMessage(QString::fromUtf8(
      sidecarCommandEnvelope(id, QStringLiteral("ptt"), params)));
}

void SidecarClient::fetchState(int timeout_ms) {
  if (http_port_ == 0) return;
  QNetworkRequest req{
      QUrl(QStringLiteral("http://%1:%2/api/v1/state").arg(host_).arg(http_port_))};
  req.setTransferTimeout(timeout_ms);
  auto* reply = nam_.get(req);
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
      SidecarStateSnapshot s;
      s.reason = QStringLiteral("state 拉取失败：%1").arg(reply->errorString());
      emit stateFetched(s);
      return;
    }
    emit stateFetched(parseSidecarState(reply->readAll()));
  });
}

void SidecarClient::onText(const QString& text) {
  const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
  if (!doc.isObject()) return;
  const QJsonObject o = doc.object();
  const QString type = o.value(QStringLiteral("type")).toString();
  if (type == QLatin1String("hello")) {
    hello_version_ = o.value(QStringLiteral("version")).toString();
    proto_ = o.value(QStringLiteral("proto")).toInt();
    hello_caps_ = o.value(QStringLiteral("capabilities")).toArray().size();
    emit helloReceived(hello_version_, proto_, hello_caps_);
    return;
  }
  // 命令响应：带 id 才关联得回（响应对象本身可能没有 type 字段）
  if (o.contains(QLatin1String("id")) && o.contains(QLatin1String("ok"))) {
    const SidecarReply r = parseSidecarReply(text.toUtf8(),
                                             o.value(QStringLiteral("id")).toString());
    emit commandReply(o.value(QStringLiteral("id")).toString(), r.ok, r.status, r.result);
    return;
  }
}

}  // namespace radio::engine
