// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_signal_quality.cpp — WO-276 P4 合成信号验收
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <complex>
#include <random>
#include <vector>

#include "dsp/digital_signal.h"
#include "dsp/signal_quality.h"

namespace {

constexpr double kFs = 48000.0;
constexpr int kSps = 8;

std::vector<std::complex<float>> makeSignal(radio::dsp::DigitalModulation modulation,
                                            double snr_db, uint32_t seed) {
  return radio::dsp::generateDigitalSignal(modulation, kFs, kSps, 256, snr_db,
                                           1000.0, 0.37, seed);
}

}  // namespace

TEST_CASE("signal quality: QPSK recovers offset and four phases", "[dsp][quality]") {
  const auto samples = makeSignal(radio::dsp::DigitalModulation::Qpsk, 30.0, 1);
  const auto q = radio::dsp::analyzeDigitalSignal(samples, kFs,
                                                  radio::dsp::DigitalModulation::Qpsk, kSps);
  CHECK(q.locked);
  CHECK(std::abs(q.carrier_offset_hz - 1000.0) < 5.0);
  CHECK(q.evm_percent < 8.0);
  CHECK(q.snr_db > 25.0);
  REQUIRE(q.constellation.size() == 256);
  int quadrants = 0;
  for (int i = 0; i < 4; ++i) {
    bool seen = false;
    for (const auto z : q.constellation) {
      const bool right = (i & 1) ? z.real() < 0 : z.real() >= 0;
      const bool top = (i & 2) ? z.imag() < 0 : z.imag() >= 0;
      if (right && top) seen = true;
    }
    if (seen) ++quadrants;
  }
  CHECK(quadrants == 4);
}

TEST_CASE("signal quality: BPSK recovers offset and locks", "[dsp][quality]") {
  const auto samples = makeSignal(radio::dsp::DigitalModulation::Bpsk, 30.0, 2);
  const auto q = radio::dsp::analyzeDigitalSignal(samples, kFs,
                                                  radio::dsp::DigitalModulation::Bpsk, kSps);
  CHECK(q.locked);
  CHECK(std::abs(q.carrier_offset_hz - 1000.0) < 5.0);
  CHECK(q.evm_percent < 8.0);
  CHECK(q.snr_db > 25.0);
}

TEST_CASE("signal quality: quality score is monotonic with SNR", "[dsp][quality]") {
  std::vector<double> snr;
  std::vector<double> evm;
  std::vector<double> quality;
  for (const double input_snr : {30.0, 20.0, 10.0, 0.0}) {
    const auto samples = makeSignal(radio::dsp::DigitalModulation::Qpsk, input_snr, 7);
    const auto q = radio::dsp::analyzeDigitalSignal(samples, kFs,
                                                    radio::dsp::DigitalModulation::Qpsk, kSps);
    snr.push_back(q.snr_db);
    evm.push_back(q.evm_percent);
    quality.push_back(q.quality);
  }
  for (size_t i = 0; i + 1 < snr.size(); ++i) {
    CHECK(snr[i] > snr[i + 1]);
    CHECK(evm[i] < evm[i + 1]);
    CHECK(quality[i] >= quality[i + 1]);
  }
  CHECK(snr.front() > 25.0);
  CHECK(snr.back() < 5.0);
}

TEST_CASE("signal quality: invalid input is not locked", "[dsp][quality]") {
  const auto q = radio::dsp::analyzeDigitalSignal({}, kFs,
                                                  radio::dsp::DigitalModulation::Qpsk, kSps);
  CHECK_FALSE(q.locked);
  CHECK(q.constellation.empty());
  const auto bad_sps = radio::dsp::analyzeDigitalSignal(
      makeSignal(radio::dsp::DigitalModulation::Qpsk, 30.0, 3), kFs,
      radio::dsp::DigitalModulation::Qpsk, 1);
  CHECK_FALSE(bad_sps.locked);
}

TEST_CASE("signal quality: noise-only input never claims lock", "[dsp][quality]") {
  std::mt19937 rng(11);
  std::normal_distribution<float> noise(0.0f, 0.2f);
  std::vector<std::complex<float>> samples(4096);
  for (auto& z : samples) z = {noise(rng), noise(rng)};
  const auto q = radio::dsp::analyzeDigitalSignal(samples, kFs,
                                                  radio::dsp::DigitalModulation::Qpsk, kSps);
  CHECK_FALSE(q.locked);
  CHECK(q.quality == 0.0);
  CHECK(std::isfinite(q.snr_db));
  CHECK(std::isfinite(q.evm_percent));
}
