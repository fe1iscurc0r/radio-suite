// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_iq_spectrum.cpp — 复数 FFT 频谱（WO-276 P2-b）
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "dsp/iq_spectrum.h"
#include "dsp/specwin.h"

namespace sw = radio::dsp::specwin;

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

// ---- specwin（OnAir 移植，WO-276 P1）------------------------------------

TEST_CASE("specwin: unit-rms scaling and golden enbw table", "[dsp][specwin]") {

  for (int t = 0; t < sw::NumTypes; ++t) {
    constexpr int n = 4096;
    std::vector<float> w(n);
    sw::make(t, w.data(), n);
    double ss = 0.0;
    for (const float v : w) ss += static_cast<double>(v) * v;
    CHECK(ss / n == Catch::Approx(1.0).margin(1e-4));  // Σw² = n
  }
  CHECK(sw::enbwBins(sw::Hann) == 1.5);
  CHECK(sw::enbwBins(sw::BlackmanHarris) == Catch::Approx(2.0044));
  CHECK(sw::enbwBins(sw::Nuttall) == Catch::Approx(1.9761));
  CHECK(sw::enbwBins(sw::FlatTop) == Catch::Approx(3.7702));
  CHECK(sw::enbwBins(sw::Rect) == 1.0);
}

TEST_CASE("specwin: hann matches the periodic 0.5-0.5cos shape", "[dsp][specwin]") {

  constexpr int n = 256;
  std::vector<float> w(n);
  sw::make(sw::Hann, w.data(), n);
  // 形状 = 0.5 - 0.5 cos(2πi/n)，unit-RMS 增益 g = sqrt(n / Σw_raw²)
  constexpr double kPi = 3.14159265358979323846;
  double ss = 0.0;
  for (int i = 0; i < n; ++i) {
    const double raw = 0.5 * (1.0 - std::cos(2.0 * kPi * i / n));
    ss += raw * raw;
  }
  const double g = std::sqrt(static_cast<double>(n) / ss);
  for (int i = 0; i < n; ++i) {
    const double raw = 0.5 * (1.0 - std::cos(2.0 * kPi * i / n));
    CHECK(w[i] == Catch::Approx(raw * g).margin(1e-5));
  }
}

TEST_CASE("iq spectrum: flat-top window reads amplitude within 0.05 dB off-bin",
          "[dsp][specwin]") {
  // Flat-top 的设计目标：主瓣内任意 bin 位置幅度读数恒定（±0.01 dB 量级）。
  constexpr double fs = 2'400'000.0;
  constexpr size_t n = 2048;
  radio::dsp::IqSpectrumAnalyzer sa(n, fs);
  sa.setWindowType(sw::FlatTop);
  CHECK(sa.windowType() == sw::FlatTop);

  // 非整数 bin：binHz = 1171.875，取 256.5 bin → 300628.59375 Hz
  const auto x = tone(fs, n, 300'628.59375, 0.5f);
  sa.process(x.data(), x.size());
  const auto& db = sa.powerDb();
  const size_t peak = static_cast<size_t>(
      std::max_element(db.begin(), db.end()) - db.begin());
  // 半 bin 扇贝损失下 flat-top 仍应在标称 0.5 幅度 ±0.05 dB 内（相干增益口径）
  CHECK(std::abs(db[peak] - (-6.02f)) < 0.05f);
}

TEST_CASE("iq spectrum: setWindowType keeps the dBFS convention", "[dsp][specwin]") {
  // 窗型切换只换形状：满幅复指数仍读 0 dBFS（相干增益归一口径不变）
  constexpr double fs = 384'000.0;
  constexpr size_t n = 1024;
  radio::dsp::IqSpectrumAnalyzer sa(n, fs);
  for (const int t : {sw::Hann, sw::BlackmanHarris,
                      sw::Nuttall, sw::FlatTop,
                      sw::Rect}) {
    sa.setWindowType(t);
    const auto x = tone(fs, n, 0.0, 1.0f);
    sa.process(x.data(), x.size());
    const auto& db = sa.powerDb();
    const size_t peak = static_cast<size_t>(
        std::max_element(db.begin(), db.end()) - db.begin());
    CHECK(peak == n / 2);
    CHECK(std::abs(db[peak]) < 0.1f);
  }
  // 非法值回落 Hann
  sa.setWindowType(99);
  CHECK(sa.windowType() == sw::Hann);
  CHECK(sa.windowEnbwBins() == 1.5);
}
