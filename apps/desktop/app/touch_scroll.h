// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/touch_scroll.h — R10：列表/表格的触摸滚动补丁
//
// 背景：P375 把全局 QScroller 换成自研 VerticalDragScroller 后，
// QAbstractItemView（QSO 列表、过境表、解码表……）被页面过滤器让行，
// 自己又没了手势抓取 → 手机上列表划不动。
// 这里只在 Android 上装一个 qApp 级过滤器：任何 item view Show 时给它的
// viewport 抓 QScroller::TouchGesture（Android 触摸不走合成鼠标，必须触摸式），
// 一次性、集中式，不逐个改构造点。
#pragma once

class QObject;

namespace radio::app {

// 幂等；非 Android 调用为空操作（桌面用滚轮，不需要合成拖拽）。
void installTouchScrollGrantor();

// 对单个视图授权（可测试；desktop 也生效，供回归钉行为）。
void grantTouchScroll(QObject* item_view);

}  // namespace radio::app
