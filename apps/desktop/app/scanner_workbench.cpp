// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scanner_workbench.cpp
#include "app/i18n.h"
#include "app/scanner_workbench.h"

#include "app/iq_live_feed.h"
#include "app/aprs_map.h"
#include "app/touch_dialog.h"
#include "dsp/iq_scanner.h"
#include "iq/iq_file_source.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <complex>
#include <cstdint>
#include <sstream>
#include <vector>

#include "ui_common/app_settings.h"

namespace radio::app {

std::vector<radio::dsp::ScanChannel> parseScanChannels(const QString& text) {
  std::vector<radio::dsp::ScanChannel> out;
  std::istringstream stream(text.toStdString());
  std::string line;
  while (std::getline(stream, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream row(line);
    std::string name;
    uint64_t hz = 0;
    double bw = 0.0;
    if (!(row >> name >> hz >> bw) || bw <= 0.0) continue;
    radio::dsp::ScanChannel ch;
    ch.name = name;
    ch.center_hz = hz;
    ch.bandwidth_hz = bw;
    // 可选尾部：纬度 经度（十进制度）。缺省无位置；有值但越界则整行不收，
    // 宁可不标也不画错位置。
    double lat = 0.0, lon = 0.0;
    if (row >> lat) {
      if (!(row >> lon)) continue;
      if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) continue;
      ch.has_pos = true;
      ch.lat = lat;
      ch.lon = lon;
    }
    out.push_back(ch);
  }
  return out;
}

ScannerWorkbench::ScannerWorkbench(QWidget* parent, AprsMapWidget* map)
    : QDialog(parent), map_(map) {
  setWindowTitle("IQ 信道扫描器 — WO-276 P5");
  setMinimumSize(820, 520);
  auto* root = new QVBoxLayout(this);

  // 源选择：文件回放 或 实时（设置里的 iq/source，rtl_tcp / 文件循环）
  auto* source_row = new QHBoxLayout();
  source_kind_ = new QComboBox(this);
  source_kind_->setObjectName("sourceKind");
  source_kind_->addItem("IQ 文件", 0);
  source_kind_->addItem("实时源（设置 iq/source）", 1);
  live_ = new QCheckBox("连续扫描", this);
  live_->setObjectName("liveScan");
  interval_ = new QSpinBox(this);
  interval_->setObjectName("scanInterval");
  interval_->setRange(200, 10000);
  interval_->setSingleStep(100);
  interval_->setValue(1000);
  interval_->setSuffix(" ms");
  source_row->addWidget(new QLabel("源", this));
  source_row->addWidget(source_kind_, 1);
  source_row->addWidget(live_);
  source_row->addWidget(new QLabel("间隔", this));
  source_row->addWidget(interval_);
  root->addLayout(source_row);

  // 自动跳频 / 驻留时间（P5 尾巴）：只在实时连续扫描下有意义。
  // 单独一行——此前和上面挤在同一行（8 个控件），整行最小宽度超过手机横屏
  // 873dp，导致 fitDialog 把水平滚动钉 0 之后整页右侧被裁（真机实测：
  // 两个 spinbox 的上下箭头只露左半、预设信道文本被截断）。
  auto_hop_ = new QCheckBox("自动跳频", this);
  auto_hop_->setObjectName("autoHop");
  dwell_ = new QSpinBox(this);
  dwell_->setObjectName("dwellMs");
  dwell_->setRange(200, 30000);
  dwell_->setSingleStep(100);
  dwell_->setValue(1500);
  dwell_->setSuffix(" ms");
  auto* hop_row = new QHBoxLayout();
  hop_row->addWidget(auto_hop_);
  hop_row->addWidget(new QLabel("驻留", this));
  hop_row->addWidget(dwell_);
  hop_row->addStretch(1);
  root->addLayout(hop_row);

  auto* file_row = new QHBoxLayout();
  file_path_ = new QLineEdit(this);
  file_path_->setObjectName("filePath");
  file_path_->setPlaceholderText("选择 .cu8 / .cs8 / .ci16 / .cf32 / .sigmf-data / .wav");
  browse_button_ = new QPushButton("浏览…", this);
  scan_button_ = new QPushButton("扫描", this);
  scan_button_->setObjectName("scan");
  file_row->addWidget(file_path_, 1);
  file_row->addWidget(browse_button_);
  file_row->addWidget(scan_button_);
  root->addLayout(file_row);

  auto* params = new QFormLayout();
  sample_rate_ = new QSpinBox(this);
  sample_rate_->setObjectName("sampleRate");
  sample_rate_->setRange(8000, 30000000);
  sample_rate_->setValue(2400000);
  sample_rate_->setSuffix(" Hz");
  center_mhz_ = new QDoubleSpinBox(this);
  center_mhz_->setObjectName("centerMhz");
  center_mhz_->setRange(0.001, 1000000.0);
  center_mhz_->setDecimals(6);
  center_mhz_->setValue(100.0);
  center_mhz_->setSuffix(" MHz");
  params->addRow("采样率", sample_rate_);
  params->addRow("捕获中心", center_mhz_);
  root->addLayout(params);

  channels_ = new QPlainTextEdit(this);
  channels_->setObjectName("channels");
  channels_->setPlaceholderText(
      "每行：名称 中心频率Hz 带宽Hz [纬度 经度]（位置可选，十进制度）");
  channels_->setPlainText(
      "# 预设信道（可编辑）\n"
      "A 99700000 50000\n"
      "B 100500000 50000\n"
      "empty 100200000 50000\n"
      "outside 102000000 50000\n");
  channels_->setMaximumHeight(120);
  root->addWidget(new QLabel("预设信道", this));
  root->addWidget(channels_);

  // WO-276 P5「APRS 地图复用」：把带位置的预设信道标注到主窗 APRS 地图。
  // 没有地图（map_ 为空）时禁用并说明，不假装能标。
  mark_button_ = new QPushButton("在地图上标注带位置的信道", this);
  mark_button_->setObjectName("markOnMap");
  mark_button_->setEnabled(map_ != nullptr);
  if (map_ == nullptr) mark_button_->setToolTip("主窗没有 APRS 地图面板，无法标注");
  root->addWidget(mark_button_);

  results_ = new QTableWidget(this);
  results_->setObjectName("results");
  results_->setColumnCount(6);
  results_->setHorizontalHeaderLabels({"信道", "中心 MHz", "带宽 kHz", "功率 dB", "SNR dB", "峰值偏移 kHz"});
  results_->horizontalHeader()->setStretchLastSection(true);
  root->addWidget(results_, 1);

  connect(browse_button_, &QPushButton::clicked, this, &ScannerWorkbench::browse);
  connect(scan_button_, &QPushButton::clicked, this, &ScannerWorkbench::scan);
  connect(mark_button_, &QPushButton::clicked, this, &ScannerWorkbench::markOnMap);
  connect(live_, &QCheckBox::toggled, this, &ScannerWorkbench::setLive);
  connect(auto_hop_, &QCheckBox::toggled, this, [this](bool on) {
    hop_.setEnabled(on);
    dwell_->setEnabled(on);
    if (!on) hop_.reset();
  });
  connect(dwell_, &QSpinBox::valueChanged, this, [this](int ms) { hop_.setDwellMs(ms); });
  dwell_->setEnabled(false);
  auto_hop_->setEnabled(false);
  connect(source_kind_, &QComboBox::currentIndexChanged, this, [this] {
    // 切回文件源就停实时（不悄悄留着定时器跑）
    if (source_kind_->currentIndex() != 1) setLive(false);
    live_->setEnabled(source_kind_->currentIndex() == 1);
    interval_->setEnabled(source_kind_->currentIndex() == 1 && live_->isChecked());
    auto_hop_->setEnabled(source_kind_->currentIndex() == 1 && live_->isChecked());
  });
  live_->setEnabled(false);
  interval_->setEnabled(false);
  // 手机没有系统标题栏/关闭按钮，且横屏可用区只有 843x376dp：本工作台控件多，
  // 不套 fitDialog 就会被裁（真机实测：右侧 spinbox 箭头与彩色按钮出屏、底部
  // 结果表只剩表头、且无处点关闭）。其余 14 个对话框早就走这个口径了。
  radio::app::touch::fitDialog(this);
}

ScannerWorkbench::~ScannerWorkbench() = default;

// 跳频：只在实时档、且策略要求改频时才动源；动不了就如实写在标题上
void ScannerWorkbench::applyHop(uint64_t current_center_hz) {
  if (!feed_ || last_results_.empty()) return;
  const auto d = hop_.decide(last_results_, current_center_hz,
                             static_cast<qint64>(QDateTime::currentMSecsSinceEpoch()));
  if (!d.retune || d.target_center_hz == 0) {
    if (hop_.enabled()) setWindowTitle(radio::app::I18n::t(QStringLiteral("IQ 信道扫描器 — %1")).arg(d.reason));
    return;
  }
  auto* src = feed_->source();
  const bool ok = src && src->tuneTo(d.target_center_hz);
  setWindowTitle(radio::app::I18n::t(QStringLiteral("IQ 信道扫描器 — %1 → %2 MHz%3"))
                     .arg(d.reason)
                     .arg(d.target_center_hz / 1e6, 0, 'f', 3)
                     .arg(ok ? QString() : QStringLiteral("（源不支持重调，未跳频）")));
}

void ScannerWorkbench::setLive(bool on) {
  if (source_kind_->currentIndex() != 1) on = false;
  interval_->setEnabled(on);
  if (!on) {
    if (feed_) feed_->stop();
    scan_button_->setEnabled(true);
    auto_hop_->setEnabled(false);
    auto_hop_->setChecked(false);  // 退出实时即停跳频，别悄悄留着策略
    dwell_->setEnabled(false);
    hop_.reset();
    setWindowTitle(QStringLiteral("IQ 信道扫描器 — WO-276 P5"));
    return;
  }
  auto_hop_->setEnabled(true);
  dwell_->setEnabled(auto_hop_->isChecked());
  std::string err;
  if (!feed_) {
    feed_ = std::make_unique<IqLiveFeed>(this);
    connect(feed_.get(), &IqLiveFeed::windowReady, this, [this] {
      if (feed_->window().empty()) return;
      const uint64_t center = feed_->centerFrequency();
      runScan(feed_->window(), feed_->sampleRate(), center, /*live=*/true);
      applyHop(center);
    });
  }
  const QSettings st = radio::ui::appSettings();
  const QString spec = st.value("iq/source").toString();
  std::string open_err;
  auto source = createIqSourceFromSpec(
      spec, sample_rate_->value() > 0 ? sample_rate_->value() : 0.0,
      static_cast<uint64_t>(center_mhz_->value() * 1e6), &open_err);
  if (!source) {
    live_->setChecked(false);
    results_->setRowCount(0);
    setWindowTitle(QString(radio::app::I18n::t("IQ 信道扫描器 — 实时源打不开：%1"))
                       .arg(QString::fromStdString(open_err)));
    return;
  }
  feed_->setSource(std::move(source));
  if (!feed_->start(&err, 4096, std::max(33, interval_->value()))) {
    live_->setChecked(false);
    setWindowTitle(QString(radio::app::I18n::t("IQ 信道扫描器 — 实时启动失败：%1"))
                       .arg(QString::fromStdString(err)));
    return;
  }
  scan_button_->setEnabled(false);
  setWindowTitle(QString(radio::app::I18n::t("IQ 信道扫描器 — 实时扫描中（%1 MS/s）"))
                     .arg(feed_->sampleRate() / 1e6, 0, 'f', 3));
}

void ScannerWorkbench::markOnMap() {
  if (map_ == nullptr) return;  // 无地图：按钮本应禁用，双保险
  const auto channels = parseScanChannels(channels_->toPlainText());
  std::vector<AprsMapWidget::ScanMarker> markers;
  for (const auto& ch : channels) {
    if (!ch.has_pos) continue;  // 不带位置的信道不标注（不编造坐标）
    bool detected = false;
    for (const auto& r : last_results_) {
      if (r.channel.name == ch.name && r.channel.center_hz == ch.center_hz) {
        detected = r.detected;
        break;
      }
    }
    markers.push_back({ch.lat, ch.lon,
                       QString::fromStdString(ch.name), detected});
  }
  map_->setScanMarkers(std::move(markers));
  if (!map_->scanMarkers().empty()) map_->refresh();
}

void ScannerWorkbench::browse() {
  const QString path = QFileDialog::getOpenFileName(
      this, "选择 IQ 文件", {}, "IQ 文件 (*.cu8 *.cs8 *.ci16 *.cu16 *.cf32 *.sigmf-data *.wav);;所有文件 (*)");
  if (!path.isEmpty()) file_path_->setText(path);
}

void ScannerWorkbench::scan() {
  if (live_->isChecked()) return;  // 连续扫描中不抢手动一拍
  const auto channels = parseScanChannels(channels_->toPlainText());
  if (channels.empty()) return;
  radio::iq::IqFileSource source(file_path_->text().toStdString());
  source.setSampleRate(sample_rate_->value());
  source.setCenterFrequency(static_cast<uint64_t>(center_mhz_->value() * 1e6));
  std::string error;
  if (!source.open(&error)) {
    results_->setRowCount(0);
    return;
  }
  std::vector<std::complex<float>> samples;
  radio::iq::IqBlock block;
  while (samples.size() < 4096 && source.readBlock(block))
    samples.insert(samples.end(), block.samples.begin(), block.samples.end());
  if (samples.size() > 4096) samples.resize(4096);
  runScan(samples, source.sampleRate(), source.centerFrequency());
}

// 文件与实时共用的分析+填表：唯一区别是样本从哪儿来
void ScannerWorkbench::runScan(const std::vector<std::complex<float>>& samples,
                               double sample_rate, uint64_t center_hz,
                               bool live) {
  const auto channels = parseScanChannels(channels_->toPlainText());
  if (channels.empty() || samples.empty() || sample_rate <= 0.0) return;
  // STRIPE 式子带证据（连续 run 才判占用，窄带脉冲不误判）；实时连扫再叠
  // 时域累积去毛刺（arm 2 帧 / release 5 帧静默），文件单帧只做子带判据。
  static const radio::dsp::ScanEvidenceParams kStripe{};
  auto found = radio::dsp::scanIqChannels(samples, sample_rate, center_hz,
                                          channels, 6.0, &kStripe);
  if (live) {
    for (size_t i = 0; i < found.size(); ++i)
      found[i].detected = occupancy_.update(i, found[i].detected);
  }
  last_results_ = found;  // 跳频决策复用同一份结果，不重算第二遍
  results_->setRowCount(static_cast<int>(found.size()));
  for (size_t i = 0; i < found.size(); ++i) {
    const auto& r = found[i];
    const auto set = [this, i](int col, const QString& text) {
      results_->setItem(static_cast<int>(i), col, new QTableWidgetItem(text));
    };
    set(0, QString::fromStdString(r.channel.name) + (r.detected ? " ✓" : ""));
    set(1, QString::number(r.channel.center_hz / 1e6, 'f', 6));
    set(2, QString::number(r.channel.bandwidth_hz / 1e3, 'f', 1));
    set(3, r.in_band ? QString::number(r.power_db, 'f', 1) : "—");
    set(4, r.in_band ? QString::number(r.snr_db, 'f', 1) : "—");
    set(5, r.in_band ? QString::number(r.peak_offset_hz / 1e3, 'f', 1) : "—");
  }
}

}  // namespace radio::app
