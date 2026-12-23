// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/dial_widget.h — 主调谐旋钮（原厂 M-Tune 风格件）
// 上下拖动 / 触摸滑动 / 滚轮 → steps 信号（步数按当前步进档换算频率）。
// 手机端改线性拖动：小旋钮上做圆周追踪很难用，垂直滑动 6px = 1 步直观可控。
#pragma once

#include <QFrame>

class QTouchEvent;
class QMouseEvent;
class QWheelEvent;

class DialWidget : public QFrame {
  Q_OBJECT
 public:
  explicit DialWidget(QWidget* parent = nullptr);

  signals:
  void steps(int count);  // 正=升频，负=降频（上下滑动累计、滚轮按格）

 protected:
  void paintEvent(QPaintEvent*) override;
  void wheelEvent(QWheelEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  bool event(QEvent*) override;

 private:
  float angle_ = 0.0f;        // 指示角（度），随发出的步数旋转（纯视觉反馈）
  float drag_last_y_ = 0.0f;  // 上一次手指/鼠标 y（局部坐标）
  float step_acc_ = 0.0f;     // 像素步进累加器（实例内，不用 static）
  bool dragging_ = false;
};
