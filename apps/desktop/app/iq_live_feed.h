// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/iq_live_feed.h — 实时 IQ 取数核（WO-276 P4/P5 实时化）
//
// 语义与 MainWindow::iqTick（P2-b）一致，但把「墙钟」变成**入参**：
// 同一份代码既被 UI 的 QTimer 驱动，也被单测按注入的 dt 驱动——
// 否则实时链路只能靠肉眼看，违反 WO-275 §0.1「判据自带命令+期望」。
//
// 不做的事：不碰显示、不解释信号内容；只负责「按预算取块、只保留最新窗、
// 把丢块/丢样本如实计数」。
#pragma once

#include <QObject>
#include <QString>

#include <complex>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "iq/iq_source.h"

class QTimer;

namespace radio::app {

// 从设置串建源："rtl:<host>:<port>" 或 "file:<路径>"（裸路径按文件处理）。
// 失败返回 nullptr 并写 err。与主窗 iq/source 口径一致。
std::unique_ptr<radio::iq::IIqSource> createIqSourceFromSpec(const QString& spec,
                                                             double sample_rate_override,
                                                             uint64_t center_hz_override,
                                                             std::string* error);

class IqLiveFeed : public QObject {
  Q_OBJECT
 public:
  // 一拍的结果。Waiting = 数据还不够一个窗口（不是错误，也不造假数据）。
  enum class Pump { Idle, Waiting, Ready };

  explicit IqLiveFeed(QObject* parent = nullptr);
  ~IqLiveFeed() override;

  void setSource(std::unique_ptr<radio::iq::IIqSource> source);
  bool start(std::string* error, size_t window_samples, int interval_ms = 33);
  void stop();
  [[nodiscard]] bool running() const;
  // 供自动跳频下发 tuneTo()；未设源返回 nullptr
  [[nodiscard]] radio::iq::IIqSource* source() const { return source_.get(); }

  // 确定性推一拍：按 dt_ms 的样本预算取块，攒够窗口则刷新 window()。
  Pump pump(qint64 dt_ms);

  [[nodiscard]] const std::vector<std::complex<float>>& window() const { return view_; }
  [[nodiscard]] size_t windowSamples() const { return window_samples_; }
  [[nodiscard]] double sampleRate() const;
  [[nodiscard]] uint64_t centerFrequency() const;

  // 如实计数，供 UI 显示与测试断言（不许把丢包说成没丢）
  [[nodiscard]] uint64_t blocksConsumed() const { return blocks_; }
  [[nodiscard]] uint64_t samplesConsumed() const { return consumed_; }
  [[nodiscard]] uint64_t samplesDropped() const { return dropped_; }
  [[nodiscard]] uint64_t seqGaps() const { return gaps_; }
  void resetCounters();

 signals:
  void windowReady();

 private slots:
  void onTick();

 private:
  std::unique_ptr<radio::iq::IIqSource> source_;
  std::vector<std::complex<float>> buf_;
  std::vector<std::complex<float>> view_;
  size_t window_samples_ = 0;
  QTimer* timer_ = nullptr;
  qint64 last_tick_ms_ = 0;
  uint64_t blocks_ = 0;
  uint64_t consumed_ = 0;
  uint64_t dropped_ = 0;
  uint64_t gaps_ = 0;
  uint64_t last_seq_ = 0;
  bool has_last_seq_ = false;
};

}  // namespace radio::app
