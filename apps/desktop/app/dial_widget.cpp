// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/dial_widget.h"

#include <QMouseEvent>
#include <QPainter>
#include <QTouchEvent>
#include <QWheelEvent>
#include <cmath>

namespace {
constexpr float kPxPerStep = 6.0f;   // 手指/鼠标每移动 6px 走 1 步（当前步进档）
constexpr float kDegPerStep = 18.0f; // 视觉转角：每步转 18°
}  // namespace

DialWidget::DialWidget(QWidget* parent) : QFrame(parent) {
  setMinimumSize(120, 120);
  setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  // 接收触摸事件：拨旋钮的手指直接交给旋钮，不转成鼠标事件去触发外层页面滚动
  setAttribute(Qt::WA_AcceptTouchEvents, true);
  setCursor(Qt::SizeVerCursor);
  setToolTip(QStringLiteral("上下滑动调谐（上滑升频/下滑降频，6px 一步）；滚轮一格一步"));
}

void DialWidget::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QPointF c(width() / 2.0, height() / 2.0);
  const double r = std::min(width(), height()) * 0.46;

  // 外圈
  QRadialGradient grad(c, r);
  grad.setColorAt(0.0, QColor(48, 54, 62));
  grad.setColorAt(0.8, QColor(28, 32, 38));
  grad.setColorAt(1.0, QColor(16, 19, 24));
  p.setBrush(grad);
  p.setPen(QPen(QColor(80, 90, 100), 2));
  p.drawEllipse(c, r, r);

  // 周边刻度点（模拟原厂刻度环）
  p.setPen(Qt::NoPen);
  for (int i = 0; i < 48; ++i) {
    const float a = float(i) / 48.0f * 360.0f;
    const bool major = i % 6 == 0;
    const double rr = r * (major ? 0.86 : 0.90);
    p.setBrush(QColor(major ? 200 : 120, major ? 208 : 128, major ? 216 : 136));
    p.drawEllipse(QPointF(c.x() + std::cos(a * M_PI / 180) * rr,
                          c.y() + std::sin(a * M_PI / 180) * rr),
                  major ? 2.2 : 1.4, major ? 2.2 : 1.4);
  }

  // 指示标线（随 angle_ 旋转）
  p.save();
  p.translate(c);
  p.rotate(angle_);
  p.setPen(QPen(QColor(255, 210, 90), 3));
  p.drawLine(QPointF(0, -r * 0.42), QPointF(0, -r * 0.95));
  p.restore();

  // 中心
  p.setPen(QPen(QColor(90, 100, 110), 1));
  p.setBrush(QColor(20, 23, 28));
  p.drawEllipse(c, r * 0.36, r * 0.36);
  p.setPen(QColor(160, 170, 180));
  p.setFont(QFont("Consolas", 8));
  p.drawText(QRectF(c.x() - r, c.y() + r * 0.5, 2 * r, 18), Qt::AlignHCenter,
             "M-TUNE");
}

void DialWidget::wheelEvent(QWheelEvent* e) {
  const int ticks = e->angleDelta().y() / 120;  // 标准滚轮一格
  if (ticks == 0) return;
  angle_ = std::fmod(angle_ + ticks * kDegPerStep + 360.0f, 360.0f);
  emit steps(ticks);
  update();
  e->accept();
}

void DialWidget::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) { QFrame::mousePressEvent(e); return; }
  dragging_ = true;
  drag_last_y_ = float(e->position().y());
  step_acc_ = 0.0f;
  e->accept();
}

void DialWidget::mouseMoveEvent(QMouseEvent* e) {
  if (!dragging_) { QFrame::mouseMoveEvent(e); return; }
  const float y = float(e->position().y());
  step_acc_ += (drag_last_y_ - y);  // 向上拖动 = 升频
  drag_last_y_ = y;
  const int n = static_cast<int>(step_acc_ / kPxPerStep);
  if (n != 0) {
    step_acc_ -= n * kPxPerStep;
    angle_ = std::fmod(angle_ + n * kDegPerStep + 360.0f, 360.0f);
    emit steps(n);
    update();
  }
  e->accept();
}

void DialWidget::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() == Qt::LeftButton && dragging_) {
    dragging_ = false;
    step_acc_ = 0.0f;
    e->accept();
    return;
  }
  QFrame::mouseReleaseEvent(e);
}

bool DialWidget::event(QEvent* ev) {
  // 触摸事件在 event() 里接（QWidget 没有 touchEvent 虚函数）：
  // 单指垂直线性拖动；QTouchEvent 不转鼠标事件，绕开外层页面滚动手势冲突
  if (ev->type() == QEvent::TouchBegin || ev->type() == QEvent::TouchUpdate ||
      ev->type() == QEvent::TouchEnd || ev->type() == QEvent::TouchCancel) {
    auto* e = static_cast<QTouchEvent*>(ev);
    if (e->touchPoints().size() != 1) {
      dragging_ = false;
      step_acc_ = 0.0f;
      return true;
    }
    const QTouchEvent::TouchPoint& pt = e->touchPoints().first();
    if (ev->type() == QEvent::TouchBegin) {
      dragging_ = true;
      drag_last_y_ = float(pt.position().y());
      step_acc_ = 0.0f;
      return true;
    }
    if (ev->type() == QEvent::TouchEnd || ev->type() == QEvent::TouchCancel) {
      dragging_ = false;
      step_acc_ = 0.0f;
      return true;
    }
    if (!dragging_) return true;
    const float y = float(pt.position().y());
    step_acc_ += (drag_last_y_ - y);
    drag_last_y_ = y;
    const int n = static_cast<int>(step_acc_ / kPxPerStep);
    if (n != 0) {
      step_acc_ -= n * kPxPerStep;
      angle_ = std::fmod(angle_ + n * kDegPerStep + 360.0f, 360.0f);
      emit steps(n);
      update();
    }
    return true;
  }
  return QFrame::event(ev);
}