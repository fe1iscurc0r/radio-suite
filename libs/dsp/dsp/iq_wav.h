// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/iq_wav.h — 双声道 WAV 当 IQ 收（I=左, Q=右）
//
// OnAir 清单里的「双声道 WAV」：PCM16 双声道按 ci16 处理，
// IEEE float32 双声道按 cf32 处理；单声道/其他位宽报不支持。
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "dsp/iq_format.h"

namespace radio::dsp {

struct IqWavInfo {
  IqFormatSpec spec;
  size_t data_offset = 0;  // 样本字节在文件内的偏移
  size_t data_bytes = 0;
  uint32_t sample_rate = 0;
};

std::optional<IqWavInfo> iqParseWav(const uint8_t* data, size_t size);

}  // namespace radio::dsp
