// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/signal_workbench.h — 数字信号工作台（WO-276 P4）
#pragma once

#include <QDialog>

#include <complex>
#include <memory>
#include <vector>

#include "dsp/signal_quality.h"

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace radio::app {

class ConstellationWidget;
class IqLiveFeed;

class SignalWorkbench : public QDialog {
 public:
  explicit SignalWorkbench(QWidget* parent = nullptr);
  ~SignalWorkbench() override;  // feed_ 前向声明，析构必须在 .cpp 里可见

  const radio::dsp::SignalQuality& quality() const { return quality_; }

 private:
  void regenerate();
  void setLive(bool on);
  // 合成与实时共用的分析+读数：唯一区别是样本从哪儿来
  void analyze(const std::vector<std::complex<float>>& samples, double sample_rate,
               int samples_per_symbol);

  QComboBox* source_kind_ = nullptr;
  QComboBox* modulation_ = nullptr;
  QSpinBox* sample_rate_ = nullptr;
  QSpinBox* samples_per_symbol_ = nullptr;
  QSpinBox* snr_ = nullptr;
  QSpinBox* carrier_offset_ = nullptr;
  QPushButton* regenerate_button_ = nullptr;
  ConstellationWidget* constellation_ = nullptr;
  QLabel* lock_label_ = nullptr;
  QLabel* quality_label_ = nullptr;
  QLabel* snr_label_ = nullptr;
  QLabel* offset_label_ = nullptr;
  QLabel* evm_label_ = nullptr;
  QLabel* phase_label_ = nullptr;
  std::unique_ptr<IqLiveFeed> feed_;
  radio::dsp::SignalQuality quality_;
};

}  // namespace radio::app
