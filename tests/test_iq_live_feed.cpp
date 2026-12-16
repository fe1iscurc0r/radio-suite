// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-276 P4/P5 实时化：IqLiveFeed 的确定性单测（dt 注入，不靠墙钟）
#include <catch2/catch_test_macros.hpp>

#include <complex>
#include <memory>
#include <string>
#include <vector>

#include "app/iq_live_feed.h"
#include "dsp/digital_signal.h"
#include "dsp/signal_quality.h"
#include "iq/iq_source.h"

namespace {

using radio::iq::IIqSource;
using radio::iq::IqBlock;

// 可控假源：块数、块长、起始 seq（可留空洞）、采样率都可设
class FakeSource : public IIqSource {
 public:
  FakeSource(double fs, size_t block_samples, int blocks, uint64_t seq_base = 0)
      : fs_(fs), block_samples_(block_samples), blocks_(blocks), seq_base_(seq_base) {}

  bool open(std::string* error) override {
    (void)error;
    opened_ = true;
    return true;
  }
  void close() override { opened_ = false; }
  bool isOpen() const override { return opened_; }
  double sampleRate() const override { return fs_; }
  uint64_t centerFrequency() const override { return 100'000'000ULL; }

  bool readBlock(IqBlock& out) override {
    if (delivered_ >= blocks_) return false;
    out.samples.assign(block_samples_, std::complex<float>(0.5f, -0.25f));
    out.seq = seq_base_ + delivered_;
    out.timestamp_ms = delivered_ * 8;
    ++delivered_;
    return true;
  }

  // 下一次交付把 seq 抬高 n，模拟丢块
  void skip(uint64_t n) { seq_base_ += n; }

 private:
  double fs_;
  size_t block_samples_;
  int blocks_;
  uint64_t seq_base_;
  bool opened_ = false;
  size_t delivered_ = 0;
};

}  // namespace

