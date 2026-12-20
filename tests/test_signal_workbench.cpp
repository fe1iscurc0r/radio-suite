// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_signal_workbench.cpp — WO-276 P4 离屏 UI 验收
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QPushButton>
#include <QSpinBox>

#include "app/constellation_widget.h"
#include "app/signal_workbench.h"
#include "qt_test_gui_app.h"

TEST_CASE("signal workbench: QPSK four phases and quality fall with SNR", "[ui][quality]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  static int argc = 1;
  static char name[] = "radio-quality-ui-tests";
  static char* argv[] = {name, nullptr};
  static QApplication app(argc, argv);

  radio::app::SignalWorkbench workbench;
  auto* plot = workbench.findChild<radio::app::ConstellationWidget*>("constellation");
  REQUIRE(plot != nullptr);
  CHECK(workbench.quality().locked);
  CHECK(workbench.quality().quality > 50.0);
  REQUIRE(workbench.quality().constellation.size() == 256);
  int quadrants = 0;
  for (int i = 0; i < 4; ++i) {
    bool seen = false;
    for (const auto z : workbench.quality().constellation) {
      const bool right = (i & 1) ? z.real() < 0 : z.real() >= 0;
      const bool top = (i & 2) ? z.imag() < 0 : z.imag() >= 0;
      if (right && top) seen = true;
    }
    if (seen) ++quadrants;
  }
  CHECK(quadrants == 4);

  auto* snr = workbench.findChild<QSpinBox*>("snr");
  auto* regenerate = workbench.findChild<QPushButton*>("regenerate");
  REQUIRE(snr != nullptr);
  REQUIRE(regenerate != nullptr);
  const double high_quality = workbench.quality().quality;
  snr->setValue(0);
  regenerate->click();
  CHECK_FALSE(workbench.quality().locked);
  CHECK(workbench.quality().quality < high_quality);
}

TEST_CASE("signal workbench: BPSK selector produces two phase clusters", "[ui][quality]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  static int argc = 1;
  static char name[] = "radio-quality-bpsk-tests";
  static char* argv[] = {name, nullptr};
  static QApplication app(argc, argv);

  radio::app::SignalWorkbench workbench;
  auto* modulation = workbench.findChild<QComboBox*>("modulation");
  auto* regenerate = workbench.findChild<QPushButton*>("regenerate");
  REQUIRE(modulation != nullptr);
  REQUIRE(regenerate != nullptr);
  modulation->setCurrentIndex(1);
  regenerate->click();
  CHECK(workbench.quality().locked);
  bool left = false;
  bool right = false;
  for (const auto z : workbench.quality().constellation) {
    if (z.real() < 0) left = true;
    if (z.real() >= 0) right = true;
    CHECK(std::abs(z.imag()) < 0.2f);
  }
  CHECK(left);
  CHECK(right);
}

TEST_CASE("signal workbench: defaults to synthetic source with live selectable", "[ui][signals]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();  // 复用同一 QApplication，别在随机顺序下建第二个
  radio::app::SignalWorkbench workbench;

  auto* kind = workbench.findChild<QComboBox*>("sourceKind");
  REQUIRE(kind != nullptr);
  CHECK(kind->currentIndex() == 0);  // 默认合成，不悄悄去开实时源
  CHECK(kind->count() == 2);
  // 合成档下参数可用（实时档才会禁用它们，见 setLive）
  CHECK(workbench.findChild<QSpinBox*>("sampleRate")->isEnabled());
  CHECK(workbench.findChild<QSpinBox*>("samplesPerSymbol")->isEnabled());
  CHECK(workbench.findChild<QPushButton*>("regenerate")->isEnabled());
}
