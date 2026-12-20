// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/scan_hop_policy.h"

namespace radio::app {

void ScanHopPolicy::setEnabled(bool on) {
  if (enabled_ == on) return;
  enabled_ = on;
  reset();
}

void ScanHopPolicy::setDwellMs(qint64 ms) {
  dwell_ms_ = ms < 0 ? 0 : ms;  // 已在驻留中的那一段仍按原到期时间走完，不追溯拉长
}

void ScanHopPolicy::reset() {
  dwelling_ = -1;
  dwelling_center_ = 0;
  dwell_until_ = 0;
  cursor_ = 0;
  hops_ = 0;
  dwells_ = 0;
}

ScanHopPolicy::Decision ScanHopPolicy::decide(
    std::span<const radio::dsp::ScanResult> results, uint64_t current_center_hz,
    qint64 now_ms) {
  Decision d;
  if (!enabled_) {
    d.reason = QStringLiteral("自动跳频未开启");
    return d;
  }
  if (results.empty()) {
    d.reason = QStringLiteral("还没有扫描结果");
    return d;
  }
  if (results.size() == 1 && !results[0].in_band) {
    d.reason = QStringLiteral("唯一信道不在捕获带内，跳了也看不到");
    return d;
  }

  // 驻留期内不抖：即便别处冒出一个略强的信号也不换（否则会在两个峰之间来回）
  if (dwelling_ >= 0 && dwelling_ < static_cast<int>(results.size()) && now_ms < dwell_until_) {
    d.kind = Kind::Hold;
    d.channel = dwelling_;
    d.target_center_hz = dwelling_center_;
    d.retune = false;  // 已在该频率上
    d.reason = QStringLiteral("驻留中（剩 %1 ms）").arg(dwell_until_ - now_ms);
    return d;
  }
  dwelling_ = -1;  // 驻留到期

  // 选带内、检出、SNR 最高的一条
  int best = -1;
  double best_snr = -1e30;
  for (size_t i = 0; i < results.size(); ++i) {
    const auto& r = results[i];
    if (!r.in_band || !r.detected) continue;
    if (r.snr_db > best_snr) {
      best_snr = r.snr_db;
      best = static_cast<int>(i);
    }
  }

  if (best >= 0) {
    const auto& r = results[static_cast<size_t>(best)];
    d.kind = Kind::Dwell;
    d.channel = best;
    d.target_center_hz = static_cast<uint64_t>(r.channel.center_hz);
    d.retune = d.target_center_hz != current_center_hz;
    d.reason = QStringLiteral("命中 %1（SNR %2 dB）→ 驻留 %3 ms")
                   .arg(QString::fromStdString(r.channel.name))
                   .arg(r.snr_db, 0, 'f', 1)
                   .arg(dwell_ms_);
    dwelling_ = best;
    dwelling_center_ = d.target_center_hz;
    dwell_until_ = now_ms + dwell_ms_;
    dwells_ += 1;
    cursor_ = (best + 1) % static_cast<int>(results.size());  // 下次从它后面找
    return d;
  }

  // 都没占用：按预设顺序跳下一个
  const int n = static_cast<int>(results.size());
  int pick = -1;
  for (int step = 0; step < n; ++step) {
    const int idx = (cursor_ + step) % n;
    if (results[static_cast<size_t>(idx)].in_band) {
      pick = idx;
      break;
    }
  }
  if (pick < 0) {
    d.kind = Kind::Idle;
    d.reason = QStringLiteral("预设信道全在带外，无可跳目标");
    return d;
  }
  const auto& r = results[static_cast<size_t>(pick)];
  d.kind = Kind::Hop;
  d.channel = pick;
  d.target_center_hz = static_cast<uint64_t>(r.channel.center_hz);
  d.retune = d.target_center_hz != current_center_hz;
  d.reason = QStringLiteral("无占用 → 跳到 %1").arg(QString::fromStdString(r.channel.name));
  cursor_ = (pick + 1) % n;
  dwelling_ = pick;
  dwelling_center_ = d.target_center_hz;
  dwell_until_ = now_ms + dwell_ms_;  // 跳过去也要留时间让新中心灌满缓冲
  hops_ += 1;
  return d;
}

}  // namespace radio::app
