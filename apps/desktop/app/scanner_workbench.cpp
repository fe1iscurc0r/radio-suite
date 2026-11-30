// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scanner_workbench.cpp
#include "app/scanner_workbench.h"

#include "dsp/iq_scanner.h"
#include "iq/iq_file_source.h"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <complex>
#include <cstdint>
#include <sstream>
#include <vector>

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
}

void ScannerWorkbench::browse() {
  const QString path = QFileDialog::getOpenFileName(
      this, "选择 IQ 文件", {}, "IQ 文件 (*.cu8 *.cs8 *.ci16 *.cu16 *.cf32 *.sigmf-data *.wav);;所有文件 (*)");
  if (!path.isEmpty()) file_path_->setText(path);
}

void ScannerWorkbench::scan() {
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
  const auto found = radio::dsp::scanIqChannels(samples, source.sampleRate(),
                                                source.centerFrequency(), channels);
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
