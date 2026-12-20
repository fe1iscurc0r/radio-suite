// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/signal_quality.cpp
#include "dsp/signal_quality.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace radio::dsp {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

std::complex<float> rotate(std::complex<float> z, double phase) {
  const double c = std::cos(phase);
  const double s = std::sin(phase);
  return {static_cast<float>(z.real() * c - z.imag() * s),
          static_cast<float>(z.real() * s + z.imag() * c)};
}

std::complex<float> idealPoint(DigitalModulation modulation, std::complex<float> p) {
  if (modulation == DigitalModulation::Bpsk)
    return p.real() >= 0.0f ? std::complex<float>{1.0f, 0.0f}
                            : std::complex<float>{-1.0f, 0.0f};
  const float inv = 0.7071067811865475244f;
  return {(p.real() >= 0.0f ? inv : -inv), (p.imag() >= 0.0f ? inv : -inv)};
}

double estimateCarrierOffset(std::span<const std::complex<float>> samples,
                             double sample_rate_hz,
                             DigitalModulation modulation) {
  // BPSK 取 z²、QPSK 取 z⁴：理想符号相位被消掉，只剩载波相位的 moment 倍。
  // 相邻样本的相位增量求和，比“最高 FFT bin”稳——周期符号的谱线可能更高。
  const int moment = modulation == DigitalModulation::Qpsk ? 4 : 2;
  std::complex<double> acc{};
  for (size_t i = 0; i + 1 < samples.size(); ++i) {
    const auto a = std::pow(std::complex<double>(samples[i].real(), samples[i].imag()), moment);
    const auto b = std::pow(std::complex<double>(samples[i + 1].real(), samples[i + 1].imag()), moment);
    acc += b * std::conj(a);
  }
  if (std::abs(acc) < 1e-12) return 0.0;
  return std::arg(acc) / static_cast<double>(moment) * sample_rate_hz / kTwoPi;
}

}  // namespace

SignalQuality analyzeDigitalSignal(std::span<const std::complex<float>> samples,
                                   double sample_rate_hz,
                                   DigitalModulation modulation,
                                   int samples_per_symbol) {
  SignalQuality out;
  if (samples.empty() || !(sample_rate_hz > 0.0) || samples_per_symbol < 2)
    return out;

  const double offset = estimateCarrierOffset(samples, sample_rate_hz, modulation);
  out.carrier_offset_hz = offset;

  std::vector<std::complex<float>> symbols;
  symbols.reserve(samples.size() / static_cast<size_t>(samples_per_symbol));
  const size_t start = static_cast<size_t>(samples_per_symbol / 2);
  for (size_t i = start; i < samples.size(); i += static_cast<size_t>(samples_per_symbol)) {
    const double phase = -kTwoPi * offset * static_cast<double>(i) / sample_rate_hz;
    symbols.push_back(rotate(samples[i], phase));
  }
  if (symbols.size() < 8) return out;

  const int moment = modulation == DigitalModulation::Qpsk ? 4 : 2;
  std::complex<double> fourth{};
  for (const auto z : symbols) {
    const std::complex<double> p = std::pow(std::complex<double>(z.real(), z.imag()), moment);
    fourth += p;
  }
  if (std::abs(fourth) < 1e-12) return out;
  const double phase = std::arg(fourth) / static_cast<double>(moment);
  double power = 0.0;
  for (auto& z : symbols) {
    z = rotate(z, -phase);
    power += static_cast<double>(std::norm(z));
  }
  const double amplitude = std::sqrt(power / static_cast<double>(symbols.size()));
  if (amplitude < 1e-9) return out;
  for (auto& z : symbols) z /= static_cast<float>(amplitude);

  // 四相矩/二相矩只能定到 90°/180° 模糊；QPSK 还可能是坐标轴 vs 对角线。
  // 在 45° 网格里选 EVM 最小的旋转，避免把坐标轴硬套到对角理想点。
  const auto evmAt = [&symbols, modulation](double extra) {
    double error = 0.0;
    for (const auto z : symbols) {
      const auto p = rotate(z, -extra);
      error += std::norm(p - idealPoint(modulation, p));
    }
    return error / static_cast<double>(symbols.size());
  };
  double best_phase = 0.0;
  double best_error = std::numeric_limits<double>::infinity();
  const int candidates = modulation == DigitalModulation::Qpsk ? 8 : 2;
  for (int i = 0; i < candidates; ++i) {
    const double candidate = static_cast<double>(i) * kPi / 4.0;
    const double error = evmAt(candidate);
    if (error < best_error) {
      best_error = error;
      best_phase = candidate;
    }
  }
  for (auto& z : symbols) z = rotate(z, -best_phase);

  double signal_power = 0.0;
  double noise_power = 0.0;
  double phase_sq = 0.0;
  for (const auto z : symbols) {
    const auto ideal = idealPoint(modulation, z);
    const double err = std::norm(z - ideal);
    signal_power += static_cast<double>(std::norm(z));
    noise_power += err;
    const double pe = std::arg(z / ideal);
    phase_sq += pe * pe;
  }
  const double count = static_cast<double>(symbols.size());
  signal_power /= count;
  noise_power /= count;
  out.evm_percent = std::sqrt(noise_power) * 100.0;
  out.phase_error_rms_deg = std::sqrt(phase_sq / count) * 180.0 / kPi;
  if (noise_power > 1e-12)
    out.snr_db = 10.0 * std::log10(signal_power / noise_power);
  else
    out.snr_db = 60.0;
  out.locked = out.snr_db >= 8.0 && out.evm_percent <= 40.0;
  out.quality = out.locked ? std::clamp(100.0 - out.evm_percent * 2.0, 0.0, 100.0) : 0.0;

  const size_t shown = std::min<size_t>(symbols.size(), 512);
  out.constellation.assign(symbols.begin(), symbols.begin() + static_cast<std::ptrdiff_t>(shown));
  return out;
}

}  // namespace radio::dsp
