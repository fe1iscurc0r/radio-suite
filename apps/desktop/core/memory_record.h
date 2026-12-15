// SPDX-License-Identifier: AGPL-3.0-or-later
// IC-705 内存写记录（CI-V 1A 00）的表驱动构造器 —— WO-275 §17 W7.4a 第一刀。
//
// 形状与取值依据：docs/engine/ic705-memory-write-3644.md
// （字段表与端序按上游 ic705.toml [memory.write_layout] + 2026-10-28 真机捕获帧核对）。
// 本模块是纯函数：不接线、不改现有写路径，接线在下一笔单独提交。
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace radio::core::civ {

// record = select(1) + 块(47)×2 + 名(16) = 111 字节
inline constexpr int kMemoryRecordLength = 111;
inline constexpr int kMemoryBlockLength = 47;
inline constexpr int kMemoryNameLength = 16;
inline constexpr int kMemoryCopies = 2;
// 未设亚音时电台自己存的默认值（ic705.toml default_tone_centihz）
inline constexpr int kMemoryDefaultToneCentihz = 8850;
inline constexpr int kMemoryDefaultDtcsCode = 23;

struct MemoryWriteFields {
  int group = -1;   // 0-99；-1 表示"未给"，必须拒写（上游：绝不静默写 group 0）
  int channel = -1;  // 0-99
  // 注：IC-705 的 write_layout 字段表里没有 scan，select 字节恒 0，故此处不设该字段。
  uint64_t freq_hz = 0;
  uint8_t mode = 0;  // 裸 CI-V 模式码（3.6.5 起不再 BCD）
  int filter = 0;    // 必须 1-3
  int data_mode = 0;  // 0-1
  int duplex = 0;     // 0-2（本电台无 RPS）
  int tone_mode = 0;  // 半字节
  std::optional<int> tone_centihz;   // 未给 → 8850
  std::optional<int> tsql_centihz;   // 未给 → 8850
  std::optional<int> dtcs_code;      // 三位八进制 001-777；未给 → 023
  int dtcs_polarity = 0;             // 0-0xFF，且不得为 0xFD（CI-V 帧结束符）
  uint32_t duplex_offset_hz = 0;     // 100 Hz 的整数倍
  std::string callsigns;             // 24 字节；空 = 全 0x20
  std::string name;                  // ≤16 可打印 ASCII

  bool operator==(const MemoryWriteFields&) const = default;
};

// 校验。通过返回空串；否则返回可直接进日志的原因。
// 电台侧对全零 DTCS / 未设 TSQL 回 NAK（真机捕获证实），所以这两种在本地就拒，不发帧。
std::string validateMemoryWrite(const MemoryWriteFields& f);

// 产出 111 字节 record。校验不过返回空 vector。
std::vector<uint8_t> buildMemoryWriteRecord(const MemoryWriteFields& f);

// 产出完整 CI-V 帧（FE FE <radio> <ctrl> 1A 00 <addr4> <record111> FD）。
// 校验不过返回空 vector —— 调用方不得把空帧发出去。
std::vector<uint8_t> buildMemoryWriteFrame(const MemoryWriteFields& f,
                                           uint8_t to, uint8_t from);

}  // namespace radio::core::civ
