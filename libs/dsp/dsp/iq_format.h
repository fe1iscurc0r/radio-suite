// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_format.h — IQ 样本格式与 cf32 归一化
//
// WO-276 P2：覆盖 OnAir 清单里的文件格式（cs8/cu8/ci16/cu16/cf32）与
// SigMF core:datatype 字符串；归一化到满幅 ±1 的 cf32：
//   cu8  : (x − 127.5) / 128
//   cs8  : x / 128
//   ci16 : x / 32768
//   cu16 : (x − 32768) / 32768
//   cf32 : 原样
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace radio::dsp {

enum class IqFormat : uint8_t { Cu8, Cs8, Ci16, Cu16, Cf32 };

struct IqFormatSpec {
  IqFormat format = IqFormat::Cu8;
  bool big_endian = false;  // 仅多字节格式有意义

  bool operator==(const IqFormatSpec&) const = default;
};

inline constexpr size_t kIqMaxComplexBytes = 8;  // cf32

size_t iqBytesPerComplex(IqFormatSpec spec);

// "cu8" / "cs8" / "ci16" / "ci16_le" / "ci16_be" / "cu16_le" / "cf32_be" …
// SigMF core:datatype 用同一套字符串（"cf32_le" 等），直接走这里。
std::optional<IqFormatSpec> iqFormatFromString(std::string_view s);

// 把 n 个复样本从 spec 格式转换为 cf32，追加到 out。
void iqConvertToCf32(IqFormatSpec spec, const uint8_t* src, size_t n_complex,
                     std::vector<std::complex<float>>& out);

}  // namespace radio::dsp
