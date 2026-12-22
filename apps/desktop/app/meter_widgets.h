// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/meter_widgets.h — 仪表三件套（主信息区，显眼件）
//   SMeterWidget：半圆指针 S 表（S1..S9+60dB，指针平滑）；触摸端自动改细条
//   PoSwrWidget：Po（0-10W 绿）+ SWR（1-6，>3 红区）双横条；触摸端压成一行
//
// 为什么要 compact：半圆表最小 240×108，而手机横屏整屏可用高只有 376dp，
// 一个部件吃掉近 1/3 屏高，频谱就没地方放了（真机实测）。桌面保留半圆表。
#pragma once

#include <QFrame>
#include <QString>

class SMeterWidget : public QFrame {
  Q_OBJECT
 public:
  explicit SMeterWidget(QWidget* parent = nullptr);
  // dbm ∈ [-127, -13]（120=S9=-73dBm，241=S9+60）；每帧由状态刷新驱动
  void setDbm(float dbm);

 protected:
  void paintEvent(QPaintEvent*) override;
  void timerEvent(QTimerEvent*) override;

 private:
  void paintGauge(QPainter& p);    // 半圆指针表（桌面）
  void paintBar(QPainter& p);       // 细条（触摸端）
  float dbm_ = -127.0f;
  float needle_ = -127.0f;  // 指针显示值（向目标缓动，出"表感"）
  bool compact_ = false;
};

class PoSwrWidget : public QFrame {
  Q_OBJECT
 public:
  explicit PoSwrWidget(QWidget* parent = nullptr);
  void setPoSwr(float po_w, float swr);

 protected:
  void paintEvent(QPaintEvent*) override;

 private:
  float po_w_ = 0.0f, swr_ = 0.0f;
  bool compact_ = false;
};
