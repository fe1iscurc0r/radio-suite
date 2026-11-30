// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_iq_spectrum.cpp — 复数 FFT 频谱（WO-276 P2-b）
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "dsp/iq_spectrum.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<std::complex<float>> tone(double fs, size_t n, double hz, float amp) {
  std::vector<std::complex<float>> v(n);
  for (size_t i = 0; i < n; ++i) {
    const double ph = 2.0 * kPi * hz * static_cast<double>(i) / fs;
    v[i] = std::complex<float>(amp * static_cast<float>(std::cos(ph)),
                               amp * static_cast<float>(std::sin(ph)));
  }
  return v;
}

}  // namespace

TEST_CASE("iq spectrum: complex tone lands on the shifted bin with A dBFS",
          "[dsp][iq]") {
  constexpr double fs = 2'400'000.0;
  constexpr size_t n = 2048;
  radio::dsp::IqSpectrumAnalyzer sa(n, fs);

  // +300 kHz：binHz = 1171.875 Hz → 恰好 256 个 bin
  const auto x = tone(fs, n, 300'000.0, 0.5f);
  sa.process(x.data(), x.size());

  const auto& db = sa.powerDb();
  const auto& hz = sa.frequenciesHz();
  REQUIRE(db.size() == n);
  REQUIRE(hz.size() == n);
  CHECK(hz[0] == static_cast<float>(-fs / 2.0));
  CHECK(hz[n / 2] == 0.0f);

  const size_t peak = static_cast<size_t>(
      std::max_element(db.begin(), db.end()) - db.begin());
  CHECK(peak == n / 2 + 256);
  // 幅度 0.5 → −6.02 dBFS（±0.3 dB 容差，Hann 直流/频点泄漏修正）
  CHECK(std::abs(db[peak] - (-6.02f)) < 0.3f);
  // 相邻 bin 应明显低于峰值（Hann 主瓣两 bin 内）
  CHECK(db[peak - 2] < db[peak] - 20.0f);
  CHECK(db[peak + 2] < db[peak] - 20.0f);
}

TEST_CASE("iq spectrum: DC sits at index n/2 and negative tones mirror",
          "[dsp][iq]") {
  constexpr double fs = 384'000.0;
  constexpr size_t n = 1024;
  radio::dsp::IqSpectrumAnalyzer sa(n, fs);

  const auto dc = tone(fs, n, 0.0, 1.0f);
  sa.process(dc.data(), dc.size());
  const auto& db = sa.powerDb();
  const size_t peak = static_cast<size_t>(
      std::max_element(db.begin(), db.end()) - db.begin());
  CHECK(peak == n / 2);
  CHECK(std::abs(db[peak]) < 0.1f);  // 满幅复指数 = 0 dBFS

  // −30 kHz：索引 n/2 − 80（binHz = 375 Hz）
  const auto neg = tone(fs, n, -30'000.0, 1.0f);
  sa.process(neg.data(), neg.size());
  const auto& db2 = sa.powerDb();
  const size_t peak2 = static_cast<size_t>(
      std::max_element(db2.begin(), db2.end()) - db2.begin());
  CHECK(peak2 == n / 2 - 80);
  CHECK(std::abs(db2[peak2]) < 0.1f);
}

TEST_CASE("iq spectrum: averaging keeps a steady tone at the same level",
          "[dsp][iq]") {
  constexpr double fs = 2'400'000.0;
  constexpr size_t n = 2048;
  radio::dsp::IqSpectrumAnalyzer sa(n, fs);
  sa.setAveragingFrames(4);
  // 取整数 bin：−102 × 1171.875 Hz = −119531.25 Hz（−120 kHz 会偏 0.4 bin，
  // Hann 扇贝损失约 0.9 dB——那是窗函数性质，不是实现误差）
  const auto x = tone(fs, n, -119'531.25, 0.25f);
  for (int i = 0; i < 4; ++i) sa.process(x.data(), x.size());

  const auto& db = sa.powerDb();
  const size_t peak = static_cast<size_t>(
      std::max_element(db.begin(), db.end()) - db.begin());
  CHECK(peak == n / 2 - 102);
  CHECK(std::abs(db[peak] - (-12.04f)) < 0.3f);
  CHECK(sa.frameSeq() == 4);
}

TEST_CASE("iq spectrum: wrong frame length throws", "[dsp][iq]") {
  radio::dsp::IqSpectrumAnalyzer sa(256, 48000.0);
  const auto short_frame = tone(48000.0, 128, 1000.0, 1.0f);
  CHECK_THROWS_AS(sa.process(short_frame.data(), short_frame.size()),
                  std::invalid_argument);
}
