// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_mode_buttons.cpp — WO-276 P3 dummy 选择器验收
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QPushButton>
#include <QWidget>

#include <algorithm>

#include "app/mode_buttons.h"
#include "modes/mode_registry.h"

TEST_CASE("mode buttons: dummy registered only in the table appears in the selector",
          "[ui][modes]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  static int argc = 1;
  static char name[] = "radio-mode-tests";
  static char* argv[] = {name, nullptr};
  static QApplication app(argc, argv);

  auto& registry = radio::modes::ModeRegistry::instance();
  const auto before = registry.snapshot();
  const size_t workflow_count = static_cast<size_t>(std::count_if(
      before.begin(), before.end(), [](const auto& m) {
        return m.family != radio::modes::ModeFamily::Radio;
      }));

  radio::modes::ModeSpec dummy;
  dummy.id = "test.ui-dummy";
  dummy.name = "Dummy";
  dummy.subtitle = "注册表";
  dummy.family = radio::modes::ModeFamily::Utility;
  dummy.action = radio::modes::ModeAction::None;
  dummy.description = "只登记表就会出现";
  std::string error;
  const bool registered = registry.registerMode(dummy, &error);

  QWidget parent;
  const auto buttons = radio::app::makeWorkflowModeButtons(&parent);
  QPushButton* found = nullptr;
  for (const auto& entry : buttons) {
    if (entry.id == dummy.id) found = entry.button;
  }
  const size_t made = buttons.size();
  const bool text_ok = found && found->text().contains("Dummy");
  const bool tip_ok = found && found->toolTip().contains("只登记表");
  registry.unregisterMode(dummy.id);

  INFO("register error: " << error);
  REQUIRE(registered);
  CHECK(made == workflow_count + 1);
  REQUIRE(found != nullptr);
  CHECK(text_ok);
  CHECK(tip_ok);
}
