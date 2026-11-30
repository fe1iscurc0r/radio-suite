// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/rtl_tcp_proto.h — rtl_tcp 线协议（纯标准库）
//
// 依据 osmocom rtl-sdr 的 src/rtl_tcp.c（GPL-2.0-or-later，仅取协议事实，
// 未复制代码）：
//   连接后服务端先发 12 字节 dongle info："RTL0" + tuner_type + gain_count，
//   两个 u32 均大端；之后数据流为裸 cu8（无分块头）。
//   客户端命令为 5 字节 packed {u8 cmd; u32 param(BE)}。
#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace radio::iq::rtltcp {

inline constexpr uint16_t kDefaultPort = 1234;

enum Cmd : uint8_t {
  kSetFrequency = 0x01,
  kSetSampleRate = 0x02,
  kSetGainMode = 0x03,
  kSetGain = 0x04,
  kSetPpm = 0x05,
  kSetBiasTee = 0x0E,
};

struct DongleInfo {
  bool ok = false;
  uint32_t tuner_type = 0;
  uint32_t tuner_gain_count = 0;
};

DongleInfo parseDongleInfo(std::span<const uint8_t, 12> p);

std::array<uint8_t, 5> command(uint8_t cmd, uint32_t param);

}  // namespace radio::iq::rtltcp
