// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/constellation_widget.cpp
#include "app/constellation_widget.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace radio::app {
namespace {

QPointF mapPoint(QPointF centre, double scale, std::complex<float> z) {
  return {centre.x() + static_cast<double>(z.real()) * scale,
          centre.y() - static_cast<double>(z.imag()) * scale};
}

}  // namespace

ConstellationWidget::ConstellationWidget(QWidget* parent) : QWidget(parent) {
  setMinimumSize(360, 360);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  setToolTip("I 为横轴、Q 为纵轴；理想点与实测点同口径归一化");
}

void ConstellationWidget::setResult(const radio::dsp::SignalQuality& result) {
  result_ = result;
  update();
}

void ConstellationWidget::setModulation(radio::dsp::DigitalModulation modulation) {
  modulation_ = modulation;
  update();
}

void ConstellationWidget::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), QColor(0x0d, 0x12, 0x1b));
  const QPointF centre(width() / 2.0, height() / 2.0);
  const double scale = std::min(width(), height()) * 0.36;

  p.setPen(QPen(QColor(0x2b, 0x36, 0x48), 1));
  for (int i = -2; i <= 2; ++i) {
    const double v = static_cast<double>(i) * 0.5;
    p.drawLine(mapPoint(centre, scale, {static_cast<float>(v), -1.5f}),
               mapPoint(centre, scale, {static_cast<float>(v), 1.5f}));
    p.drawLine(mapPoint(centre, scale, {-1.5f, static_cast<float>(v)}),
               mapPoint(centre, scale, {1.5f, static_cast<float>(v)}));
  }
  p.setPen(QPen(QColor(0x6f, 0x7d, 0x90), 1));
  p.drawLine(mapPoint(centre, scale, {-1.5f, 0}), mapPoint(centre, scale, {1.5f, 0}));
  p.drawLine(mapPoint(centre, scale, {0, -1.5f}), mapPoint(centre, scale, {0, 1.5f}));

  std::vector<std::complex<float>> ideals;
  if (modulation_ == radio::dsp::DigitalModulation::Bpsk) {
    ideals = {{-1.0f, 0.0f}, {1.0f, 0.0f}};
  } else {
    constexpr float v = 0.70710678f;
    ideals = {{v, v}, {-v, v}, {-v, -v}, {v, -v}};
  }
  p.setPen(QPen(QColor(0xff, 0xb3, 0x00), 2));
  p.setBrush(Qt::NoBrush);
  for (const auto ideal : ideals) p.drawEllipse(mapPoint(centre, scale, ideal), 7, 7);

  p.setPen(Qt::NoPen);
  for (const auto z : result_.constellation) {
    const QColor c = result_.locked ? QColor(0x4f, 0xd1, 0xff) : QColor(0xff, 0x6b, 0x6b);
    p.setBrush(c);
    p.drawEllipse(mapPoint(centre, scale, z), 2.2, 2.2);
  }

  p.setPen(QColor(0xae, 0xb6, 0xc0));
  p.setFont(QFont(p.font().family(), 9));
  p.drawText(8, 16, result_.locked ? "LOCK" : "SEARCH");
  p.drawText(width() - 20, height() - 10, "I");
  p.drawText(width() / 2 + 6, 14, "Q");
}

}  // namespace radio::app
