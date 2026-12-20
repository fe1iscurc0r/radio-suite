// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_mode_registry.cpp — WO-276 P3 注册表
#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "modes/mode_registry.h"

TEST_CASE("mode registry: built-ins cover CI-V row and five workflows",
          "[modes][registry]") {
  using radio::modes::ModeAction;
  using radio::modes::ModeFamily;
  const auto all = radio::modes::ModeRegistry::instance().snapshot();

  const auto has = [&all](const char* id) {
    return std::any_of(all.begin(), all.end(),
                       [id](const auto& m) { return m.id == id; });
  };
  for (const char* id : {"civ.lsb", "civ.usb", "civ.am", "civ.cw", "civ.fm",
                         "civ.wfm", "workflow.ft8", "workflow.aprs",
                         "workflow.sstv", "workflow.dtmf", "workflow.cw"})
    CHECK(has(id));

  const auto fm = radio::modes::ModeRegistry::instance().find("civ.fm");
  REQUIRE(fm.has_value());
  CHECK(fm->family == ModeFamily::Radio);
  CHECK(fm->action == ModeAction::SetCivMode);
  REQUIRE(fm->civ_mode.has_value());
  CHECK(*fm->civ_mode == radio::core::civ::Mode::FM);

  const auto dummy = radio::modes::ModeRegistry::instance().find("workflow.ft8");
  REQUIRE(dummy.has_value());
  CHECK_FALSE(dummy->civ_mode.has_value());  // 应用工作流绝不能伪装成 CI-V 模式
  CHECK(dummy->action == ModeAction::OpenFt8);
}

TEST_CASE("mode registry: dummy registration is visible and removable",
          "[modes][registry]") {
  auto& registry = radio::modes::ModeRegistry::instance();
  radio::modes::ModeSpec dummy;
  dummy.id = "test.dummy";
  dummy.name = "Dummy";
  dummy.subtitle = "测试";
  dummy.family = radio::modes::ModeFamily::Utility;
  dummy.action = radio::modes::ModeAction::None;
  dummy.test_signal = "dummy-tone";

  std::string error;
  CHECK(registry.registerMode(dummy, &error));
  CHECK(error.empty());
  const auto found = registry.find("test.dummy");
  REQUIRE(found.has_value());
  CHECK(found->name == "Dummy");
  CHECK_FALSE(found->civ_mode.has_value());

  const auto before = registry.snapshot().size();
  CHECK_FALSE(registry.registerMode(dummy, &error));
  CHECK(error.find("duplicate") != std::string::npos);
  CHECK(registry.snapshot().size() == before);

  CHECK(registry.unregisterMode("test.dummy"));
  CHECK_FALSE(registry.find("test.dummy").has_value());
  CHECK_FALSE(registry.unregisterMode("test.dummy"));
}

TEST_CASE("mode registry: empty id or name is rejected", "[modes][registry]") {
  auto& registry = radio::modes::ModeRegistry::instance();
  radio::modes::ModeSpec bad;
  bad.name = "No id";
  std::string error;
  CHECK_FALSE(registry.registerMode(bad, &error));
  CHECK_FALSE(error.empty());
  bad.id = "test.no-name";
  bad.name.clear();
  CHECK_FALSE(registry.registerMode(bad, &error));
}
