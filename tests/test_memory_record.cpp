// SPDX-License-Identifier: AGPL-3.0-or-later
// W7.4a 第一刀：IC-705 内存写记录构造器，逐字节对账真机捕获帧。
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "apps/desktop/core/civ.h"
#include "apps/desktop/core/memory_record.h"

namespace {

using radio::core::civ::MemoryWriteFields;

std::string toHex(const std::vector<uint8_t>& v) {
  static const char* kDigits = "0123456789abcdef";
  std::string s;
  s.reserve(v.size() * 2);
  for (uint8_t b : v) {
    s.push_back(kDigits[b >> 4]);
    s.push_back(kDigits[b & 0x0F]);
  }
  return s;
}

// 上游 rigplane-core tests/fixtures/ic705_memory_calibration.json 的
// encoder_frames.dtcs_023_accepted.tx：2026-10-28 从真 IC-705 走 CI-V(USB) 抓取，
// 电台回 FE FE E0 A4 FB FD（FB = ACK）。我们的编码器必须产出逐字节相同的帧。
constexpr const char* kAckedWriteTx =
    "fefea4e01a000001009900000061460105010111000012300008850000230000"
    "0000202020202020202020202020202020202020202020202020000061460105"
    "0101110000123000088500002300000000202020202020202020202020202020"
    "2020202020202020204b3447534f2020202020202020202020fd";

// 同上文件里 replayed_write.tx 的 record 部分（电台自己存的那条，含 CQCQCQ 呼号位）
constexpr const char* kStoredRecordFreq = "0000974601";

MemoryWriteFields ackedCase() {
  MemoryWriteFields f;
  f.group = 1;
  f.channel = 99;
  f.freq_hz = 146'610'000;
  f.mode = 0x05;
  f.filter = 1;
  f.data_mode = 1;
  f.duplex = 1;
  f.tone_mode = 1;
  f.tone_centihz = 12300;  // 123.0 Hz
  f.tsql_centihz = 8850;   // 88.5 Hz
  f.dtcs_code = 23;        // 023
  f.dtcs_polarity = 0;
  f.duplex_offset_hz = 0;
  f.callsigns = "";        // 空 → 全 0x20
  f.name = "K4GSO";
  return f;
}

}  // namespace

TEST_CASE("memory record: byte-exact against the captured ACKed write", "[memory][record]") {
  const auto frame = radio::core::civ::buildMemoryWriteFrame(ackedCase(), 0xA4, 0xE0);
  REQUIRE_FALSE(frame.empty());
  CHECK(frame.size() == 122);
  INFO("ours header+addr = " << toHex({frame.begin(), frame.begin() + 10})
                             << " want = fe fe a4 e0 1a 00 00 01 00 99");
  INFO("ours block1      = " << toHex({frame.begin() + 11, frame.begin() + 58}) << '\n'
                             << "  want block1  = "
                             << std::string(kAckedWriteTx).substr(22, 94));
  INFO("ours name        = " << toHex({frame.begin() + 106, frame.end()}) << "  want = "
                             << std::string(kAckedWriteTx).substr(212));
  CHECK(toHex(frame) == kAckedWriteTx);
}

TEST_CASE("memory record: shape is select + block x2 + name", "[memory][record]") {
  const auto rec = radio::core::civ::buildMemoryWriteRecord(ackedCase());
  REQUIRE(rec.size() == static_cast<size_t>(radio::core::civ::kMemoryRecordLength));
  CHECK(rec[0] == 0x00);  // select 恒 0
  // 两份块必须逐字节相同（TX/split 那份按指南填同样数据）
  const std::vector<uint8_t> block1(rec.begin() + 1, rec.begin() + 1 + 47);
  const std::vector<uint8_t> block2(rec.begin() + 48, rec.begin() + 48 + 47);
  CHECK(block1 == block2);
  // name 落在两份块之后：95..110
  CHECK(rec[95] == 'K');
  CHECK(rec[96] == '4');
  CHECK(rec[97] == 'G');
  CHECK(rec[98] == 'S');
  CHECK(rec[99] == 'O');
  CHECK(rec[110] == 0x20);  // 空格补齐
}

