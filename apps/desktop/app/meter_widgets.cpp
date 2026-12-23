// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/meter_widgets.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "app/smeter_scale.h"
#include "ui_common/theme.h"
#include "app/touch_dialog.h"

namespace {
using radio::app::smeterDbmToNorm;
using radio::app::smeterNormToDbm;
}  // namespace

SMeterWidget::SMeterWidget(QWidget* parent) : QFrame(parent) {
  compact_ = radio::app::touch::touchEnabled();
  if (compact_) {
    // 触摸端只给一条 26dp 高的细条：半圆表最小 108dp，在 376dp 可用高的横屏上
    // 会吃掉近 1/3 屏高，频谱就没地方放了（真机实测）
    setMinimumSize(150, 26);
    setMaximumSize(260, 34);
  } else {
    // 横向限宽：与紧凑旋钮台同排，把纵向空间让给频谱
    setMinimumSize(240, 108);
    setMaximumSize(320, 124);
  }
  setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  startTimer(33);  // 指针缓动动画
}

void SMeterWidget::setDbm(float dbm) { dbm_ = dbm; }

void SMeterWidget::timerEvent(QTimerEvent*) {
  // 机械表针缓动（快慢两个时间常数：升快降慢）
  const float target = smeterDbmToNorm(dbm_);
  const float cur = smeterDbmToNorm(needle_);
  const float k = target > cur ? 0.35f : 0.08f;
  const float next = cur + (target - cur) * k;
  if (std::abs(next - cur) < 0.0005f) return;
  needle_ = smeterNormToDbm(next);
  update();
}

void SMeterWidget::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  if (compact_) {
    paintBar(p);
    return;
  }
  paintGauge(p);
}

// 触摸端细条：一条 S 刻度槽 + 右侧读数。标定与半圆表同一套（smeter_scale），
// 只是画法不同——两处各写一份换算迟早漂。
void SMeterWidget::paintBar(QPainter& p) {
  const int w = width(), h = height();
  const int text_w = 70;
  const float norm = radio::app::smeterDbmToNorm(needle_);
  const QRectF groove(6, h / 2.0 - 5, w - text_w - 12, 10);

  // 槽底
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0x23, 0x28, 0x2E));
  p.drawRoundedRect(groove, 2, 2);

  // 填充：S9 以下走接收绿，S9 以上转告警、再高转发射色（过载要跳出来）
  const float frac = std::clamp(norm, 0.0f, 1.0f);
  QColor fill = radio::app::theme::rx();
  if (dbm_ > radio::app::kSmeterS9Dbm + 40.0f) fill = radio::app::theme::tx();
  else if (dbm_ > radio::app::kSmeterS9Dbm) fill = radio::app::theme::warn();
  p.setBrush(fill);
  p.drawRoundedRect(
      QRectF(groove.x(), groove.y(), groove.width() * frac, groove.height()), 2, 2);

  // 刻度：S3 / S6 / S9 / +40 四道短线，位置按同一套标定算
  p.setPen(QPen(radio::app::theme::faint(), 1));
  const float marks[] = {
      3.0f / 9.0f, 6.0f / 9.0f, 1.0f,
      radio::app::smeterDbmToNorm(radio::app::kSmeterS9Dbm + 40.0f)};
  for (float m : marks) {
    const float x = groove.x() + groove.width() * std::clamp(m, 0.0f, 1.0f);
    p.drawLine(QPointF(x, groove.top() - 2), QPointF(x, groove.top()));
  }

  const QString reading =
      dbm_ <= radio::app::kSmeterS9Dbm
          ? QString("S%1").arg(radio::app::smeterUnits(dbm_), 0, 'f', 1)
          : QString("S9+%1").arg(dbm_ - radio::app::kSmeterS9Dbm, 0, 'f', 0);
  p.setFont(QFont("Cascadia Mono", 9, QFont::Bold));
  p.setPen(radio::app::theme::text());
  p.drawText(QRectF(w - text_w, 0, text_w - 2, h), Qt::AlignRight | Qt::AlignVCenter,
             reading);
}

