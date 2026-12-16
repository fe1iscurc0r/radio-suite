// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_scanner_workbench.cpp — WO-276 P5 文件扫描 UI
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "app/scanner_workbench.h"
#include "qt_test_gui_app.h"

TEST_CASE("scanner workbench: sample IQ file scans preset channels", "[ui][scanner]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  static int argc = 1;
  static char name[] = "radio-scanner-ui-tests";
  static char* argv[] = {name, nullptr};
  static QApplication app(argc, argv);

  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString path = dir.filePath("tones.cs8");
  QFile file(path);
  REQUIRE(file.open(QIODevice::WriteOnly));
  constexpr double fs = 2'400'000.0;
  constexpr double pi = 3.14159265358979323846;
  std::mt19937 rng(5);
  std::normal_distribution<float> noise(0.0f, 0.01f);
  QByteArray bytes;
  bytes.reserve(4096 * 2);
  for (int i = 0; i < 4096; ++i) {
    const double t = static_cast<double>(i) / fs;
    const float re = static_cast<float>(0.5 * std::cos(2.0 * pi * -300000.0 * t) +
                                        0.4 * std::cos(2.0 * pi * 500000.0 * t) + noise(rng));
    const float im = static_cast<float>(0.5 * std::sin(2.0 * pi * -300000.0 * t) +
                                        0.4 * std::sin(2.0 * pi * 500000.0 * t) + noise(rng));
    const uint8_t sample[2] = {
        static_cast<uint8_t>(std::lround(re * 127.0f + 127.5f)),
        static_cast<uint8_t>(std::lround(im * 127.0f + 127.5f))};
    bytes.append(reinterpret_cast<const char*>(sample), 2);
  }
  REQUIRE(file.write(bytes) == bytes.size());
  file.close();

  radio::app::ScannerWorkbench workbench;
  auto* file_path = workbench.findChild<QLineEdit*>("filePath");
  auto* rate = workbench.findChild<QSpinBox*>("sampleRate");
  auto* centre = workbench.findChild<QDoubleSpinBox*>("centerMhz");
  auto* channels = workbench.findChild<QPlainTextEdit*>("channels");
  auto* scan = workbench.findChild<QPushButton*>("scan");
  auto* results = workbench.findChild<QTableWidget*>("results");
  REQUIRE(file_path != nullptr);
  REQUIRE(rate != nullptr);
  REQUIRE(centre != nullptr);
  REQUIRE(channels != nullptr);
  REQUIRE(scan != nullptr);
  REQUIRE(results != nullptr);

  file_path->setText(path);
  rate->setValue(2400000);
  centre->setValue(100.0);
  channels->setPlainText("A 99700000 50000\nB 100500000 50000\nempty 100200000 50000\noutside 102000000 50000");
  scan->click();

  REQUIRE(results->rowCount() == 4);
  CHECK(results->item(0, 0)->text().contains("✓"));
  CHECK(results->item(1, 0)->text().contains("✓"));
  CHECK_FALSE(results->item(2, 0)->text().contains("✓"));
  CHECK(results->item(3, 3)->text() == "—");
}

TEST_CASE("scanner workbench: live source controls default to file mode", "[ui][scanner]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();  // 复用同一 QApplication，别在随机顺序下建第二个

  radio::app::ScannerWorkbench workbench;

  auto* kind = workbench.findChild<QComboBox*>("sourceKind");
  auto* live = workbench.findChild<QCheckBox*>("liveScan");
  auto* interval = workbench.findChild<QSpinBox*>("scanInterval");
  auto* scan = workbench.findChild<QPushButton*>("scan");
  REQUIRE(kind != nullptr);
  REQUIRE(live != nullptr);
  REQUIRE(interval != nullptr);

  // 默认文件源：连续扫描与间隔必须禁用且不勾选（不允许悄悄挂着实时定时器）
  CHECK(kind->currentIndex() == 0);
  CHECK_FALSE(live->isChecked());
  CHECK_FALSE(live->isEnabled());
  CHECK_FALSE(interval->isEnabled());
  CHECK(interval->value() == 1000);
  CHECK(scan->isEnabled());
  // 实时档位可选（真正的降级路径在 createIqSourceFromSpec 的单测里钉）
  CHECK(kind->count() == 2);
}
