// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_scanner_workbench.cpp — WO-276 P5 文件扫描 UI
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLineEdit>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "app/aprs_map.h"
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

// ---- P5 尾巴：APRS 地图复用（带位置信道标注）----------------------------

TEST_CASE("scanner channels: optional trailing lat lon parsed, out of range rejected",
          "[ui][scanner]") {
  using radio::app::parseScanChannels;
  const auto no_pos = parseScanChannels(QString::fromUtf8("A 99700000 50000"));
  REQUIRE(no_pos.size() == 1);
  CHECK_FALSE(no_pos[0].has_pos);

  const auto with_pos = parseScanChannels(
      QString::fromUtf8("BRIDGE 145700000 12000 35.6586 139.7454"));
  REQUIRE(with_pos.size() == 1);
  CHECK(with_pos[0].has_pos);
  CHECK(with_pos[0].lat == Catch::Approx(35.6586));
  CHECK(with_pos[0].lon == Catch::Approx(139.7454));

  // 纬度越界：整行不收（宁可不标也不画错位置）
  CHECK(parseScanChannels(QString::fromUtf8("BAD 145000000 12000 95.0 139.0")).empty());
  CHECK(parseScanChannels(QString::fromUtf8("BAD 145000000 12000 -35.0 200.0")).empty());
  // 只有纬度没有经度：不收
  CHECK(parseScanChannels(QString::fromUtf8("BAD 145000000 12000 35.0")).empty());
  // 位置可选：不带位置的行照常收
  const auto mixed = parseScanChannels(
      QString::fromUtf8("A 99700000 50000\nB 100500000 50000 31.23 121.47"));
  REQUIRE(mixed.size() == 2);
  CHECK_FALSE(mixed[0].has_pos);
  CHECK(mixed[1].has_pos);
}

TEST_CASE("scanner workbench: without a map the mark button is disabled",
          "[ui][scanner]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qtTestGuiApp();

  radio::app::ScannerWorkbench workbench;  // 未传地图
  auto* mark = workbench.findChild<QPushButton*>("markOnMap");
  REQUIRE(mark != nullptr);
  CHECK_FALSE(mark->isEnabled());
}

TEST_CASE("scanner workbench: mark pushes only positioned channels onto the map",
          "[ui][scanner]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qputenv("RADIO_SUITE_APRS_TILES", "off");  // 不依赖外网瓦片
  qtTestGuiApp();

  radio::app::AprsMapWidget map;
  radio::app::ScannerWorkbench workbench(nullptr, &map);
  auto* mark = workbench.findChild<QPushButton*>("markOnMap");
  auto* channels = workbench.findChild<QPlainTextEdit*>("channels");
  REQUIRE(mark != nullptr);
  REQUIRE(channels != nullptr);
  CHECK(mark->isEnabled());

  // 混合：一条带位置、一条不带；尚无扫描结果 → detected=false
  channels->setPlainText(
      "A 99700000 50000\nB 100500000 50000 31.23 121.47");
  mark->click();
  const auto& markers = map.scanMarkers();
  REQUIRE(markers.size() == 1);  // 只有带位置的 B 上了地图
  CHECK(markers[0].label == QString::fromUtf8("B"));
  CHECK(markers[0].lat == Catch::Approx(31.23));
  CHECK(markers[0].lon == Catch::Approx(121.47));
  CHECK_FALSE(markers[0].detected);

  // 清空信道列表再标 → 标注层清空（不留残影）
  channels->setPlainText("");
  mark->click();
  CHECK(map.scanMarkers().empty());
}

TEST_CASE("aprs map: scan markers render without touching the station layer",
          "[ui][scanner]") {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  // 本仓既有 kill switch：禁真实瓦片请求，CI 上不依赖外网
  qputenv("RADIO_SUITE_APRS_TILES", "off");
  qtTestGuiApp();

  radio::app::AprsMapWidget map;
  std::vector<radio::app::AprsMapWidget::ScanMarker> in = {
      {35.0, 139.0, QString::fromUtf8("hit"), true},
      {36.0, 140.0, QString::fromUtf8("quiet"), false}};
  map.setScanMarkers(std::move(in));
  CHECK(map.scanMarkers().size() == 2);
  // 离屏渲染一遍冒烟：不崩溃即过（drawScanMarkers 在 paintEvent 内）
  const QPixmap pm = map.grab();
  CHECK_FALSE(pm.isNull());
}
