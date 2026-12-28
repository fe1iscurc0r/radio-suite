// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/waterfall_frame.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace radio::dsp {

WaterfallProcessor::WaterfallProcessor(size_t bins)
    : ema_(bins, -200.0f), peak_(bins, -200.0f), floor_(bins, -200.0f) {
  if (bins == 0) throw std::invalid_argument("bins must be > 0");
}

void WaterfallProcessor::reset() {
  std::fill(ema_.begin(), ema_.end(), -200.0f);
  std::fill(peak_.begin(), peak_.end(), -200.0f);
  std::fill(floor_.begin(), floor_.end(), -200.0f);
  primed_ = false;
}

void WaterfallProcessor::process(const float* power_db, size_t bins, uint8_t* out_row) {
  if (bins != ema_.size()) throw std::invalid_argument("bins changed since ctor");

  const float span = db_ceil - db_floor;
  const float inv_span = span > 0.0f ? 1.0f / span : 0.0f;  // 归一到 0..1

  if (!primed_) {
    // 首帧直接初始化三条轨迹，避免从 -200 缓慢爬升
    for (size_t i = 0; i < bins; ++i) {
      ema_[i] = power_db[i];
      peak_[i] = power_db[i];
      floor_[i] = power_db[i] - 6.0f;
    }
    primed_ = true;
  }

  for (size_t i = 0; i < bins; ++i) {
    const float x = power_db[i];
    ema_[i] = ema_alpha * x + (1.0f - ema_alpha) * ema_[i];
    peak_[i] = std::max(x, peak_[i] - peak_decay_db);
    // 噪声底：向下快（alpha×15），向上慢（alpha）——先验：底是缓变量
    if (x < floor_[i])
      floor_[i] += noise_floor_alpha * 15.0f * (x - floor_[i]);
    else
      floor_[i] += noise_floor_alpha * 0.05f * (x - floor_[i]);

    float v = (ema_[i] - db_floor) * inv_span;
    v = std::clamp(v, 0.0f, 1.0f);
    if (gamma != 1.0f && v > 0.0f)
      v = std::pow(v, gamma);  // <1 提亮低段（弱信号可读）
    out_row[i] = static_cast<uint8_t>(v * 255.0f + 0.5f);
  }
}

void downsampleDb(const float* db, size_t bins, size_t cols, float* out,
                  bool average) {
  if (!db || !out || bins == 0 || cols == 0) return;
  for (size_t c = 0; c < cols; ++c) {
    const size_t b0 = c * bins / cols;
    const size_t b1 = std::max(b0 + 1, std::min(bins, (c + 1) * bins / cols));
    if (average) {
      // 线性功率域求均值再回 dB：db 视作功率 dB（10log10）。
      double acc = 0.0;
      for (size_t b = b0; b < b1; ++b)
        acc += std::pow(10.0, static_cast<double>(db[b]) / 10.0);
      const double mean = acc / static_cast<double>(b1 - b0);
      out[c] = mean > 0.0 ? static_cast<float>(10.0 * std::log10(mean))
                          : db[b0];
    } else {
      float v = db[b0];
      for (size_t b = b0 + 1; b < b1; ++b) v = std::max(v, db[b]);
      out[c] = v;
    }
  }
}

}  // namespace radio::dsp
