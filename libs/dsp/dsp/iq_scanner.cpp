// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_scanner.cpp
#include "dsp/iq_scanner.h"

#include <algorithm>
#include <cmath>

#include "dsp/iq_spectrum.h"

namespace radio::dsp {

std::vector<ScanResult> scanIqChannels(std::span<const std::complex<float>> samples,
                                       double sample_rate_hz,
                                       uint64_t center_frequency_hz,
                                       std::span<const ScanChannel> channels,
                                       double threshold_db,
                                       const ScanEvidenceParams* stripe) {
  std::vector<ScanResult> results;
  results.reserve(channels.size());
  if (samples.empty() || !(sample_rate_hz > 0.0)) {
    for (const auto& channel : channels) results.push_back({channel});
    return results;
  }

  if (samples.size() < 8) {
    for (const auto& channel : channels) results.push_back({channel});
    return results;
  }
  size_t fft_size = 8;
  while (fft_size * 2 <= samples.size() && fft_size < 4096) fft_size <<= 1;
  IqSpectrumAnalyzer analyzer(fft_size, sample_rate_hz);
  std::vector<std::complex<float>> block(samples.begin(), samples.begin() + fft_size);
  analyzer.process(block.data(), block.size());
  const auto& db = analyzer.powerDb();
  const auto& hz = analyzer.frequenciesHz();

  std::vector<float> power;
  power.reserve(db.size());
  for (const float v : db) power.push_back(std::pow(10.0f, v / 10.0f));
  auto sorted = power;
  std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
  const float noise = std::max(sorted[sorted.size() / 2], 1e-20f);

  for (const auto& channel : channels) {
    ScanResult result;
    result.channel = channel;
    const double offset = static_cast<double>(channel.center_hz) -
                          static_cast<double>(center_frequency_hz);
    result.in_band = std::abs(offset) <= sample_rate_hz / 2.0;
    if (!result.in_band || channel.bandwidth_hz <= 0.0) {
      results.push_back(result);
      continue;
    }
    const double low = offset - channel.bandwidth_hz / 2.0;
    const double high = offset + channel.bandwidth_hz / 2.0;
    double sum = 0.0;
    double peak = -1.0;
    size_t count = 0;
    // STRIPE：子带证据统计——越阈 bin 数 + 最长连续越阈 run。
    int bins_over = 0, run = 0, max_run = 0;
    const double stripe_lin =
        stripe ? std::pow(10.0, stripe->bin_snr_db / 10.0) * noise : 0.0;
    for (size_t i = 0; i < db.size(); ++i) {
      if (hz[i] < low || hz[i] > high) continue;
      sum += power[i];
      ++count;
      if (power[i] > peak) {
        peak = power[i];
        result.peak_offset_hz = hz[i];
      }
      if (stripe) {
        if (power[i] >= stripe_lin) {
          ++bins_over;
          run = run + 1;
          max_run = std::max(max_run, run);
        } else {
          run = 0;
        }
      }
    }
    if (count == 0) {
      results.push_back(result);
      continue;
    }
    const double average = sum / static_cast<double>(count);
    result.power_db = 10.0 * std::log10(std::max(average, 1e-20));
    result.snr_db = 10.0 * std::log10(std::max(average, 1e-20) /
                                     static_cast<double>(noise));
    result.bins_over = bins_over;
    result.peak_snr_db =
        10.0 * std::log10(std::max(static_cast<double>(peak), 1e-20) /
                          static_cast<double>(noise));
    if (stripe) {
      // 子带判据：存在足够长的连续越阈 run（窄带脉冲/单 bin 毛刺被否掉）。
      result.detected = max_run >= stripe->min_run;
    } else {
      result.detected = result.snr_db >= threshold_db;
    }
    results.push_back(result);
  }
  return results;
}

bool ChannelOccupancy::update(size_t ch, bool evidence) {
  if (ch >= states_.size()) states_.resize(ch + 1);
  State& s = states_[ch];
  if (evidence) {
    ++s.run_evidence;
    s.run_quiet = 0;
    if (!s.occupied && s.run_evidence >= params_.arm_frames) s.occupied = true;
  } else {
    ++s.run_quiet;
    s.run_evidence = 0;
    if (s.occupied && s.run_quiet >= params_.release_quiet_frames)
      s.occupied = false;
  }
  return s.occupied;
}

}  // namespace radio::dsp
