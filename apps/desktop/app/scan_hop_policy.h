// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/scan_hop_policy.h — 自动跳频/驻留策略（WO-276 P5 尾巴）
//
// 纯逻辑：时间从外部注入（不用墙钟、不碰 socket），所以"什么时候驻留、
// 什么时候跳、跳到哪儿"能离线逐条断言。UI 只负责把决策交给 IIqSource::tuneTo()。
#pragma once

#include <QString>

#include <cstdint>
#include <span>

#include "dsp/iq_scanner.h"

namespace radio::app {

class ScanHopPolicy {
 public:
  enum class Kind {
    Idle,   // 没开、或本轮没有可判定的信道结果
    Hold,   // 正在驻留期内：保持当前中心，别抖
    Dwell,  // 发现占用信道：跳过去并开始驻留
    Hop,    // 都没占用：按预设顺序跳到下一个
  };

  struct Decision {
    Kind kind = Kind::Idle;
    int channel = -1;            // 结果索引（Hop/Dwell 时有效）
    uint64_t target_center_hz = 0;  // 期望的中心频率（Idle 时为 0）
    bool retune = false;         // 与当前中心不同 → 调用方需要 tuneTo()
    QString reason;              // 直接可显示的话术，不靠调用方猜
  };

  void setEnabled(bool on);
  void setDwellMs(qint64 ms);
  [[nodiscard]] bool enabled() const { return enabled_; }
  [[nodiscard]] qint64 dwellMs() const { return dwell_ms_; }
  [[nodiscard]] int dwellingChannel() const { return dwelling_; }
  [[nodiscard]] uint64_t dwellingCenterHz() const { return dwelling_center_; }
  [[nodiscard]] int hops() const { return hops_; }
  [[nodiscard]] int dwells() const { return dwells_; }

  // results：本轮 scanIqChannels 的输出（顺序即预设顺序）
  Decision decide(std::span<const radio::dsp::ScanResult> results,
                  uint64_t current_center_hz, qint64 now_ms);

  void reset();

 private:
  bool enabled_ = false;
  qint64 dwell_ms_ = 1000;
  qint64 dwell_until_ = 0;
  int dwelling_ = -1;
  uint64_t dwelling_center_ = 0;
  int cursor_ = 0;  // 无占用时的轮询指针
  int hops_ = 0;
  int dwells_ = 0;
};

}  // namespace radio::app
