// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/cluster_panel.cpp
#include "app/cluster_panel.h"

#include <QComboBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

#include "app/i18n.h"
#include "cluster/band_map.h"
#include "cluster/cluster_client.h"
#include "cluster/pota_client.h"
#include "ui_common/app_settings.h"

namespace radio::app {

ClusterPanel::ClusterPanel(QWidget* parent) : QWidget(parent) {
  auto* root = new QVBoxLayout(this);

  auto* head = new QHBoxLayout();
  head->addWidget(new QLabel(radio::app::I18n::t("波段"), this));
  band_filter_ = new QComboBox(this);
  band_filter_->addItem(radio::app::I18n::t("全部"));
  head->addWidget(band_filter_);
  auto* reload = new QPushButton(radio::app::I18n::t("刷新"), this);
  connect(reload, &QPushButton::clicked, this, &ClusterPanel::refresh);
  head->addWidget(reload);
  head->addStretch();
  root->addLayout(head);

  table_ = new QTableWidget(0, 5, this);
  table_->setHorizontalHeaderLabels(
      {QStringLiteral("UTC"), QStringLiteral("kHz"), QStringLiteral("DX"),
       QStringLiteral("BY"), QStringLiteral("info")});
  table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
  table_->verticalHeader()->setVisible(false);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  connect(table_, &QTableWidget::itemDoubleClicked, this,
          &ClusterPanel::onRowActivated);
  connect(table_, &QTableWidget::activated, this, &ClusterPanel::onRowActivated);
  root->addWidget(table_, 1);

  status_ = new QLabel(radio::app::I18n::t("未启动"), this);
  root->addWidget(status_);

  connect(band_filter_, &QComboBox::currentTextChanged, this,
          [this](const QString&) { refresh(); });

  cluster_ = new radio::cluster::ClusterClient(this);
  pota_ = new radio::cluster::PotaClient(this);
  connect(cluster_, &radio::cluster::ClusterClient::spotReceived, this,
          [this](const radio::cluster::DxSpot&) { refresh(); });
  connect(cluster_, &radio::cluster::ClusterClient::connectionChanged, this,
          [this](bool up) {
            status_->setText(up ? radio::app::I18n::t("集群在线")
                                : radio::app::I18n::t("集群离线"));
            refresh();
          });
  connect(pota_, &radio::cluster::PotaClient::spotsUpdated, this,
          [this](const QList<radio::cluster::DxSpot>&) { refresh(); });
  connect(pota_, &radio::cluster::PotaClient::statusMessage, this,
          [this](const QString& m, bool err) {
            status_->setText(m);
            emit statusMessage(m, err);
          });
}

ClusterPanel::~ClusterPanel() = default;

void ClusterPanel::start() {
  // POTA 是公开 HTTP，开面板即拉；DX Cluster 要用户配了 host 才连 telnet。
  if (!pota_->running()) pota_->start(60000);
  QSettings st = radio::ui::appSettings();
  const QString host = st.value(QStringLiteral("cluster_host")).toString();
  if (!host.isEmpty() && !cluster_->connected()) {
    const quint16 port =
        static_cast<quint16>(st.value("cluster_port", 7300).toUInt());
    cluster_->start(host, port ? port : 7300,
                    st.value(QStringLiteral("cluster_call")).toString());
  }
  refresh();
}

void ClusterPanel::stop() {
  pota_->stop();
  cluster_->stop();
}

void ClusterPanel::refresh() {
  using namespace radio::cluster;
  const auto merged =
      mergeSpots({cluster_->spots(), pota_->spots()});

  // 波段下拉：保留当前选择，重建列表（只列真实出现的波段）。
  const QString cur = band_filter_->currentText();
  QStringList bands;
  for (const auto& s : merged) {
    const QString b = spotBand(s);
    if (!b.isEmpty() && !bands.contains(b)) bands << b;
  }
  std::sort(bands.begin(), bands.end());
  band_filter_->blockSignals(true);
  band_filter_->clear();
  band_filter_->addItem(radio::app::I18n::t("全部"));
  band_filter_->addItems(bands);
  const int idx = band_filter_->findText(cur);
  band_filter_->setCurrentIndex(idx >= 0 ? idx : 0);
  band_filter_->blockSignals(false);

  const QString want = band_filter_->currentIndex() <= 0
                           ? QString()
                           : band_filter_->currentText();
  const auto shown = filterSpots(merged, want,
                                 QDateTime::currentMSecsSinceEpoch(), -1);
  table_->setRowCount(static_cast<int>(shown.size()));
  for (int r = 0; r < static_cast<int>(shown.size()); ++r) {
    const DxSpot& s = shown[static_cast<size_t>(r)];
    const QString hhmm =
        s.hour >= 0
            ? QStringLiteral("%1:%2")
                  .arg(s.hour, 2, 10, QLatin1Char('0'))
                  .arg(s.minute, 2, 10, QLatin1Char('0'))
            : QStringLiteral("--:--");
    table_->setItem(r, 0, new QTableWidgetItem(hhmm));
    table_->setItem(r, 1, new QTableWidgetItem(
                              QStringLiteral("%1").arg(s.freq_khz, 0, 'f', 1)));
    table_->setItem(r, 2, new QTableWidgetItem(s.spotted));
    table_->setItem(r, 3, new QTableWidgetItem(s.spotter));
    QString info = s.mode;
    if (!s.comment.isEmpty())
      info += (info.isEmpty() ? QString() : QStringLiteral(" ")) + s.comment;
    auto* infoItem = new QTableWidgetItem(info);
    infoItem->setData(Qt::UserRole, static_cast<qulonglong>(s.freq_khz * 1000.0));
    infoItem->setData(Qt::UserRole + 1, s.spotted);
    infoItem->setData(Qt::UserRole + 2, s.mode);
    table_->setItem(r, 4, infoItem);
  }
  status_->setText(shown.isEmpty()
                       ? radio::app::I18n::t("暂无点报（POTA 拉取中或集群未配置）")
                       : QString(radio::app::I18n::t("点报 %1 条 · 双击调谐"))
                             .arg(shown.size()));
}

void ClusterPanel::onRowActivated() {
  auto* item = table_->currentItem();
  if (!item) return;
  const int row = item->row();
  auto* info = table_->item(row, 4);
  if (!info) return;
  const quint64 hz = info->data(Qt::UserRole).toULongLong();
  const QString call = info->data(Qt::UserRole + 1).toString();
  const QString mode = info->data(Qt::UserRole + 2).toString();
  if (hz == 0) return;
  emit spotActivated(hz, call, mode);
}

}  // namespace radio::app
