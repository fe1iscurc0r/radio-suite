// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/mode_buttons.h — 从模式注册表生成工作流大按键
#pragma once

#include <QPushButton>
#include <cstdint>
#include <string>
#include <vector>

class QWidget;

namespace radio::app {

struct ModeButton {
  QPushButton* button = nullptr;
  std::string id;
};

// 只生成非电台工作流（FT8/APRS/SSTV/DTMF/CW 及运行时登记的 dummy/插件）。
// 测试与 MainWindow 调同一个工厂：dummy 仅靠 registerMode 就会出现在这里。
std::vector<ModeButton> makeWorkflowModeButtons(QWidget* parent);

}  // namespace radio::app
