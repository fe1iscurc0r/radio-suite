// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/digital_signal.h — BPSK/QPSK 合成信号（WO-276 P4）
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "dsp/signal_quality.h"

namespace radio::dsp {

// 生成带 AWGN、载频频偏和初相位的矩形符号序列；seed 固定时结果可复现。
std::vector<std::complex<float>> generateDigitalSignal(DigitalModulation modulation,
                                                        double sample_rate_hz,
                                                        int samples_per_symbol,
                                                        size_t symbol_count,
                                                        double snr_db,
                                                        double carrier_offset_hz = 0.0,
                                                        double phase_rad = 0.0,
                                                        uint32_t seed = 1);

}  // namespace radio::dsp
