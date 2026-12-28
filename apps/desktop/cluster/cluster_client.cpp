// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/cluster_client.cpp
#include "cluster/cluster_client.h"

#include <QDateTime>
#include <QRegularExpression>

namespace radio::cluster {
namespace {
constexpr int kLoginPromptTimeoutMs = 2500;
constexpr int kBackoffStepS = 5;
constexpr int kBackoffMaxS = 60;
}  // namespace

ClusterClient::ClusterClient(QObject* parent) : QObject(parent) {
  connect(&sock_, &QTcpSocket::readyRead, this, &ClusterClient::onReadyRead);
  connect(&sock_, &QTcpSocket::disconnected, this, &ClusterClient::onDisconnected);
  connect(&sock_, &QTcpSocket::errorOccurred, this, &ClusterClient::onErrorOccurred);
  connect(&sock_, &QTcpSocket::connected, this, [this] {
    emit connectionChanged(true);
    awaiting_login_ = true;
    // 多数集群连接后即送 "login:"；若 2.5s 内没识别到提示则主动送呼号，
    // 兼容"要一个空行才接受呼号"与"直接接受呼号"两种实现。
    login_timer_.start(kLoginPromptTimeoutMs);
  });
  login_timer_.setSingleShot(true);
  connect(&login_timer_, &QTimer::timeout, this, [this] {
    if (awaiting_login_ && sock_.state() == QAbstractSocket::ConnectedState) {
      const QByteArray call =
          (mycall_.isEmpty() ? QStringLiteral("anonymous") : mycall_).toUtf8();
      sock_.write(call + "\r" + call + "\r");
      awaiting_login_ = false;
    }
  });
  reconnect_timer_.setSingleShot(true);
  connect(&reconnect_timer_, &QTimer::timeout, this,
          &ClusterClient::onReconnectTimer);
}

bool ClusterClient::connected() const {
  return sock_.state() == QAbstractSocket::ConnectedState;
}

void ClusterClient::start(const QString& host, quint16 port,
                          const QString& mycall) {
  host_ = host;
  port_ = port;
  mycall_ = mycall;
  want_ = true;
  backoff_s_ = kBackoffStepS;
  rx_.clear();
  awaiting_login_ = true;
  sock_.abort();
  sock_.connectToHost(host_, port_);
}

void ClusterClient::stop() {
  want_ = false;
  reconnect_timer_.stop();
  login_timer_.stop();
  awaiting_login_ = false;
  if (sock_.state() != QAbstractSocket::UnconnectedState) {
    disconnect(&sock_, &QTcpSocket::disconnected, this,
               &ClusterClient::onDisconnected);
    sock_.disconnectFromHost();
    connect(&sock_, &QTcpSocket::disconnected, this,
            &ClusterClient::onDisconnected);
  }
  emit connectionChanged(false);
}

void ClusterClient::onReadyRead() {
  rx_ += sock_.readAll();
  int nl;
  while ((nl = rx_.indexOf('\n')) >= 0) {
    QByteArray raw = rx_.left(nl);
    rx_.remove(0, nl + 1);
    if (raw.endsWith('\r')) raw.chop(1);
    handleLine(QString::fromUtf8(raw));
  }
}

void ClusterClient::handleLine(const QString& line) {
  static const QRegularExpression loginRe(
      QStringLiteral("(login|user|callsign|your callsign|enter)\\s*:?\\s*$"),
      QRegularExpression::CaseInsensitiveOption);
  if (awaiting_login_ && (line.contains(QStringLiteral("login"), Qt::CaseInsensitive) ||
                          line.contains(QStringLiteral("user"), Qt::CaseInsensitive) ||
                          loginRe.match(line).hasMatch())) {
    sock_.write((mycall_.isEmpty() ? QStringLiteral("anonymous") : mycall_)
                    .toUtf8() + "\r");
    awaiting_login_ = false;
    login_timer_.stop();
    return;
  }
  if (const auto spot = parseSpot(line)) {
    DxSpot s = *spot;
    s.received_epoch_ms = QDateTime::currentMSecsSinceEpoch();
    spots_.prepend(s);
    trim_();
    emit spotReceived(s);
  }
}

void ClusterClient::onDisconnected() {
  emit connectionChanged(false);
  if (!want_) return;  // 手动断开不重连
  login_timer_.stop();
  awaiting_login_ = false;
  reconnect_timer_.start(backoff_s_ * 1000);
  backoff_s_ = qMin(backoff_s_ * 2, kBackoffMaxS);
}

void ClusterClient::onErrorOccurred() {
  last_err_ = sock_.errorString();
  // errorOccurred 后通常紧跟 disconnected；这里只记录，重连交给 disconnected。
}

void ClusterClient::onReconnectTimer() {
  if (!want_) return;
  awaiting_login_ = true;
  rx_.clear();
  sock_.abort();
  sock_.connectToHost(host_, port_);
}

}  // namespace radio::cluster
