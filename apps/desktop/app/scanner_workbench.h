// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scanner_workbench.h — IQ 预设信道扫描（WO-276 P5）
#pragma once

#include <QDialog>

class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace radio::app {

class ScannerWorkbench : public QDialog {
 public:
  explicit ScannerWorkbench(QWidget* parent = nullptr);

 private:
  void browse();
  void scan();

  QLineEdit* file_path_ = nullptr;
  QPushButton* browse_button_ = nullptr;
  QPushButton* scan_button_ = nullptr;
  QSpinBox* sample_rate_ = nullptr;
  QDoubleSpinBox* center_mhz_ = nullptr;
  QPlainTextEdit* channels_ = nullptr;
  QTableWidget* results_ = nullptr;
};

}  // namespace radio::app
