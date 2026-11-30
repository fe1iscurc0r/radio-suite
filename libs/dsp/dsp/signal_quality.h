// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/signal_quality.h — 数字信号质量/星座分析（WO-276 P4）
//
// 输入为 cf32 复基带（可带载频频偏/相位偏差）。输出锁是否、SNR、频偏、EVM、
// 相位误差与归一化星座点。算法为本仓实现，供信号工作台与合成信号回归共用。
#pragma once

#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace radio::dsp {

enum class DigitalModulation { Bpsk, Qpsk };

struct SignalQuality {
  double snr_db = -120.0;
  double carrier_offset_hz = 0.0;
  double evm_percent = 100.0;
  double phase_error_rms_deg = 0.0;
  double quality = 0.0;  // 0..100，锁内按 EVM 归一；未锁为 0
  bool locked = false;
  std::vector<std::complex<float>> constellation;
};

// samples_per_symbol：每符号采样数（>=2）；符号定时从第 sps/2 点开始。
// 结果只取前 512 个符号用于显示，指标按全部符号计算。
SignalQuality analyzeDigitalSignal(std::span<const std::complex<float>> samples,
                                   double sample_rate_hz,
                                   DigitalModulation modulation,
                                   int samples_per_symbol);

}  // namespace radio::dsp
