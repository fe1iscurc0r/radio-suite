// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/signal_workbench.h — 数字信号工作台（WO-276 P4）
#pragma once

#include <QDialog>

#include "dsp/signal_quality.h"

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace radio::app {

class ConstellationWidget;

class SignalWorkbench : public QDialog {
 public:
  explicit SignalWorkbench(QWidget* parent = nullptr);

  const radio::dsp::SignalQuality& quality() const { return quality_; }

 private:
  void regenerate();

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
  radio::dsp::SignalQuality quality_;
};

}  // namespace radio::app
