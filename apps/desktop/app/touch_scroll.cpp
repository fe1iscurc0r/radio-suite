// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/touch_scroll.cpp — 见头文件背景说明
#include "app/touch_scroll.h"

#include <QAbstractItemView>
#include <QCoreApplication>
#include <QEvent>
#include <QScroller>
#include <QWidget>

namespace radio::app {
namespace {

class Grantor : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* watched, QEvent* ev) override {
    if (ev->type() == QEvent::Show) grantTouchScroll(watched);
    return false;
  }
};

bool s_installed = false;

}  // namespace

void grantTouchScroll(QObject* o) {
  auto* iv = qobject_cast<QAbstractItemView*>(o);
  if (!iv) return;
  QWidget* vp = iv->viewport();
  if (!vp || vp->property("_tsGrab").toBool()) return;
  vp->setProperty("_tsGrab", true);
  // Android 上 viewport 收到的是原生触摸（不再合成鼠标事件），必须用 TouchGesture；
  // 它只吃触摸流，不抢按钮的鼠标点击，和页面级 VerticalDragScroller 互不干扰。
  // 桌面/测试构建没有 touch 设备，grabGesture(TouchGesture) 会失败，退回鼠标式；
  // 桌面 app 本来就不装 grantor（install 有 Q_OS_ANDROID 门），行为不变。
  QScrollerProperties p;
  p.setScrollMetric(QScrollerProperties::DragStartDistance, 0.02);
#ifdef Q_OS_ANDROID
  const Qt::GestureType got = QScroller::grabGesture(vp, QScroller::TouchGesture);
#else
  const Qt::GestureType got = QScroller::grabGesture(vp, QScroller::LeftMouseButtonGesture);
#endif
  vp->setProperty("_tsGot", int(got));  // 0(Qt::NoGesture)=抓取失败；测试钉非零
  QScroller* sc = QScroller::scroller(vp);
  if (sc) sc->setScrollerProperties(p);
}

void installTouchScrollGrantor() {
#ifdef Q_OS_ANDROID
  if (s_installed) return;
  s_installed = true;
  // 挂在 qApp 上：item view Show 时补抓手势。对话框里的表也覆盖。
  new Grantor(qApp);
#else
  // 桌面滚轮原生可用，不装（LeftMouseButtonGesture 会抢鼠标选择拖拽）
#endif
}

}  // namespace radio::app
