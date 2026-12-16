// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scanner_workbench.h — IQ 预设信道扫描（WO-276 P5）
#pragma once

#include <QDialog>

#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

#include "app/scan_hop_policy.h"
#include "dsp/iq_scanner.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace radio::app {

class IqLiveFeed;

class ScannerWorkbench : public QDialog {
 public:
  explicit ScannerWorkbench(QWidget* parent = nullptr);
  ~ScannerWorkbench() override;

  [[nodiscard]] const ScanHopPolicy& hopPolicy() const { return hop_; }

 private:
  void browse();
  void scan();
  void setLive(bool on);
  // 文件与实时共用同一条分析路径：喂一段 cf32 + 其采样率/中心频率即可
  void runScan(const std::vector<std::complex<float>>& samples, double sample_rate,
               uint64_t center_hz);
  // 实时扫描后的跳频决策（自动跳频关闭或无源时什么都不做）
  void applyHop(uint64_t current_center_hz);

  QComboBox* source_kind_ = nullptr;
  QLineEdit* file_path_ = nullptr;
  QPushButton* browse_button_ = nullptr;
  QPushButton* scan_button_ = nullptr;
  QCheckBox* live_ = nullptr;
  QSpinBox* interval_ = nullptr;
  QCheckBox* auto_hop_ = nullptr;
  QSpinBox* dwell_ = nullptr;
  QSpinBox* sample_rate_ = nullptr;
  QDoubleSpinBox* center_mhz_ = nullptr;
  QPlainTextEdit* channels_ = nullptr;
  QTableWidget* results_ = nullptr;
  std::unique_ptr<IqLiveFeed> feed_;
  ScanHopPolicy hop_;
  std::vector<radio::dsp::ScanResult> last_results_;  // 本轮判定依据，供跳频复用
};

}  // namespace radio::app
