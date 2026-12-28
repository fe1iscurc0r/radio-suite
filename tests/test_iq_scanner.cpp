// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_iq_scanner.cpp — WO-276 P5 样本 IQ 扫描
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <complex>
#include <random>
#include <vector>

#include "dsp/iq_scanner.h"

namespace {
constexpr double kPi = 3.14159265358979323846;
}

TEST_CASE("iq scanner: preset channels detect tones and reject an empty channel",
          "[dsp][scanner]") {
  constexpr double fs = 2'400'000.0;
  constexpr uint64_t center = 100'000'000;
  constexpr size_t n = 4096;
  std::mt19937 rng(5);
  std::normal_distribution<float> noise(0.0f, 0.01f);
  std::vector<std::complex<float>> iq(n);
  for (size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / fs;
    iq[i] = {static_cast<float>(0.5 * std::cos(2.0 * kPi * -300000.0 * t) +
                                0.4 * std::cos(2.0 * kPi * 500000.0 * t) + noise(rng)),
             static_cast<float>(0.5 * std::sin(2.0 * kPi * -300000.0 * t) +
                                0.4 * std::sin(2.0 * kPi * 500000.0 * t) + noise(rng))};
  }
  const std::vector<radio::dsp::ScanChannel> channels = {
      {"A", 99'700'000, 50'000},
      {"B", 100'500'000, 50'000},
      {"empty", 100'200'000, 50'000},
      {"outside", 102'000'000, 50'000},
  };
  const auto results = radio::dsp::scanIqChannels(iq, fs, center, channels);
  REQUIRE(results.size() == channels.size());
  CHECK(results[0].detected);
  CHECK(results[1].detected);
  CHECK_FALSE(results[2].detected);
  CHECK_FALSE(results[3].in_band);
  CHECK_FALSE(results[3].detected);
  CHECK(std::abs(results[0].peak_offset_hz - (-300'000.0)) < 3000.0);
  CHECK(std::abs(results[1].peak_offset_hz - 500'000.0) < 3000.0);
  CHECK(results[0].snr_db > 15.0);
}

TEST_CASE("iq scanner: repeated scan is deterministic", "[dsp][scanner]") {
  constexpr double fs = 2'400'000.0;
  constexpr uint64_t center = 100'000'000;
  std::vector<std::complex<float>> iq(2048);
  for (size_t i = 0; i < iq.size(); ++i) {
    const double t = static_cast<double>(i) / fs;
    iq[i] = std::polar(0.3f, static_cast<float>(2.0 * kPi * 100000.0 * t));
  }
  const std::vector<radio::dsp::ScanChannel> channels = {{"tone", 100'100'000, 25'000}};
  const auto a = radio::dsp::scanIqChannels(iq, fs, center, channels);
  const auto b = radio::dsp::scanIqChannels(iq, fs, center, channels);
  REQUIRE(a.size() == 1);
  REQUIRE(b.size() == 1);
  CHECK(a[0].detected == b[0].detected);
  CHECK(a[0].power_db == b[0].power_db);
  CHECK(a[0].snr_db == b[0].snr_db);
  CHECK(a[0].peak_offset_hz == b[0].peak_offset_hz);
}

TEST_CASE("iq scanner: stripe evidence needs contiguous over-threshold bins",
          "[dsp][scanner][stripe]") {
  // 4096 点 FFT、单音：能量集中在 ~2-3 个 bin 的主瓣里。
  constexpr double fs = 2'400'000.0;
  constexpr uint64_t center = 100'100'000;
  std::vector<std::complex<float>> iq(4096);
  for (size_t i = 0; i < iq.size(); ++i) {
    const double t = static_cast<double>(i) / fs;
    iq[i] = std::polar(0.6f, static_cast<float>(2.0 * kPi * 100'000.0 * t));
  }
  const std::vector<radio::dsp::ScanChannel> channels = {{"tone", 100'100'000, 25'000}};

  radio::dsp::ScanEvidenceParams loose;  // min_run=1：峰值 bin 过阈即可
  loose.bin_snr_db = 8.0;
  loose.min_run = 1;
  const auto hit = radio::dsp::scanIqChannels(iq, fs, center, channels, 6.0, &loose);
  REQUIRE(hit.size() == 1);
  CHECK(hit[0].detected);
  CHECK(hit[0].bins_over >= 1);
  CHECK(hit[0].peak_snr_db > 15.0);

  radio::dsp::ScanEvidenceParams strict = loose;
  strict.min_run = 16;  // 单音主瓣远达不到 16 连续 bin → 证据不成立
  const auto miss = radio::dsp::scanIqChannels(iq, fs, center, channels, 6.0, &strict);
  CHECK_FALSE(miss[0].detected);
}

TEST_CASE("ChannelOccupancy: arm/release debounce (STRIPE-style)",
          "[dsp][scanner][stripe]") {
  radio::dsp::ChannelOccupancy occ;  // 默认 arm=2 / release=5
  // 交替证据（毛刺）：永远不应判占用
  for (int i = 0; i < 12; ++i) occ.update(0, i % 2 == 0);
  CHECK_FALSE(occ.occupied(0));
  // 持续信号：arm_frames 帧内进入占用，并保持
  CHECK_FALSE(occ.update(0, true));   // 第 1 帧证据（run=1 < 2）
  CHECK(occ.update(0, true));         // 第 2 帧 → arm
  CHECK(occ.update(0, true));         // 保持
  // 短暂中断（<release）不掉线
  CHECK(occ.update(0, false));
  CHECK(occ.update(0, false));
  CHECK(occ.occupied(0));
  // 连续静默 >= release → 释放
  for (int i = 0; i < 5; ++i) occ.update(0, false);
  CHECK_FALSE(occ.occupied(0));
  // 多信道独立
  CHECK_FALSE(occ.update(3, true));
  CHECK(occ.occupied(0) == false);
  occ.update(3, true);
  CHECK(occ.occupied(3));
}