TEST_CASE("memory record: field offsets and encodings", "[memory][record]") {
  const auto rec = radio::core::civ::buildMemoryWriteRecord(ackedCase());
  REQUIRE(rec.size() == 111);
  const auto slice = [&](int off, int len) {
    return toHex(std::vector<uint8_t>(rec.begin() + 1 + off, rec.begin() + 1 + off + len));
  };
  CHECK(slice(0, 5) == "0000614601");   // frequency：5B BCD LSB-first
  CHECK(slice(5, 1) == "05");           // mode：裸 CI-V 码，不是 BCD
  CHECK(slice(6, 1) == "01");           // filter：裸字节
  CHECK(slice(7, 1) == "01");           // data_mode
  CHECK(slice(8, 1) == "11");           // duplex_tone = (duplex<<4)|tone_mode
  CHECK(slice(9, 1) == "00");           // digital_squelch fixed
  CHECK(slice(10, 3) == "001230");      // tone：0.1 Hz 单位 3B BCD
  CHECK(slice(13, 3) == "000885");      // tsql
  CHECK(slice(16, 3) == "000023");      // dtcs = 极性 + 023
  CHECK(slice(19, 1) == "00");          // dv_code fixed
  CHECK(slice(20, 3) == "000000");      // duplex_offset
  CHECK(slice(23, 24) == "202020202020202020202020202020202020202020202020");  // callsigns 全 0x20
}

TEST_CASE("memory record: radio defaults fill unset tone and dtcs", "[memory][record]") {
  auto f = ackedCase();
  f.tone_centihz.reset();
  f.tsql_centihz.reset();
  f.dtcs_code.reset();
  const auto rec = radio::core::civ::buildMemoryWriteRecord(f);
  REQUIRE(rec.size() == 111);
  const auto at = [&](int off, int len) {
    return toHex(std::vector<uint8_t>(rec.begin() + off, rec.begin() + off + len));
  };
  CHECK(at(11, 3) == "000885");  // 未给 → 88.5 Hz（default_tone_centihz = 8850）
  CHECK(at(14, 3) == "000885");
  CHECK(at(17, 3) == "000023");  // 未给 → 电台自己的 023
}

TEST_CASE("memory record: duplex offset is 100 Hz BCD little endian", "[memory][record]") {
  auto f = ackedCase();
  f.duplex_offset_hz = 600'000;
  const auto rec = radio::core::civ::buildMemoryWriteRecord(f);
  REQUIRE(rec.size() == 111);
  CHECK(toHex(std::vector<uint8_t>(rec.begin() + 21, rec.begin() + 24)) == "006000");
}

TEST_CASE("memory record: stored record frequency decodes as expected", "[memory][record]") {
  // 捕获里电台自己存的那条 record 频率位是 0000974601（LSB-first BCD = 146.970 MHz）。
  // 这条断言钉的是我们的 freqToBcd5 与线上口径一致。
  const auto bcd = radio::core::civ::freqToBcd5(146'970'000);
  REQUIRE(bcd.has_value());
  CHECK(toHex(std::vector<uint8_t>(bcd->begin(), bcd->end())) == kStoredRecordFreq);
}

TEST_CASE("memory record: refuses values the real radio NAKs", "[memory][record]") {
  // 真机证据：全零 DTCS 与未设 TSQL 都回 FE FE E0 A4 FA FD（FA = NAK）。
  // 所以这两种必须在本地就拒发，不能把帧丢给电台。
  {
    auto f = ackedCase();
    f.dtcs_code = 0;
    CHECK(radio::core::civ::buildMemoryWriteFrame(f, 0xA4, 0xE0).empty());
    CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  }
  {
    auto f = ackedCase();
    f.tsql_centihz = 0;
    CHECK(radio::core::civ::buildMemoryWriteFrame(f, 0xA4, 0xE0).empty());
  }
  {
    auto f = ackedCase();
    f.group = -1;  // 上游：不给 group 直接拒，绝不静默写 group 0
    CHECK(radio::core::civ::buildMemoryWriteFrame(f, 0xA4, 0xE0).empty());
  }
}

TEST_CASE("memory record: validates ranges before emitting any byte", "[memory][record]") {
  auto f = ackedCase();
  CHECK(radio::core::civ::validateMemoryWrite(f).empty());  // 基线用例本身必须合法

  f.filter = 0;
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.filter = 4;
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.filter = 1;

  f.duplex = 3;
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.duplex = 1;

  f.duplex_offset_hz = 150;  // 不是 100 的倍数
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.duplex_offset_hz = 0;

  f.dtcs_polarity = 0xFD;  // CI-V 帧结束符，会提前截断帧
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.dtcs_polarity = 0;

  f.name = "K4\xffSO";  // 非 ASCII
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.name = "K4GSO";

  f.freq_hz = 1'000'000'000;  // 超 max_hz
  CHECK_FALSE(radio::core::civ::validateMemoryWrite(f).empty());
  f.freq_hz = 146'610'000;

  CHECK(radio::core::civ::validateMemoryWrite(f).empty());  // 恢复原样后必须通过
}
