// SPDX-License-Identifier: AGPL-3.0-or-later
#include "core/memory_record.h"

#include <algorithm>

#include "core/civ.h"

namespace radio::core::civ {
namespace {

// 打包 BCD：value 的十进制数字从低位起两位一字节。
// msb_first=false 时再整体反转（LSB-first，与本仓 freqToBcd5 同口径）。
std::vector<uint8_t> bcdBytes(uint64_t value, int bytes, bool msb_first) {
  std::vector<uint8_t> out(bytes, 0);
  for (int i = bytes - 1; i >= 0; --i) {
    const uint64_t lo = value % 10;
    value /= 10;
    const uint64_t hi = value % 10;
    value /= 10;
    out[static_cast<size_t>(i)] = static_cast<uint8_t>((hi << 4) | lo);
  }
  if (!msb_first) std::reverse(out.begin(), out.end());
  return out;
}

constexpr int kSelectLen = 1;
constexpr int kOffsetFrequency = 1;
constexpr int kOffsetMode = 6;
constexpr int kOffsetFilter = 7;
constexpr int kOffsetDataMode = 8;
constexpr int kOffsetDuplexTone = 9;
constexpr int kOffsetDigitalSquelch = 10;
constexpr int kOffsetTone = 11;
constexpr int kOffsetTsql = 14;
constexpr int kOffsetDtcs = 17;
constexpr int kOffsetDvCode = 20;
constexpr int kOffsetDuplexOffset = 21;
constexpr int kOffsetCallsigns = 24;
constexpr int kCallsignsLen = 24;
constexpr int kBlockEnd = 48;  // 块 = record[1..47]，name 起于第 2 份之后
constexpr uint8_t kCivFrameEnd = 0xFD;

std::string checkTone(const std::optional<int>& centihz, const char* what) {
  const int v = centihz.value_or(kMemoryDefaultToneCentihz);
  if (v <= 0) return std::string(what) + " must be a positive centi-Hz value";
  if (v % 10) return std::string(what) + " must be representable in 0.1 Hz steps";
  if (v / 10 > 999999) return std::string(what) + " exceeds the 3-byte BCD field";
  return {};
}

void place(std::vector<uint8_t>& rec, size_t at, const std::vector<uint8_t>& bytes) {
  for (size_t i = 0; i < bytes.size(); ++i) {
    if (at + i >= rec.size()) return;
    rec[at + i] = bytes[i];
  }
}

}  // namespace

std::string validateMemoryWrite(const MemoryWriteFields& f) {
  if (f.group < 0) return "memory group is required (refusing to write group 0 silently)";
  if (f.group > 99) return "group must be 0-99";
  if (f.channel < 0 || f.channel > 99) return "channel must be 0-99";
  if (f.freq_hz == 0) return "frequency must be positive";
  if (f.freq_hz > 999999999ULL) return "frequency exceeds the layout limit";
  if (!freqToBcd5(f.freq_hz)) return "frequency is not 10-digit BCD encodable";
  if (f.filter < 1 || f.filter > 3) return "filter must be 1-3";
  if (f.data_mode < 0 || f.data_mode > 1) return "data mode must be 0-1";
  if (f.duplex < 0 || f.duplex > 2) return "duplex must be 0-2 (no RPS on this radio)";
  if (f.tone_mode < 0 || f.tone_mode > 15) return "tone mode must be a half byte";
  if (auto err = checkTone(f.tone_centihz, "tone"); !err.empty()) return err;
  if (auto err = checkTone(f.tsql_centihz, "tsql"); !err.empty()) return err;
  const int dtcs = f.dtcs_code.value_or(kMemoryDefaultDtcsCode);
  if (dtcs < 1 || dtcs > 777) return "dtcs code must be three octal digits 001-777";
  for (int v = dtcs; v > 0; v /= 10) {
    if (v % 10 > 7) return "dtcs code digits must be 0-7";
  }
  if (f.dtcs_polarity == kCivFrameEnd) return "dtcs polarity 0xFD is the CI-V frame terminator";
  if (f.duplex_offset_hz % 100) return "duplex offset must be a multiple of 100 Hz";
  if (f.duplex_offset_hz / 100 > 999999ULL) return "duplex offset exceeds the 3-byte field";
  if (f.callsigns.size() > kCallsignsLen) return "callsigns longer than 24 bytes";
  if (f.name.size() > kMemoryNameLength) return "name longer than 16 characters";
  for (unsigned char c : f.name) {
    if (c < 0x20 || c > 0x7E) return "name must be printable ASCII";
  }
  return {};
}

std::vector<uint8_t> buildMemoryWriteRecord(const MemoryWriteFields& f) {
  if (!validateMemoryWrite(f).empty()) return {};

  const auto freq = freqToBcd5(f.freq_hz);  // 5B LSB-first
  std::vector<uint8_t> freq_bytes(freq->begin(), freq->end());
  const std::vector<uint8_t> mode{f.mode};
  const std::vector<uint8_t> filter{static_cast<uint8_t>(f.filter)};
  const std::vector<uint8_t> data_mode{static_cast<uint8_t>(f.data_mode)};
  const std::vector<uint8_t> duplex_tone{
      static_cast<uint8_t>((f.duplex << 4) | (f.tone_mode & 0x0F))};
  const std::vector<uint8_t> digital_squelch{0x00};
  const auto tone = bcdBytes(static_cast<uint64_t>(f.tone_centihz.value_or(kMemoryDefaultToneCentihz) / 10), 3, true);
  const auto tsql = bcdBytes(static_cast<uint64_t>(f.tsql_centihz.value_or(kMemoryDefaultToneCentihz) / 10), 3, true);
  const int dtcs = f.dtcs_code.value_or(kMemoryDefaultDtcsCode);
  // 3 字节：极性字节 + 高位恒 0 的打包 BCD 码（真机捕获 00 00 23 = 码 023）
  std::vector<uint8_t> dtcs_bytes{static_cast<uint8_t>(f.dtcs_polarity)};
  const auto dtcs_bcd = bcdBytes(static_cast<uint64_t>(dtcs), 2, true);
  dtcs_bytes.insert(dtcs_bytes.end(), dtcs_bcd.begin(), dtcs_bcd.end());
  const std::vector<uint8_t> dv_code{0x00};
  const auto duplex_offset = bcdBytes(f.duplex_offset_hz / 100, 3, false);
  std::vector<uint8_t> callsigns(kCallsignsLen, 0x20);
  for (size_t i = 0; i < f.callsigns.size(); ++i) callsigns[i] =
      static_cast<uint8_t>(f.callsigns[i]);
  std::vector<uint8_t> name(kMemoryNameLength, 0x20);
  for (size_t i = 0; i < f.name.size(); ++i) name[i] = static_cast<uint8_t>(f.name[i]);

  std::vector<uint8_t> rec(static_cast<size_t>(kMemoryRecordLength), 0x00);
  rec[0] = 0x00;  // select
  for (int copy = 0; copy < kMemoryCopies; ++copy) {
    const size_t base = kSelectLen + static_cast<size_t>(copy) * kMemoryBlockLength;
    const auto at = [&](int off) { return base + static_cast<size_t>(off - kSelectLen); };
    place(rec, at(kOffsetFrequency), freq_bytes);
    place(rec, at(kOffsetMode), mode);
    place(rec, at(kOffsetFilter), filter);
    place(rec, at(kOffsetDataMode), data_mode);
    place(rec, at(kOffsetDuplexTone), duplex_tone);
    place(rec, at(kOffsetDigitalSquelch), digital_squelch);
    place(rec, at(kOffsetTone), tone);
    place(rec, at(kOffsetTsql), tsql);
    place(rec, at(kOffsetDtcs), dtcs_bytes);
    place(rec, at(kOffsetDvCode), dv_code);
    place(rec, at(kOffsetDuplexOffset), duplex_offset);
    place(rec, at(kOffsetCallsigns), callsigns);
  }
  // name 落在两份块之后（上游：offset ≥ 块尾的字段要加 shift）
  place(rec, static_cast<size_t>(kSelectLen) + kMemoryBlockLength * kMemoryCopies, name);
  return rec;
}

std::vector<uint8_t> buildMemoryWriteFrame(const MemoryWriteFields& f, uint8_t to,
                                           uint8_t from) {
  const auto record = buildMemoryWriteRecord(f);
  if (record.empty()) return {};
  std::vector<uint8_t> out;
  out.reserve(6 + 4 + record.size() + 1);
  out.push_back(0xFE);
  out.push_back(0xFE);
  out.push_back(to);
  out.push_back(from);
  out.push_back(kCmdMenu);
  out.push_back(kSubMemoryContents);
  const auto group = bcdBytes(static_cast<uint64_t>(f.group), 2, true);
  const auto channel = bcdBytes(static_cast<uint64_t>(f.channel), 2, true);
  out.insert(out.end(), group.begin(), group.end());
  out.insert(out.end(), channel.begin(), channel.end());
  out.insert(out.end(), record.begin(), record.end());
  out.push_back(kCivFrameEnd);
  return out;
}

}  // namespace radio::core::civ
