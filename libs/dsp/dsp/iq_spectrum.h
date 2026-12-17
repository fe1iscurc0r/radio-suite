// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_spectrum.h — 复数 FFT 频谱（宽带 IQ 用，WO-276 P2-b）
//
// 与 SpectrumAnalyzer（实信号、单边谱）对应的双边谱版本：
//   - 输入 fft_size 个 cf32 复样本（满幅 ±1）
//   - 输出 fftshift 后的 n 个 bin：索引 0 = −fs/2，n/2 = DC，n−1 = +fs/2−bin
//   - 归一：|X| / Σw → 满幅复指数 = 0 dB（幅度 0.5 → −6.02 dB）
// 供主窗把 IQ 源的宽带回放/电视棒画成瀑布与谱线。
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "dsp/specwin.h"

namespace radio::dsp {

class IqSpectrumAnalyzer {
 public:
  IqSpectrumAnalyzer(size_t fft_size, double sample_rate);

  size_t fftSize() const { return n_; }
  size_t binCount() const { return n_; }
  double binHz() const { return sample_rate_ / static_cast<double>(n_); }
  double sampleRate() const { return sample_rate_; }

  // 平均帧数：1 = 关闭；k>1 时线性功率 1/k 递归平均（口径同 SpectrumAnalyzer）
  void setAveragingFrames(size_t frames);

  // 显示窗型（specwin::Type，默认 Hann）。窗只换形状，读数口径不变：
  // 归一仍按相干增益 Σw → 满幅复指数 = 0 dBFS。窗系数本身来自
  // OnAir specwin（unit-RMS 缩放，Σw²=n），对白噪声同电平性质见 specwin.h。
  void setWindowType(int type);
  int windowType() const { return window_type_; }
  // 等效噪声带宽（bins，按当前窗型查表）
  double windowEnbwBins() const { return specwin::enbwBins(window_type_); }

  // 输入必须恰好 fft_size 个复样本（多退少补由调用方切块）
  void process(const std::complex<float>* samples, size_t n);

  // fftshift 后的 dB 谱（长度 n_）与对应频点（相对中心，Hz，升序）
  const std::vector<float>& powerDb() const { return power_db_; }
  const std::vector<float>& frequenciesHz() const { return freqs_hz_; }

  uint64_t frameSeq() const { return seq_; }

 private:
  void rebuildWindowLocked();

  size_t n_;
  double sample_rate_;
  int window_type_ = specwin::Hann;
  double window_sum_ = 0.0;
  size_t avg_frames_ = 1;
  bool avg_seeded_ = false;
  uint64_t seq_ = 0;

  std::vector<float> window_;                    // 当前窗（unit-RMS 系数，specwin::make）
  std::vector<std::complex<float>> buf_;         // 加窗后时域 / FFT 原位
  std::vector<float> power_db_;                  // shifted
  std::vector<float> avg_power_;                 // shifted，线性
  std::vector<float> freqs_hz_;                  // shifted
};

}  // namespace radio::dsp
