// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scanner_workbench.cpp
#include "app/scanner_workbench.h"

#include "app/iq_live_feed.h"
#include "dsp/iq_scanner.h"
#include "iq/iq_file_source.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <complex>
#include <cstdint>
#include <sstream>
#include <vector>

#include "ui_common/app_settings.h"

namespace radio::app {
namespace {

std::vector<radio::dsp::ScanChannel> parseChannels(const QString& text) {
  std::vector<radio::dsp::ScanChannel> out;
  std::istringstream stream(text.toStdString());
  std::string line;
  while (std::getline(stream, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream row(line);
    std::string name;
    uint64_t hz = 0;
    double bw = 0.0;
    if (!(row >> name >> hz >> bw) || bw <= 0.0) continue;
    out.push_back({name, hz, bw});
  }
  return out;
}

}  // namespace

ScannerWorkbench::ScannerWorkbench(QWidget* parent) : QDialog(parent) {
  setWindowTitle("IQ 信道扫描器 — WO-276 P5");
  setMinimumSize(820, 520);
  auto* root = new QVBoxLayout(this);

  // 源选择：文件回放 或 实时（设置里的 iq/source，rtl_tcp / 文件循环）
  auto* source_row = new QHBoxLayout();
  source_kind_ = new QComboBox(this);
  source_kind_->setObjectName("sourceKind");
  source_kind_->addItem("IQ 文件", 0);
  source_kind_->addItem("实时源（设置 iq/source）", 1);
  live_ = new QCheckBox("连续扫描", this);
  live_->setObjectName("liveScan");
  interval_ = new QSpinBox(this);
  interval_->setObjectName("scanInterval");
  interval_->setRange(200, 10000);
  interval_->setSingleStep(100);
  interval_->setValue(1000);
  interval_->setSuffix(" ms");
  source_row->addWidget(new QLabel("源", this));
  source_row->addWidget(source_kind_, 1);
  source_row->addWidget(live_);
  source_row->addWidget(new QLabel("间隔", this));
  source_row->addWidget(interval_);
  root->addLayout(source_row);

  auto* file_row = new QHBoxLayout();
  file_path_ = new QLineEdit(this);
  file_path_->setObjectName("filePath");
  file_path_->setPlaceholderText("选择 .cu8 / .cs8 / .ci16 / .cf32 / .sigmf-data / .wav");
  browse_button_ = new QPushButton("浏览…", this);
  scan_button_ = new QPushButton("扫描", this);
  scan_button_->setObjectName("scan");
  file_row->addWidget(file_path_, 1);
  file_row->addWidget(browse_button_);
  file_row->addWidget(scan_button_);
  root->addLayout(file_row);

  auto* params = new QFormLayout();
  sample_rate_ = new QSpinBox(this);
  sample_rate_->setObjectName("sampleRate");
  sample_rate_->setRange(8000, 30000000);
  sample_rate_->setValue(2400000);
  sample_rate_->setSuffix(" Hz");
  center_mhz_ = new QDoubleSpinBox(this);
  center_mhz_->setObjectName("centerMhz");
  center_mhz_->setRange(0.001, 1000000.0);
  center_mhz_->setDecimals(6);
  center_mhz_->setValue(100.0);
  center_mhz_->setSuffix(" MHz");
  params->addRow("采样率", sample_rate_);
  params->addRow("捕获中心", center_mhz_);
  root->addLayout(params);

  channels_ = new QPlainTextEdit(this);
  channels_->setObjectName("channels");
  channels_->setPlaceholderText("每行：名称 中心频率Hz 带宽Hz");
  channels_->setPlainText(
      "# 预设信道（可编辑）\n"
      "A 99700000 50000\n"
      "B 100500000 50000\n"
      "empty 100200000 50000\n"
      "outside 102000000 50000\n");
  channels_->setMaximumHeight(120);
  root->addWidget(new QLabel("预设信道", this));
  root->addWidget(channels_);

  results_ = new QTableWidget(this);
  results_->setObjectName("results");
  results_->setColumnCount(6);
  results_->setHorizontalHeaderLabels({"信道", "中心 MHz", "带宽 kHz", "功率 dB", "SNR dB", "峰值偏移 kHz"});
  results_->horizontalHeader()->setStretchLastSection(true);
  root->addWidget(results_, 1);

  connect(browse_button_, &QPushButton::clicked, this, &ScannerWorkbench::browse);
  connect(scan_button_, &QPushButton::clicked, this, &ScannerWorkbench::scan);
  connect(live_, &QCheckBox::toggled, this, &ScannerWorkbench::setLive);
  connect(source_kind_, &QComboBox::currentIndexChanged, this, [this] {
    // 切回文件源就停实时（不悄悄留着定时器跑）
    if (source_kind_->currentIndex() != 1) setLive(false);
    live_->setEnabled(source_kind_->currentIndex() == 1);
    interval_->setEnabled(source_kind_->currentIndex() == 1 && live_->isChecked());
  });
  live_->setEnabled(false);
  interval_->setEnabled(false);
}

ScannerWorkbench::~ScannerWorkbench() = default;

void ScannerWorkbench::setLive(bool on) {
  if (source_kind_->currentIndex() != 1) on = false;
  interval_->setEnabled(on);
  if (!on) {
    if (feed_) feed_->stop();
    scan_button_->setEnabled(true);
    return;
  }
  std::string err;
  if (!feed_) {
    feed_ = std::make_unique<IqLiveFeed>(this);
    connect(feed_.get(), &IqLiveFeed::windowReady, this, [this] {
      if (feed_->window().empty()) return;
      runScan(feed_->window(), feed_->sampleRate(), feed_->centerFrequency());
    });
  }
  const QSettings st = radio::ui::appSettings();
  const QString spec = st.value("iq/source").toString();
  std::string open_err;
  auto source = createIqSourceFromSpec(
      spec, sample_rate_->value() > 0 ? sample_rate_->value() : 0.0,
      static_cast<uint64_t>(center_mhz_->value() * 1e6), &open_err);
  if (!source) {
    live_->setChecked(false);
    results_->setRowCount(0);
    setWindowTitle(QString("IQ 信道扫描器 — 实时源打不开：%1")
                       .arg(QString::fromStdString(open_err)));
    return;
  }
  feed_->setSource(std::move(source));
  if (!feed_->start(&err, 4096, std::max(33, interval_->value()))) {
    live_->setChecked(false);
    setWindowTitle(QString("IQ 信道扫描器 — 实时启动失败：%1")
                       .arg(QString::fromStdString(err)));
    return;
  }
  scan_button_->setEnabled(false);
  setWindowTitle(QString("IQ 信道扫描器 — 实时扫描中（%1 MS/s）")
                     .arg(feed_->sampleRate() / 1e6, 0, 'f', 3));
}

void ScannerWorkbench::browse() {
  const QString path = QFileDialog::getOpenFileName(
      this, "选择 IQ 文件", {}, "IQ 文件 (*.cu8 *.cs8 *.ci16 *.cu16 *.cf32 *.sigmf-data *.wav);;所有文件 (*)");
  if (!path.isEmpty()) file_path_->setText(path);
}

void ScannerWorkbench::scan() {
  if (live_->isChecked()) return;  // 连续扫描中不抢手动一拍
  const auto channels = parseChannels(channels_->toPlainText());
  if (channels.empty()) return;
  radio::iq::IqFileSource source(file_path_->text().toStdString());
  source.setSampleRate(sample_rate_->value());
  source.setCenterFrequency(static_cast<uint64_t>(center_mhz_->value() * 1e6));
  std::string error;
  if (!source.open(&error)) {
    results_->setRowCount(0);
    return;
  }
  std::vector<std::complex<float>> samples;
  radio::iq::IqBlock block;
  while (samples.size() < 4096 && source.readBlock(block))
    samples.insert(samples.end(), block.samples.begin(), block.samples.end());
  if (samples.size() > 4096) samples.resize(4096);
  runScan(samples, source.sampleRate(), source.centerFrequency());
}

// 文件与实时共用的分析+填表：唯一区别是样本从哪儿来
void ScannerWorkbench::runScan(const std::vector<std::complex<float>>& samples,
                               double sample_rate, uint64_t center_hz) {
  const auto channels = parseChannels(channels_->toPlainText());
  if (channels.empty() || samples.empty() || sample_rate <= 0.0) return;
  const auto found = radio::dsp::scanIqChannels(samples, sample_rate, center_hz, channels);
  results_->setRowCount(static_cast<int>(found.size()));
  for (size_t i = 0; i < found.size(); ++i) {
    const auto& r = found[i];
    const auto set = [this, i](int col, const QString& text) {
      results_->setItem(static_cast<int>(i), col, new QTableWidgetItem(text));
    };
    set(0, QString::fromStdString(r.channel.name) + (r.detected ? " ✓" : ""));
    set(1, QString::number(r.channel.center_hz / 1e6, 'f', 6));
    set(2, QString::number(r.channel.bandwidth_hz / 1e3, 'f', 1));
    set(3, r.in_band ? QString::number(r.power_db, 'f', 1) : "—");
    set(4, r.in_band ? QString::number(r.snr_db, 'f', 1) : "—");
    set(5, r.in_band ? QString::number(r.peak_offset_hz / 1e3, 'f', 1) : "—");
  }
}

}  // namespace radio::app
