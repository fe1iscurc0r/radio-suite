// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · dsp/waterfall_frame.h — 瀑布显示帧处理（EMA / 峰值保持 / 噪声底）
#pragma once

#include <cstdint>
#include <vector>

namespace radio::dsp {

// 输入 dB 谱，输出 8bit 显示行；同时维护三条辅助轨迹（M2 频谱线叠加用）。
// 热路径零分配：所有缓冲构造期预分配。
class WaterfallProcessor {
 public:
  explicit WaterfallProcessor(size_t bins);

  // power_db: bins 个 dB 值；out_row: bins 字节（0..255），不得与输入重叠。
  void process(const float* power_db, size_t bins, uint8_t* out_row);

  // 显示与轨迹参数（可在任意时刻改）
  float db_floor = -120.0f;
  float db_ceil = 0.0f;
  float ema_alpha = 0.6f;          // 帧间 EMA
  float peak_decay_db = 0.25f;     // 峰值保持每帧衰减
  float noise_floor_alpha = 0.02f; // 噪声底上行跟踪（下行更快，见实现）
  // 亮度 gamma（<1 提亮低段，弱信号可读性；1.0=线性旧行为）。
  // 参照 rigplane web scope 的 perceptual 映射口径（调研 2026-12-25）。
  float gamma = 1.0f;

  const std::vector<float>& emaDb() const { return ema_; }
  const std::vector<float>& peakHoldDb() const { return peak_; }
  const std::vector<float>& noiseFloorDb() const { return floor_; }
  void reset();

 private:
  std::vector<float> ema_, peak_, floor_;
  bool primed_ = false;
};

// bins 个 dB 值 → cols 列降采样，写入 out（长度 cols）。
//   average=false：区间取最大（保尖峰，瀑布行/峰值线用——信号不能丢）。
//   average=true ：区间按线性功率求均值再回 dB（谱线用——噪声底更平滑，
//                  与 waterfall 行分开算，兼顾"保信号"与"读谱舒适"）。
// 区间边界用整数比例切分，覆盖 [0,bins) 无空洞（含端点，cols 不整除 bins 时
// 尾列至少 1 bin）。bins==0 或 cols==0 直接返回。
void downsampleDb(const float* db, size_t bins, size_t cols, float* out,
                  bool average);

}  // namespace radio::dsp
