// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/constellation_widget.h — BPSK/QPSK 星座画布（WO-276 P4）
#pragma once

#include <QWidget>

#include "dsp/signal_quality.h"

namespace radio::app {

class ConstellationWidget : public QWidget {
  Q_OBJECT
 public:
  explicit ConstellationWidget(QWidget* parent = nullptr);

  void setResult(const radio::dsp::SignalQuality& result);
  void setModulation(radio::dsp::DigitalModulation modulation);

  const radio::dsp::SignalQuality& result() const { return result_; }

 protected:
  void paintEvent(QPaintEvent*) override;

 private:
  radio::dsp::SignalQuality result_;
  radio::dsp::DigitalModulation modulation_ = radio::dsp::DigitalModulation::Qpsk;
};

}  // namespace radio::app
