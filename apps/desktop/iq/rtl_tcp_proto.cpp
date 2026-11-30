// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/rtl_tcp_proto.cpp
#include "iq/rtl_tcp_proto.h"

#include <cstring>

namespace radio::iq::rtltcp {
namespace {

uint32_t be32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

}  // namespace

DongleInfo parseDongleInfo(std::span<const uint8_t, 12> p) {
  DongleInfo info;
  if (std::memcmp(p.data(), "RTL0", 4) != 0) return info;
  info.ok = true;
  info.tuner_type = be32(p.data() + 4);
  info.tuner_gain_count = be32(p.data() + 8);
  return info;
}

std::array<uint8_t, 5> command(uint8_t cmd, uint32_t param) {
  return {cmd, static_cast<uint8_t>(param >> 24), static_cast<uint8_t>(param >> 16),
          static_cast<uint8_t>(param >> 8), static_cast<uint8_t>(param)};
}

}  // namespace radio::iq::rtltcp
