// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-276 P5 尾巴：自动跳频/驻留策略（纯逻辑，时间注入）
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "app/scan_hop_policy.h"
#include "dsp/iq_scanner.h"
#include "iq/iq_source.h"

namespace {

using radio::app::ScanHopPolicy;
using radio::dsp::ScanResult;

ScanResult ch(const std::string& name, uint64_t center, bool in_band, bool detected,
              double snr = 12.0) {
  ScanResult r;
  r.channel = {name, center, 50'000.0};
  r.in_band = in_band;
  r.detected = detected;
  r.snr_db = detected ? snr : -3.0;
  return r;
}

std::vector<ScanResult> twoOccupiedFree() {
  return {ch("A", 99'700'000, true, true, 14.0), ch("B", 100'500'000, true, false),
          ch("C", 100'900'000, true, false)};
}

}  // namespace

TEST_CASE("scan hop policy: disabled never moves", "[scan][hop]") {
  ScanHopPolicy p;
  const auto d = p.decide(twoOccupiedFree(), 100'000'000, 1000);
  CHECK(d.kind == ScanHopPolicy::Kind::Idle);
  CHECK_FALSE(d.retune);
  CHECK(d.channel == -1);
}

TEST_CASE("scan hop policy: strongest hit becomes the dwell target", "[scan][hop]") {
  ScanHopPolicy p;
  p.setEnabled(true);
  p.setDwellMs(1500);
  const auto res = twoOccupiedFree();

  const auto d = p.decide(res, 100'000'000, 1000);
  CHECK(d.kind == ScanHopPolicy::Kind::Dwell);
  CHECK(d.channel == 0);
  CHECK(d.target_center_hz == 99'700'000ULL);
  CHECK(d.retune);  // 与当前中心不同 → 需要重调
  CHECK(p.dwellingChannel() == 0);
  CHECK(p.dwells() == 1);
  CHECK_FALSE(d.reason.isEmpty());
}

TEST_CASE("scan hop policy: stays put inside the dwell window", "[scan][hop]") {
  ScanHopPolicy p;
  p.setEnabled(true);
  p.setDwellMs(1000);
  const auto res = twoOccupiedFree();

  REQUIRE(p.decide(res, 100'000'000, 0).kind == ScanHopPolicy::Kind::Dwell);
  // 驻留期内即使别处冒出更强的信号也不换（否则会在两个峰之间来回抖）
  std::vector<ScanResult> flip = {ch("A", 99'700'000, true, true, 5.0),
                                  ch("B", 100'500'000, true, true, 30.0),
                                  ch("C", 100'900'000, true, false)};
  const auto hold = p.decide(flip, 99'700'000, 600);
  CHECK(hold.kind == ScanHopPolicy::Kind::Hold);
  CHECK(hold.channel == 0);
  CHECK_FALSE(hold.retune);
  CHECK(p.dwells() == 1);  // 没重新起驻留

  // 到期后才允许再判
  const auto after = p.decide(flip, 99'700'000, 1000);
  CHECK(after.kind == ScanHopPolicy::Kind::Dwell);
  CHECK(after.channel == 1);
  CHECK(after.target_center_hz == 100'500'000ULL);
  CHECK(after.retune);
}

TEST_CASE("scan hop policy: nothing detected walks the presets in order", "[scan][hop]") {
  ScanHopPolicy p;
  p.setEnabled(true);
  p.setDwellMs(500);
  std::vector<ScanResult> idle = {ch("A", 99'700'000, true, false),
                                  ch("B", 100'500'000, true, false),
                                  ch("C", 100'900'000, true, false)};

  const auto d0 = p.decide(idle, 100'000'000, 0);
  CHECK(d0.kind == ScanHopPolicy::Kind::Hop);
  CHECK(d0.channel == 0);
  const auto d1 = p.decide(idle, d0.target_center_hz, 1000);
  CHECK(d1.kind == ScanHopPolicy::Kind::Hop);
  CHECK(d1.channel == 1);  // 轮询前进，不原地反复跳同一格
  const auto d2 = p.decide(idle, d1.target_center_hz, 2000);
  CHECK(d2.channel == 2);
  const auto d3 = p.decide(idle, d2.target_center_hz, 3000);
  CHECK(d3.channel == 0);  // 回绕
  CHECK(p.hops() == 4);
}

TEST_CASE("scan hop policy: out-of-band presets are never chosen", "[scan][hop]") {
  ScanHopPolicy p;
  p.setEnabled(true);
  std::vector<ScanResult> all_out = {ch("A", 99'700'000, false, false),
                                     ch("B", 100'500'000, false, false)};
  const auto d = p.decide(all_out, 100'000'000, 0);
  CHECK(d.kind == ScanHopPolicy::Kind::Idle);
  CHECK_FALSE(d.retune);
  CHECK(p.hops() == 0);

  // 唯一一条带外：明说"跳了也看不到"，而不是给个假目标
  std::vector<ScanResult> one_out = {ch("A", 102'000'000, false, false)};
  const auto d2 = p.decide(one_out, 100'000'000, 0);
  CHECK(d2.kind == ScanHopPolicy::Kind::Idle);
}

TEST_CASE("scan hop policy: empty results and reset", "[scan][hop]") {
  ScanHopPolicy p;
  p.setEnabled(true);
  CHECK(p.decide({}, 100'000'000, 0).kind == ScanHopPolicy::Kind::Idle);

  p.decide(twoOccupiedFree(), 100'000'000, 0);
  CHECK(p.dwellingChannel() == 0);
  p.reset();
  CHECK(p.dwellingChannel() == -1);
  CHECK(p.hops() == 0);
  CHECK(p.dwells() == 0);

  // 关掉开关必须清状态，否则下次开启还带着旧驻留
  p.setEnabled(true);
  p.setEnabled(false);
  CHECK(p.dwellingChannel() == -1);
}

TEST_CASE("source tuneTo contract: unstreaming source refuses honestly", "[scan][hop]") {
  // IIqSource 默认不支持；文件源没实现 → false；rtl_tcp 未进流态 → false。
  // 关键是「不许返回 true 但其实没调」——UI 靠这个决定要不要显示未跳频。
  class Plain : public radio::iq::IIqSource {
   public:
    bool open(std::string*) override { return true; }
    void close() override {}
    bool isOpen() const override { return true; }
    double sampleRate() const override { return 2'400'000.0; }
    uint64_t centerFrequency() const override { return 100'000'000; }
    bool readBlock(radio::iq::IqBlock&) override { return false; }
  } plain;
  CHECK_FALSE(plain.tuneTo(101'000'000));
}