void SMeterWidget::paintGauge(QPainter& p) {
  const int w = width(), h = height();
  const QPointF c(w * 0.5, h * 0.92);
  const float r = std::min(w * 0.46f, h * 0.82f);

  // 表盘底
  p.setBrush(radio::app::theme::lcdBg());
  p.setPen(QPen(radio::app::theme::line2(), 2));
  QPainterPath face;
  face.moveTo(c.x() - r, c.y());
  face.arcTo(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), 180, 180);
  face.closeSubpath();
  p.drawPath(face);

  // 刻度：S0..S9 每 S 一大格，S9 后 +20/+40/+60（同一套 S 表标定）
  p.setPen(QPen(radio::app::theme::text(), 1));
  for (int s = 0; s <= 15; ++s) {
    float norm;
    QString label;
    if (s <= 9) {
      norm = smeterDbmToNorm(radio::app::kSmeterS1Dbm +
                             radio::app::kSmeterDbPerSUnit * s);
      if (s % 3 == 0 || s == 9) label = QString("S%1").arg(s);
    } else {
      norm = smeterDbmToNorm(radio::app::kSmeterS9Dbm + (s - 9) * 10.0f);
      if ((s - 9) % 2 == 0) label = QString("+%1").arg((s - 9) * 10);
    }
    const float ang = 180.0f - norm * 180.0f;  // 左=0
    const QPointF o(c.x() + std::cos(ang * M_PI / 180) * r,
                    c.y() - std::sin(ang * M_PI / 180) * r);
    const QPointF i2(c.x() + std::cos(ang * M_PI / 180) * r * 0.86f,
                     c.y() - std::sin(ang * M_PI / 180) * r * 0.86f);
    // S9 之后红区
    p.setPen(QPen(s >= 9 ? radio::app::theme::tx() : radio::app::theme::text(),
                  s % 3 == 0 ? 2 : 1));
    p.drawLine(i2, o);
    if (!label.isEmpty()) {
      const QPointF t(c.x() + std::cos(ang * M_PI / 180) * r * 0.70f,
                      c.y() - std::sin(ang * M_PI / 180) * r * 0.70f);
      p.setPen(radio::app::theme::dim());
      p.setFont(QFont("Consolas", 8));
      p.drawText(QRectF(t.x() - 17, t.y() - 7, 34, 14),
                 Qt::AlignCenter, label);
    }
  }

  // 指针
  const float na = 180.0f - smeterDbmToNorm(needle_) * 180.0f;
  p.setPen(QPen(radio::app::theme::specPeak(), 2.5));
  p.drawLine(c, QPointF(c.x() + std::cos(na * M_PI / 180) * r * 0.95f,
                        c.y() - std::sin(na * M_PI / 180) * r * 0.95f));
  p.setBrush(radio::app::theme::warn());
  p.drawEllipse(c, 4, 4);

  // 读数：与刻度同一套标定（S9 以下给小数 S，S9 以上给 S9+dB）；表针会从读数位置穿过，
  // 所以先垫一块与表盘同色的圆角底衬，保证文字不被针切成两半。
  const QString reading =
      dbm_ <= radio::app::kSmeterS9Dbm
          ? QString("S%1").arg(radio::app::smeterUnits(dbm_), 0, 'f', 1)
          : QString("S9+%1").arg(dbm_ - radio::app::kSmeterS9Dbm, 0, 'f', 0);
  const QString readout = QString("%1  %2 dBm").arg(reading).arg(dbm_, 0, 'f', 0);
  p.setFont(QFont("Consolas", 9, QFont::Bold));
  const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(readout) + 10;
  const QRectF back(c.x() - tw / 2, c.y() - r * 0.34 - 8, tw, 16);
  p.setPen(Qt::NoPen);
  QColor back_fill = radio::app::theme::lcdBg();
  back_fill.setAlpha(240);
  p.setBrush(back_fill);
  p.drawRoundedRect(back, 5, 5);
  p.setPen(radio::app::theme::rx());
  p.drawText(back, Qt::AlignCenter, readout);
}

PoSwrWidget::PoSwrWidget(QWidget* parent) : QFrame(parent) {
  compact_ = radio::app::touch::touchEnabled();
  if (compact_) {
    // 触摸端压成两行 8dp 细条（含读数），与 S 表同高，不抢频谱的地儿
    setMinimumSize(150, 26);
    setMaximumSize(220, 34);
  } else {
    // 缩成同排右侧的小表：两条短横条，不再占半行宽
    setMinimumSize(180, 64);
    setMaximumSize(220, 80);
  }
  setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void PoSwrWidget::setPoSwr(float po_w, float swr) {
  po_w_ = po_w;
  swr_ = swr;
  update();
}

void PoSwrWidget::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const int w = width(), h = height();

  if (compact_) {
    // 两行 8dp 细条 + 右侧读数；色语义与桌面版一致（超阈值转红）
    auto thin = [&](int y, float v, float vmax, float red_from, const QString& txt) {
      const QRectF groove(2, y, w - 54, 8);
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(0x23, 0x28, 0x2E));
      p.drawRoundedRect(groove, 2, 2);
      const float frac = std::clamp(v / vmax, 0.0f, 1.0f);
      p.setBrush(v > red_from ? radio::app::theme::tx() : radio::app::theme::rx());
      p.drawRoundedRect(
          QRectF(groove.x(), groove.y(), groove.width() * frac, groove.height()), 2, 2);
      p.setPen(radio::app::theme::dim());
      p.setFont(QFont("Cascadia Mono", 8));
      p.drawText(QRectF(w - 50, y - 3, 48, 14), Qt::AlignRight | Qt::AlignVCenter, txt);
    };
    thin(3, po_w_, 10.0f, 9.5f, QString::number(po_w_, 'f', 1) + "W");
    thin(15, swr_, 6.0f, 3.0f, QString::number(swr_, 'f', 1));
    return;
  }

  const int top = (h - 42) / 2;  // 两条表纵向居中

  auto bar = [&](int y, const QString& name, float v, float vmax, float red_from,
                 const QString& unit) {
    p.setPen(radio::app::theme::text());
    p.setFont(QFont("Consolas", 9));
    p.drawText(QRectF(4, y, 46, 14), Qt::AlignVCenter, name);
    const float bw = w - 78;
    p.setBrush(QColor(0x23, 0x28, 0x2E));
    p.setPen(QPen(radio::app::theme::line2(), 1));
    p.drawRect(QRectF(50, y + 1, bw, 12));
    const float frac = std::clamp(v / vmax, 0.0f, 1.0f);
    p.setBrush(v > red_from ? radio::app::theme::tx() : radio::app::theme::rx());
    p.drawRect(QRectF(51, y + 2, (bw - 2) * frac, 10));
    p.setPen(radio::app::theme::text());
    p.drawText(QRectF(w - 26 - 24, y, 52, 14), Qt::AlignVCenter,
               QString::number(v, 'f', v < 10 ? 1 : 0) + unit);
  };

  bar(top + 2, "Po", po_w_, 10.0f, 9.5f, "W");
  bar(top + 28, "SWR", swr_, 6.0f, 3.0f, "");
}
