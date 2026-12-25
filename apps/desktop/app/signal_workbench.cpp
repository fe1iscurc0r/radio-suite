// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/signal_workbench.cpp
#include "app/i18n.h"
#include "app/signal_workbench.h"

#include "app/constellation_widget.h"
#include "app/iq_live_feed.h"
#include "app/touch_dialog.h"
#include "dsp/digital_signal.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "ui_common/app_settings.h"

namespace radio::app {

SignalWorkbench::SignalWorkbench(QWidget* parent) : QDialog(parent) {
  setWindowTitle("数字信号工作台 — BPSK/QPSK");
  setMinimumSize(760, 560);
  auto* root = new QVBoxLayout(this);

  // 源选择：合成信号（原口径）或 实时 IQ（设置里的 iq/source）
  auto* source_row = new QHBoxLayout();
  source_kind_ = new QComboBox(this);
  source_kind_->setObjectName("sourceKind");
  source_kind_->addItem("合成信号", 0);
  source_kind_->addItem("实时 IQ 源（设置 iq/source）", 1);
  source_row->addWidget(new QLabel("源", this));
  source_row->addWidget(source_kind_, 1);
  source_row->addStretch(1);
  root->addLayout(source_row);

  auto* controls = new QHBoxLayout();
  auto* form = new QFormLayout();
  modulation_ = new QComboBox(this);
  modulation_->addItem("QPSK（四相）");
  modulation_->addItem("BPSK（两相）");
  modulation_->setObjectName("modulation");
  sample_rate_ = new QSpinBox(this);
  sample_rate_->setObjectName("sampleRate");
  sample_rate_->setRange(8000, 3000000);
  sample_rate_->setValue(48000);
  sample_rate_->setSuffix(" Hz");
  samples_per_symbol_ = new QSpinBox(this);
  samples_per_symbol_->setObjectName("samplesPerSymbol");
  samples_per_symbol_->setRange(2, 64);
  samples_per_symbol_->setValue(8);
  samples_per_symbol_->setSuffix(" samp");
  snr_ = new QSpinBox(this);
  snr_->setObjectName("snr");
  snr_->setRange(-5, 40);
  snr_->setValue(30);
  snr_->setSuffix(" dB");
  carrier_offset_ = new QSpinBox(this);
  carrier_offset_->setObjectName("carrierOffset");
  carrier_offset_->setRange(-5000, 5000);
  carrier_offset_->setValue(1000);
  carrier_offset_->setSuffix(" Hz");
  form->addRow("调制", modulation_);
  form->addRow("采样率", sample_rate_);
  form->addRow("每符号采样", samples_per_symbol_);
  form->addRow("输入 SNR", snr_);
  form->addRow("载频频偏", carrier_offset_);
  controls->addLayout(form);
  regenerate_button_ = new QPushButton("重新生成", this);
  regenerate_button_->setObjectName("regenerate");
  controls->addWidget(regenerate_button_);
  controls->addStretch(1);
  root->addLayout(controls);

  auto* body = new QHBoxLayout();
  constellation_ = new ConstellationWidget(this);
  constellation_->setObjectName("constellation");
  body->addWidget(constellation_, 1);
  auto* readouts = new QVBoxLayout();
  lock_label_ = new QLabel(this);
  quality_label_ = new QLabel(this);
  snr_label_ = new QLabel(this);
  offset_label_ = new QLabel(this);
  evm_label_ = new QLabel(this);
  phase_label_ = new QLabel(this);
  for (auto* label : {lock_label_, quality_label_, snr_label_, offset_label_, evm_label_,
                      phase_label_}) {
    label->setStyleSheet("font-size: 14px; padding: 4px;");
    readouts->addWidget(label);
  }
  readouts->addStretch(1);
  body->addLayout(readouts);
  root->addLayout(body, 1);

  connect(regenerate_button_, &QPushButton::clicked, this, &SignalWorkbench::regenerate);
  connect(modulation_, &QComboBox::currentIndexChanged, this, [this] {
    if (source_kind_->currentIndex() == 1) setLive(true);  // 换制式后立刻重分析
    else regenerate();
  });
  connect(source_kind_, &QComboBox::currentIndexChanged, this, [this](int idx) {
    if (idx == 1) setLive(true); else setLive(false);
  });
  regenerate();
  // 同 scanner_workbench：本工作台有星座/眼图两块画布加一排控件，
  // 手机横屏 843x376dp 下不套 fitDialog 必然出屏，且没有关闭入口。
  radio::app::touch::fitDialog(this);
}

SignalWorkbench::~SignalWorkbench() = default;

void SignalWorkbench::setLive(bool on) {
  if (!on) {
    if (feed_) feed_->stop();
    regenerate_button_->setEnabled(true);
    sample_rate_->setEnabled(true);
    samples_per_symbol_->setEnabled(true);
    snr_->setEnabled(true);
    carrier_offset_->setEnabled(true);
    setWindowTitle("数字信号工作台 — BPSK/QPSK");
    return;
  }
  std::string err;
  if (!feed_) {
    feed_ = std::make_unique<IqLiveFeed>(this);
    connect(feed_.get(), &IqLiveFeed::windowReady, this, [this] {
      if (feed_->window().empty()) return;
      const double fs = feed_->sampleRate();
      // 实时下采样率由源决定；每符号采样取最接近的整数（至少 2）
      const int sps = fs > 0.0
                          ? std::max(2, static_cast<int>(std::lround(fs / 6000.0)))
                          : samples_per_symbol_->value();
      analyze(feed_->window(), fs, sps);
    });
  }
  const QSettings st = radio::ui::appSettings();
  std::string open_err;
  auto source = createIqSourceFromSpec(st.value("iq/source").toString(), 0.0, 0, &open_err);
  if (!source) {
    source_kind_->setCurrentIndex(0);
    setWindowTitle(QString(radio::app::I18n::t("数字信号工作台 — 实时源不可用：%1"))
                       .arg(QString::fromStdString(open_err)));
    return;
  }
  feed_->setSource(std::move(source));
  if (!feed_->start(&err, 4096, 33)) {
    source_kind_->setCurrentIndex(0);
    setWindowTitle(QString(radio::app::I18n::t("数字信号工作台 — 实时启动失败：%1"))
                       .arg(QString::fromStdString(err)));
    return;
  }
  // 合成参数在实时下无意义，禁用而不是悄悄参与计算
  regenerate_button_->setEnabled(false);
  sample_rate_->setEnabled(false);
  samples_per_symbol_->setEnabled(false);
  snr_->setEnabled(false);
  carrier_offset_->setEnabled(false);
  setWindowTitle(QString(radio::app::I18n::t("数字信号工作台 — 实时 %1 MS/s")).arg(feed_->sampleRate() / 1e6, 0, 'f', 3));
}

void SignalWorkbench::regenerate() {
  using radio::dsp::DigitalModulation;
  const auto modulation = modulation_->currentIndex() == 0 ? DigitalModulation::Qpsk
                                                            : DigitalModulation::Bpsk;
  const auto samples = radio::dsp::generateDigitalSignal(
      modulation, sample_rate_->value(), samples_per_symbol_->value(), 256, snr_->value(),
      carrier_offset_->value(), 0.37, 7);
  analyze(samples, sample_rate_->value(), samples_per_symbol_->value());
}

// 合成与实时共用的分析+读数
void SignalWorkbench::analyze(const std::vector<std::complex<float>>& samples,
                              double sample_rate, int samples_per_symbol) {
  using radio::dsp::DigitalModulation;
  const auto modulation = modulation_->currentIndex() == 0 ? DigitalModulation::Qpsk
                                                            : DigitalModulation::Bpsk;
  if (samples.empty() || sample_rate <= 0.0 || samples_per_symbol < 1) return;
  quality_ = radio::dsp::analyzeDigitalSignal(samples, sample_rate, modulation,
                                              samples_per_symbol);
  constellation_->setModulation(modulation);
  constellation_->setResult(quality_);
  lock_label_->setText(quality_.locked ? "锁定：LOCK" : "搜索：SEARCH");
  quality_label_->setText(QString(radio::app::I18n::t("质量分：%1 / 100")).arg(quality_.quality, 0, 'f', 1));
  snr_label_->setText(QString("SNR：%1 dB").arg(quality_.snr_db, 0, 'f', 1));
  offset_label_->setText(QString(radio::app::I18n::t("频偏：%1 Hz")).arg(quality_.carrier_offset_hz, 0, 'f', 1));
  evm_label_->setText(QString("EVM：%1 %").arg(quality_.evm_percent, 0, 'f', 1));
  phase_label_->setText(QString(radio::app::I18n::t("相位误差 RMS：%1°")).arg(quality_.phase_error_rms_deg, 0, 'f', 1));
}

}  // namespace radio::app
