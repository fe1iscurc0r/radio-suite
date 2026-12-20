// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_format.cpp
#include "dsp/iq_format.h"

#include <cstring>

namespace radio::dsp {
namespace {

uint16_t readU16(const uint8_t* p, bool be) {
  return be ? static_cast<uint16_t>((p[0] << 8) | p[1])
            : static_cast<uint16_t>((p[1] << 8) | p[0]);
}

float readF32(const uint8_t* p, bool be) {
  uint32_t v = be ? (static_cast<uint32_t>(p[0]) << 24) |
                        (static_cast<uint32_t>(p[1]) << 16) |
                        (static_cast<uint32_t>(p[2]) << 8) | p[3]
                  : (static_cast<uint32_t>(p[3]) << 24) |
                        (static_cast<uint32_t>(p[2]) << 16) |
                        (static_cast<uint32_t>(p[1]) << 8) | p[0];
  float f;
  std::memcpy(&f, &v, sizeof f);
  return f;
}

}  // namespace

size_t iqBytesPerComplex(IqFormatSpec spec) {
  switch (spec.format) {
    case IqFormat::Cu8:
    case IqFormat::Cs8:
      return 2;
    case IqFormat::Ci16:
    case IqFormat::Cu16:
      return 4;
    case IqFormat::Cf32:
      return 8;
  }
  return 0;
}

std::optional<IqFormatSpec> iqFormatFromString(std::string_view s) {
  bool be = false;
  if (s.size() >= 3 && s.substr(s.size() - 3) == "_be") {
    be = true;
    s.remove_suffix(3);
  } else if (s.size() >= 3 && s.substr(s.size() - 3) == "_le") {
    s.remove_suffix(3);
  }
  IqFormatSpec spec;
  spec.big_endian = be;
  if (s == "cu8") {
    spec.format = IqFormat::Cu8;
  } else if (s == "cs8") {
    spec.format = IqFormat::Cs8;
  } else if (s == "ci16") {
    spec.format = IqFormat::Ci16;
  } else if (s == "cu16") {
    spec.format = IqFormat::Cu16;
  } else if (s == "cf32") {
    spec.format = IqFormat::Cf32;
  } else {
    return std::nullopt;
  }
  return spec;
}

void iqConvertToCf32(IqFormatSpec spec, const uint8_t* src, size_t n_complex,
                     std::vector<std::complex<float>>& out) {
  const size_t bpc = iqBytesPerComplex(spec);
  out.reserve(out.size() + n_complex);
  for (size_t i = 0; i < n_complex; ++i, src += bpc) {
    float re = 0.0f;
    float im = 0.0f;
    switch (spec.format) {
      case IqFormat::Cu8:
        re = (static_cast<float>(src[0]) - 127.5f) / 128.0f;
        im = (static_cast<float>(src[1]) - 127.5f) / 128.0f;
        break;
      case IqFormat::Cs8:
        re = static_cast<float>(static_cast<int8_t>(src[0])) / 128.0f;
        im = static_cast<float>(static_cast<int8_t>(src[1])) / 128.0f;
        break;
      case IqFormat::Ci16: {
        const auto ri = static_cast<int16_t>(readU16(src, spec.big_endian));
        const auto ii = static_cast<int16_t>(readU16(src + 2, spec.big_endian));
        re = static_cast<float>(ri) / 32768.0f;
        im = static_cast<float>(ii) / 32768.0f;
        break;
      }
      case IqFormat::Cu16: {
        re = (static_cast<float>(readU16(src, spec.big_endian)) - 32768.0f) / 32768.0f;
        im = (static_cast<float>(readU16(src + 2, spec.big_endian)) - 32768.0f) / 32768.0f;
        break;
      }
      case IqFormat::Cf32:
        re = readF32(src, spec.big_endian);
        im = readF32(src + 4, spec.big_endian);
        break;
    }
    out.emplace_back(re, im);
  }
}

}  // namespace radio::dsp
