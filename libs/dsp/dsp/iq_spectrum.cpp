// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_spectrum.cpp
#include "dsp/iq_spectrum.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "pocketfft_hdronly.h"

namespace radio::dsp {

IqSpectrumAnalyzer::IqSpectrumAnalyzer(size_t fft_size, double sample_rate)
    : n_(fft_size), sample_rate_(sample_rate) {
  if (n_ < 8 || n_ > (1u << 22)) throw std::invalid_argument("fft_size out of range [8, 4M]");
  if (!(sample_rate_ > 0.0)) throw std::invalid_argument("sample_rate must be > 0");

  window_.resize(n_);
  buf_.assign(n_, {});
  power_db_.assign(n_, -200.0f);
  avg_power_.assign(n_, 0.0f);
  freqs_hz_.resize(n_);

  window_sum_ = 0.0;
  rebuildWindowLocked();
  for (size_t k = 0; k < n_; ++k) {
    const auto rel = static_cast<double>(k) - static_cast<double>(n_ / 2);
    freqs_hz_[k] = static_cast<float>(rel * binHz());
  }
}

void IqSpectrumAnalyzer::setWindowType(int type) {
  if (type < 0 || type >= specwin::NumTypes) type = specwin::Hann;
  window_type_ = type;
  rebuildWindowLocked();
}

void IqSpectrumAnalyzer::rebuildWindowLocked() {
  window_.resize(n_);
  specwin::make(window_type_, window_.data(), static_cast<int>(n_));
  window_sum_ = 0.0;
  for (const float w : window_) window_sum_ += static_cast<double>(w);
}

void IqSpectrumAnalyzer::setAveragingFrames(size_t frames) {
  avg_frames_ = frames == 0 ? 1 : frames;
  avg_seeded_ = false;
  std::fill(avg_power_.begin(), avg_power_.end(), 0.0f);
}

void IqSpectrumAnalyzer::process(const std::complex<float>* samples, size_t n) {
  if (n != n_) throw std::invalid_argument("process() expects exactly fft_size samples");

  for (size_t i = 0; i < n_; ++i) buf_[i] = samples[i] * window_[i];

  pocketfft::c2c<float>({n_}, {static_cast<ptrdiff_t>(sizeof(std::complex<float>))},
                        {static_cast<ptrdiff_t>(sizeof(std::complex<float>))}, {0}, true,
                        buf_.data(), buf_.data(), 1.0f, 1);

  const auto norm = 1.0 / window_sum_;
  const size_t half = n_ / 2;
  for (size_t k = 0; k < n_; ++k) {
    // fftshift：输出索引 k 对应原始 bin (k + n/2) % n
    const size_t src = (k + half) % n_;
    const float re = buf_[src].real();
    const float im = buf_[src].imag();
    const auto mag = static_cast<float>(std::sqrt(re * re + im * im) * norm);
    const float p = mag * mag;
    float avg = p;
    if (avg_frames_ > 1) {
      if (!avg_seeded_) {
        avg_power_[k] = p;
      } else {
        const auto a = static_cast<float>(avg_frames_);
        avg = (avg_power_[k] * (a - 1.0f) + p) / a;
        avg_power_[k] = avg;
      }
    }
    power_db_[k] = 10.0f * std::log10(avg + 1e-24f);
  }
  avg_seeded_ = true;
  ++seq_;
}

}  // namespace radio::dsp
