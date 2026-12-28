// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/cluster_client.h — DX Cluster telnet 客户端（Qt Network）
//
// 连标准 7300 端口，登录横幅（"login:"/"user:" 提示则送本台呼号，多数集群
// 匿名也可；发送后带一个空行兼容要回车的实现）。收到的每一行喂 parseSpot，
// 命中即入环形缓冲并 emit spotReceived。断线指数退避重连（5s→60s 封顶），
// stop() 手动断开不重连。零外部依赖，单测用本地 QTcpServer 假集群。
#pragma once

#include <QList>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include "cluster/dx_spot.h"

namespace radio::cluster {

class ClusterClient : public QObject {
  Q_OBJECT
 public:
  explicit ClusterClient(QObject* parent = nullptr);

  // 循环缓冲容量（默认 200 条，够 band-map/问数用）。
  void setCapacity(int n) { capacity_ = qMax(1, n); trim_(); }

  // 连到 host:port，mycall 用于登录提示（空=anonymous）。
  void start(const QString& host, quint16 port, const QString& mycall);
  void stop();

  bool connected() const;
  // 最新在前。
  const QList<DxSpot>& spots() const { return spots_; }
  QString lastError() const { return last_err_; }

 signals:
  void spotReceived(const radio::cluster::DxSpot& spot);
  void connectionChanged(bool up);

 private slots:
  void onReadyRead();
  void onDisconnected();
  void onErrorOccurred();
  void onReconnectTimer();

 private:
  void handleLine(const QString& line);
  void trim_() {
    while (spots_.size() > capacity_) spots_.removeLast();
  }

  QTcpSocket sock_;
  QByteArray rx_;                       // 行缓冲
  QString host_, mycall_;
  quint16 port_ = 0;
  bool want_ = false;                   // true=保持连接（自动重连）
  bool awaiting_login_ = false;         // 等 login 提示（超时后自动送）
  QTimer login_timer_, reconnect_timer_;
  int backoff_s_ = 5;
  int capacity_ = 200;
  QList<DxSpot> spots_;                 // 最新在前
  QString last_err_;
};

}  // namespace radio::cluster
