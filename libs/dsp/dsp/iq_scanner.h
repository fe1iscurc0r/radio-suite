// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_scanner.h — 预设信道扫描（WO-276 P5）
#pragma once

#include <complex>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace radio::dsp {

struct ScanChannel {
  std::string name;
  uint64_t center_hz = 0;
  double bandwidth_hz = 0.0;
  // 可选地理坐标（十进制度）：WO-276 P5「APRS 地图复用」——带位置的信道
  // 才能在地图上标注；不带位置如实跳过（不编造坐标）。
  bool has_pos = false;
  double lat = 0.0;
  double lon = 0.0;
};

struct ScanResult {
  ScanChannel channel;
  bool in_band = false;
  bool detected = false;
  double power_db = -120.0;      // 信道内平均功率
  double snr_db = -120.0;        // 相对全带宽噪声底
  double peak_offset_hz = 0.0;   // 相对捕获中心
  // STRIPE 式证据（仅在启用 evidence 参数时填充）：越阈 bin 数与峰值 SNR。
  int bins_over = 0;
  double peak_snr_db = -120.0;
};

// STRIPE 式子带占用证据（调研 2026-12-25 自 scratchpad STRIPE 统计滤波移植）：
// 信道内存在连续 >= min_run 个 bin 的单 bin SNR >= bin_snr_db 才算"本帧有信号"。
// 对比旧的"信道平均功率过阈"：窄带脉冲/单 bin 尖刺不再误判，宽带抬升不误伤。
struct ScanEvidenceParams {
  double bin_snr_db = 8.0;  // 单 bin 证据阈（相对全带宽噪声底）
  int min_run = 2;          // 需要的连续越阈 bin 数（防孤立毛刺）
};

// 对一段 cf32 IQ 做一次 FFT，然后按预设信道积分功率/找峰值。
// threshold_db：信道平均功率高于噪声底多少 dB 判为检测到。
// 传入 stripe：改用子带证据判 detected（更抗误判），并回填 bins_over/peak_snr_db。
std::vector<ScanResult> scanIqChannels(std::span<const std::complex<float>> samples,
                                       double sample_rate_hz,
                                       uint64_t center_frequency_hz,
                                       std::span<const ScanChannel> channels,
                                       double threshold_db = 6.0,
                                       const ScanEvidenceParams* stripe = nullptr);

// 时域累积去毛刺（每信道一个状态）：连续 arm_frames 帧有证据才判占用；
// 占用后连续 release_quiet_frames 帧无证据才释放——施密特触发，防闪断。
class ChannelOccupancy {
 public:
  struct Params {
    int arm_frames = 2;
    int release_quiet_frames = 5;
  };
  // 不用 `Params p = {}` 默认参（GCC 对 explicit+花括号默认参在类内
  // 初始化列表处会报歧义），拆成两个构造更稳。
  ChannelOccupancy() = default;
  explicit ChannelOccupancy(Params p) : params_(p) {}

  // 喂入信道 ch 本帧的证据位，返回去毛刺后的占用态。
  bool update(size_t ch, bool evidence);
  bool occupied(size_t ch) const {
    return ch < states_.size() && states_[ch].occupied;
  }
  void reset() { states_.clear(); }

 private:
  struct State {
    int run_evidence = 0;
    int run_quiet = 0;
    bool occupied = false;
  };
  Params params_;
  std::vector<State> states_;
};

}  // namespace radio::dsp
