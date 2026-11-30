// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_wav.cpp
#include "dsp/iq_wav.h"

#include <cstring>

namespace radio::dsp {
namespace {

uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t u16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

bool tag(const uint8_t* p, const char* t) { return std::memcmp(p, t, 4) == 0; }

}  // namespace

std::optional<IqWavInfo> iqParseWav(const uint8_t* data, size_t size) {
  if (size < 12 || !tag(data, "RIFF") || !tag(data + 8, "WAVE")) return std::nullopt;

  bool have_fmt = false;
  uint16_t audio_format = 0;
  uint16_t channels = 0;
  uint32_t rate = 0;
  uint16_t bits = 0;

  size_t off = 12;
  while (off + 8 <= size) {
    const uint32_t len = u32(data + off + 4);
    const size_t body = off + 8;
    if (body + len > size) break;
    if (tag(data + off, "fmt ") && len >= 16) {
      audio_format = u16(data + body);
      channels = u16(data + body + 2);
      rate = u32(data + body + 4);
      bits = u16(data + body + 14);
      have_fmt = true;
    } else if (tag(data + off, "data")) {
      if (!have_fmt) return std::nullopt;
      IqFormatSpec spec;
      if (audio_format == 1 && channels == 2 && bits == 16) {
        spec.format = IqFormat::Ci16;
        spec.big_endian = false;
      } else if (audio_format == 3 && channels == 2 && bits == 32) {
        spec.format = IqFormat::Cf32;
        spec.big_endian = false;
      } else {
        return std::nullopt;  // 单声道或非 16/32 位不当作 IQ
      }
      IqWavInfo info;
      info.spec = spec;
      info.data_offset = body;
      info.data_bytes = len;
      info.sample_rate = rate;
      return info;
    }
    off = body + len + (len & 1);  // RIFF 块按偶数字节对齐
  }
  return std::nullopt;
}

}  // namespace radio::dsp
