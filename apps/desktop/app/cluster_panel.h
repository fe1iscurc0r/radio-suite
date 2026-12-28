// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/cluster_panel.h — 集群 band-map 面板（DX Cluster + POTA）
//
// 独立窗口面板（同 AprsPanel 形态）。数据来源：
//   · DX Cluster telnet（settings: cluster_host/cluster_port/cluster_call，未配不连）
//   · POTA api.pota.app/spot/activator（60s 轮询，开面板即拉；RBN 经 POTA 转源）
// 双击一行 → spotActivated(hz, call, mode)，主窗负责调谐与预填。零数据时给
// 明确降级提示（对齐看板面板口径）。
#pragma once

#include <QWidget>

class QComboBox;
class QLabel;
class QTableWidget;

namespace radio::cluster {
class ClusterClient;
class PotaClient;
}  // namespace radio::cluster

namespace radio::app {

class ClusterPanel : public QWidget {
  Q_OBJECT
 public:
  explicit ClusterPanel(QWidget* parent = nullptr);
  ~ClusterPanel() override;

  void start();  // 开面板：POTA 轮询起 + （配置了才）集群连接
  void stop();   // 关面板：全部停（不留后台流量）

 signals:
  void statusMessage(const QString& msg, bool error);
  void spotActivated(quint64 hz, const QString& call, const QString& mode);

 private slots:
  void refresh();
  void onRowActivated();

 private:
  radio::cluster::ClusterClient* cluster_ = nullptr;
  radio::cluster::PotaClient* pota_ = nullptr;
  QTableWidget* table_ = nullptr;
  QComboBox* band_filter_ = nullptr;
  QLabel* status_ = nullptr;
};

}  // namespace radio::app
