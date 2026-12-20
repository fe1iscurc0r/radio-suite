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
};

// 对一段 cf32 IQ 做一次 FFT，然后按预设信道积分功率/找峰值。
// threshold_db：信道平均功率高于噪声底多少 dB 判为检测到。
std::vector<ScanResult> scanIqChannels(std::span<const std::complex<float>> samples,
                                       double sample_rate_hz,
                                       uint64_t center_frequency_hz,
                                       std::span<const ScanChannel> channels,
                                       double threshold_db = 6.0);

}  // namespace radio::dsp
