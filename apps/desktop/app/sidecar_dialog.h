// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5a 第二刀：主程序的 rigplane sidecar 起停面板。
//
// 纪律（都写成用例钉着）：
//   1) 打开面板**不自动启动**——引擎是用户显式动作，不做"顺手拉一个进程"；
//   2) attach 档（只连已运行的 sidecar）**绝不回收别人的进程**；
//   3) 版本不达基线必须**看得见**（复用 radio::engine::sidecarVersionWarning），
//      不许静默；
//   4) 关窗即回收自己拉起的进程，不留孤儿。
#pragma once

#include <QDialog>

#include <memory>

#include "engine/sidecar_launcher.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace radio::app {

// 从表单字段拼出启动计划（纯函数，可离线断言）。
// attach=true 时 program 强制置空——口径只有一处，不靠调用方记得。
[[nodiscard]] radio::engine::SidecarSpec sidecarSpecFromFields(
    const QString& program, const QString& base_args, quint16 port, bool attach);

class SidecarDialog : public QDialog {
  Q_OBJECT
 public:
  explicit SidecarDialog(QWidget* parent = nullptr);
  ~SidecarDialog() override;

  // 供测试驱动：不碰真实 rigplane，端口由调用方给假 /healthz 服务
  radio::engine::SidecarLauncher& launcher() { return *launcher_; }
  void applyFieldsForTest();

 private:
  void loadSettings();
  void saveSettings();
  void onStart();
  void onStop();
  void onStateChanged(radio::engine::SidecarLauncher::State state, const QString& detail);
  void closeEvent(QCloseEvent* event) override;

  QLineEdit* program_ = nullptr;
  QLineEdit* base_args_ = nullptr;
  QSpinBox* port_ = nullptr;
  QCheckBox* attach_ = nullptr;
  QPushButton* start_button_ = nullptr;
  QPushButton* stop_button_ = nullptr;
  QLabel* state_label_ = nullptr;
  QLabel* version_label_ = nullptr;
  QLabel* warn_label_ = nullptr;
  std::unique_ptr<radio::engine::SidecarLauncher> launcher_;
};

}  // namespace radio::app
