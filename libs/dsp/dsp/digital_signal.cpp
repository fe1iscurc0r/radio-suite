// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/digital_signal.cpp
#include "dsp/digital_signal.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace radio::dsp {
namespace {
constexpr double kTwoPi = 6.283185307179586476925286766559;
}

std::vector<std::complex<float>> generateDigitalSignal(DigitalModulation modulation,
                                                        double sample_rate_hz,
                                                        int samples_per_symbol,
                                                        size_t symbol_count,
                                                        double snr_db,
                                                        double carrier_offset_hz,
                                                        double phase_rad,
                                                        uint32_t seed) {
  std::vector<std::complex<float>> out;
  if (!(sample_rate_hz > 0.0) || samples_per_symbol < 2 || symbol_count == 0)
    return out;
  constexpr double amplitude = 0.8;
  const double noise_var = amplitude * amplitude /
                           std::pow(10.0, std::clamp(snr_db, -20.0, 80.0) / 10.0) / 2.0;
  std::mt19937 rng(seed);
  std::normal_distribution<double> noise(0.0, std::sqrt(noise_var));
  out.reserve(symbol_count * static_cast<size_t>(samples_per_symbol));
  for (size_t k = 0; k < symbol_count; ++k) {
    std::complex<float> ideal;
    if (modulation == DigitalModulation::Bpsk) {
      ideal = {(k & 1) ? -1.0f : 1.0f, 0.0f};
    } else {
      constexpr float v = 0.7071067811865475244f;
      ideal = {(k & 1) ? -v : v, (k & 2) ? -v : v};
    }
    for (int n = 0; n < samples_per_symbol; ++n) {
      const double t = static_cast<double>(k * static_cast<size_t>(samples_per_symbol) +
                                           static_cast<size_t>(n)) /
                       sample_rate_hz;
      const double ph = kTwoPi * carrier_offset_hz * t + phase_rad;
      const auto carrier = std::polar(amplitude, ph);
      out.emplace_back(static_cast<float>(ideal.real() * carrier.real() -
                                          ideal.imag() * carrier.imag() + noise(rng)),
                       static_cast<float>(ideal.real() * carrier.imag() +
                                          ideal.imag() * carrier.real() + noise(rng)));
    }
  }
  return out;
}

}  // namespace radio::dsp
