// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/pota_client.h — POTA 点报抓取（api.pota.app/spot/activator）
//
// 复用 DxSpot 结构（与 DX Cluster 同一总线格式）。解析为纯函数（零网络单测）；
// PotaClient 定时轮询（默认 60s，POTA 侧本身约 30s 刷新），失败静默保留上次
// 结果并 emit 状态。band-map 消费合并后的 cluster+pota 点报。
#pragma once

#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>

#include "cluster/dx_spot.h"

namespace radio::cluster {

// 纯解析：/spot/activator 的 JSON 数组 → DxSpot（最新在前由调用方排序）。
// 非点报/缺字段条目跳过。source 记入 comment 尾（"via POTA/RBN"）。
QList<DxSpot> parsePotaSpots(const QByteArray& json);

class PotaClient : public QObject {
  Q_OBJECT
 public:
  explicit PotaClient(QObject* parent = nullptr);

  void start(int interval_ms = 60000);
  void stop();
  bool running() const { return timer_.isActive(); }
  const QList<DxSpot>& spots() const { return spots_; }

 signals:
  void spotsUpdated(const QList<DxSpot>& spots);
  void statusMessage(const QString& msg, bool error);

 private:
  void refresh();

  QNetworkAccessManager nam_;
  QTimer timer_;
  QList<DxSpot> spots_;
};

}  // namespace radio::cluster
