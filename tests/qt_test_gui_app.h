// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QApplication>

// Widgets 用例版的应用助手（qt_test_app.h 那版是 QCoreApplication，控件用不了）。
//
// 为什么要有这个：radio_ui_tests 一个二进制里编了十几个 UI 用例文件，
// 各文件自己写 `static QApplication app(...)` 时，谁先跑谁建应用——
// 随机顺序下第二个用例再建就是**第二个 QApplication**，直接 0xc0000409 fastfail
// （本次新加用例就撞在这）。qApp 复用语义让所有 TU 共享同一实例。
//
// 与 qt_test_app.h 同一取舍：堆分配、有意泄漏、永不析构，绕开 #106 的退出期顺序问题。
// 只对测试进程成立，产品代码不适用本模式。
inline QApplication& qtTestGuiApp() {
  if (qApp != nullptr) return *static_cast<QApplication*>(qApp);
  static int argc = 1;
  static char name[] = "radio-tests";
  static char* argv[] = {name, nullptr};
  static QApplication* app = new QApplication(argc, argv);  // 有意泄漏
  return *app;
}