TEST_CASE("live feed: fills window only when enough samples arrived", "[iq][live]") {
  using radio::app::IqLiveFeed;
  IqLiveFeed feed;
  // 没设源：Idle，不造假数据
  REQUIRE(feed.pump(33) == IqLiveFeed::Pump::Idle);

  auto src = std::make_unique<FakeSource>(48'000.0, 512, 100);
  feed.setSource(std::move(src));
  std::string err;
  // 未 start：仍然 Idle（窗口长度未定）
  REQUIRE(feed.pump(33) == IqLiveFeed::Pump::Idle);
  REQUIRE(feed.start(&err, 1024, 1000));

  // 一拍预算 48000*33/1000 ≈ 1584 样本；源按 512 一块交付，
  // 所以会取满 4 块（2048）才停 —— 块粒度导致的超额是设计内的，不是 bug
  CHECK(feed.pump(33) == IqLiveFeed::Pump::Ready);
  CHECK(feed.window().size() == 1024);
  CHECK(feed.blocksConsumed() == 4);
  CHECK(feed.samplesConsumed() == 4 * 512);
  CHECK(feed.seqGaps() == 0);
  CHECK(feed.centerFrequency() == 100'000'000ULL);
}

TEST_CASE("live feed: counts sequence gaps as dropped blocks", "[iq][live]") {
  using radio::app::IqLiveFeed;
  IqLiveFeed feed;
  auto src = std::make_unique<FakeSource>(48'000.0, 256, 50);
  auto* raw = src.get();
  feed.setSource(std::move(src));
  std::string err;
  REQUIRE(feed.start(&err, 512, 1000));

  REQUIRE(feed.pump(33) == IqLiveFeed::Pump::Ready);  // seq 0,1
  raw->skip(4);                                       // 下一块 seq 跳到 6 → 缺 3 块
  REQUIRE(feed.pump(33) == IqLiveFeed::Pump::Ready);
  CHECK(feed.seqGaps() == 4);  // 如实计入，不许把丢块说成没丢
}

TEST_CASE("live feed: backlog trimming is counted as dropped samples", "[iq][live]") {
  using radio::app::IqLiveFeed;
  IqLiveFeed feed;
  // 块很大：一拍就能灌进远超 4 窗的缓冲
  auto src = std::make_unique<FakeSource>(48'000.0, 40'000, 10);
  feed.setSource(std::move(src));
  std::string err;
  REQUIRE(feed.start(&err, 1024, 1000));
  REQUIRE(feed.pump(100) == IqLiveFeed::Pump::Ready);
  CHECK(feed.samplesDropped() > 0);
  CHECK(feed.window().size() == 1024);
}

TEST_CASE("live feed: waiting when the source has nothing new", "[iq][live]") {
  using radio::app::IqLiveFeed;
  IqLiveFeed feed;
  auto src = std::make_unique<FakeSource>(48'000.0, 256, 1);  // 只给一块
  feed.setSource(std::move(src));
  std::string err;
  REQUIRE(feed.start(&err, 4096, 1000));
  // 一块 256 < 4096 → 数据不足是 Waiting，不是错误也不是假窗口
  CHECK(feed.pump(20) == IqLiveFeed::Pump::Waiting);
  CHECK(feed.window().empty());
  CHECK(feed.pump(20) == IqLiveFeed::Pump::Waiting);  // 源已干涸
}

TEST_CASE("live feed: real-time QPSK through the feed still locks", "[iq][live][p4]") {
  using radio::app::IqLiveFeed;
  // 端到端判据：合成 QPSK → 按块灌进实时核 → 取实时窗 → 分析器仍判 LOCK。
  // 这一步把 P4 从「只能喂合成数组」变成「能接块流」，且完全可离线复跑。
  const double fs = 48'000.0;
  const int sps = 8;
  const auto signal = radio::dsp::generateDigitalSignal(
      radio::dsp::DigitalModulation::Qpsk, fs, sps, 2048, 30, 0, 0.37, 11);
  REQUIRE(signal.size() >= 4096);

  class SignalSource : public IIqSource {
   public:
    SignalSource(std::vector<std::complex<float>> s, double fs) : data_(std::move(s)), fs_(fs) {}
    bool open(std::string*) override { return true; }
    void close() override {}
    bool isOpen() const override { return true; }
    double sampleRate() const override { return fs_; }
    uint64_t centerFrequency() const override { return 0; }
    bool readBlock(IqBlock& out) override {
      if (pos_ >= data_.size()) return false;
      const size_t n = std::min<size_t>(600, data_.size() - pos_);
      out.samples.assign(data_.begin() + static_cast<long>(pos_),
                         data_.begin() + static_cast<long>(pos_ + n));
      out.seq = seq_++;
      pos_ += n;
      return true;
    }

   private:
    std::vector<std::complex<float>> data_;
    double fs_;
    size_t pos_ = 0;
    uint64_t seq_ = 0;
  };

  IqLiveFeed feed;
  feed.setSource(std::make_unique<SignalSource>(signal, fs));
  std::string err;
  REQUIRE(feed.start(&err, 4096, 1000));
  // 需要攒够 4096 样本才出第一窗
  CHECK(feed.pump(90) == IqLiveFeed::Pump::Ready);
  REQUIRE(feed.window().size() == 4096);

  const auto q = radio::dsp::analyzeDigitalSignal(feed.window(), fs,
                                                  radio::dsp::DigitalModulation::Qpsk, sps);
  CHECK(q.locked);
  CHECK(q.quality > 50.0);
  CHECK_FALSE(q.constellation.empty());
}

TEST_CASE("live feed: source spec factory rejects empty without touching disk", "[iq][live]") {
  std::string err;
  CHECK_FALSE(radio::app::createIqSourceFromSpec("", 0.0, 0, &err));
  CHECK_FALSE(err.empty());
  // 不存在的文件必须失败返回，而不是给个开着的空源
  CHECK_FALSE(radio::app::createIqSourceFromSpec("file:Z:/definitely/not/here.cu8", 0.0, 0, &err));
}
